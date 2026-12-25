#include "webauth.h"
#include <QPointer>
#include <QWidget>
#include <QUrlQuery>
#include <utility>
#import <WebKit/WebKit.h>

// RemLink 窄屏样式按手机全屏设计。按内嵌视口收紧间距，组多时只滚动列表。
static NSString *const compactLayout = @R"JS(
{
    const style = document.createElement('style');
    style.textContent = `
    @media (max-width: 480px) and (max-height: 540px) {
        body .webauth-page .webauth-card {
            --gap: clamp(6px, 3vh, 16px);
            --icon: clamp(26px, 9vh, 44px);
            padding: var(--gap) 5vw;
            max-height: 100vh; overflow-y: auto; justify-content: safe center;
        }
        body .webauth-page .webauth-header { margin-bottom: var(--gap); }
        body .webauth-page .brand-icon-wrap, body .webauth-page .brand-logo-img {
            width: var(--icon); height: var(--icon);
        }
        body .webauth-page .brand-icon-wrap { margin-bottom: 4px; }
        body .webauth-page .brand-name { font-size: clamp(16px, 5vh, 20px); }
        body .webauth-page .brand-desc { margin-top: 2px; font-size: 12px; }
        body .webauth-page .step-desc { margin: 0 0 var(--gap); }
        body .webauth-page .step-body { flex-shrink: 0; }
        body .webauth-page .step-body:has(.group-grid) {
            display: flex; flex-direction: column; flex-shrink: 1; min-height: 0;
        }
        body .webauth-page .group-grid {
            gap: 6px; margin-bottom: 0; padding: 5px;
        }
        body .webauth-page .group-card { padding: 1.5vh 10px; gap: 10px; }
        body .webauth-page .group-card-icon { width: var(--icon); height: var(--icon); border-radius: 8px; }
        body .webauth-page .group-card-icon i { font-size: 16px; }
        body .webauth-page .step-actions { margin-top: var(--gap); }
        body .webauth-page .el-form-item { margin-bottom: var(--gap); }
        body .webauth-page .btn-full, body .webauth-page .auth-form .el-input__inner {
            height: clamp(36px, 11vh, 44px); font-size: 14px;
        }
    }`;
    document.head.appendChild(style);
}
)JS";

@interface GatewayWebView : WKWebView <WKHTTPCookieStoreObserver, WKNavigationDelegate> {
@public
    QPointer<QWidget> owner;
    QString gatewayHost;
    QString expectedToken;
    std::function<void(QString)> finished;
}
@end

@implementation GatewayWebView
- (void)webView:(WKWebView *)view decidePolicyForNavigationAction:(WKNavigationAction *)action
    decisionHandler:(void (^)(WKNavigationActionPolicy))decide
{
    // 外部浏览器模式会尝试把 state 送往本机回调端口，内嵌模式只使用网关 Cookie。
    NSURL *url = action.request.URL;
    if ([url.host isEqualToString:@"localhost"] && url.port.integerValue == 29786) {
        decide(WKNavigationActionPolicyCancel);
        return;
    }
    decide(WKNavigationActionPolicyAllow);
}

- (void)cookiesDidChangeInCookieStore:(WKHTTPCookieStore *)store
{
    // RemLink 仅在认证完成后写入当前 state 的 Base64 值，不读取网页表单。
    [store getAllCookies:^(NSArray<NSHTTPCookie *> *cookies) {
        for (NSHTTPCookie *cookie in cookies) {
            if (self->owner && self->finished && [cookie.name isEqualToString:@"acSamlv2Token"]
                && QString::fromNSString(cookie.domain).compare(self->gatewayHost, Qt::CaseInsensitive) == 0
                && QString::fromNSString(cookie.value) == self->expectedToken) {
                // 同一 Cookie 可能连续通知多次，先清空再调用。
                auto callback = std::exchange(self->finished, nullptr);
                callback(QString::fromNSString(cookie.value));
                return;
            }
        }
    }];
}

- (void)webView:(WKWebView *)view didFailProvisionalNavigation:(WKNavigation *)navigation withError:(NSError *)error
{
    if (owner && finished && error.code != NSURLErrorCancelled) {
        finished({});
    }
}

- (void)dealloc
{
    [self.configuration.websiteDataStore.httpCookieStore removeObserver:self];
    [super dealloc];
}
@end

QWidget *createWebAuth(QWidget *parent, const QUrl &url, std::function<void(QString)> callback)
{
    // 每次探测使用独立的临时浏览器，避免不同网关共享登录状态。
    auto *container = new QWidget(parent);
    NSView *host = (NSView *)container->winId();
    WKWebViewConfiguration *config = [[WKWebViewConfiguration alloc] init];
    // 保留 WebKit 的浏览器标识，同时让 RemLink 识别内嵌回调。
    config.applicationNameForUserAgent = @"AnyConnect";
    WKUserScript *layout = [[WKUserScript alloc] initWithSource:compactLayout
        injectionTime:WKUserScriptInjectionTimeAtDocumentEnd forMainFrameOnly:YES];
    [config.userContentController addUserScript:layout];
    [layout release];
    config.websiteDataStore = [WKWebsiteDataStore nonPersistentDataStore];
    GatewayWebView *view = [[GatewayWebView alloc] initWithFrame:host.bounds configuration:config];
    [config release];
    view->owner = container;
    view->gatewayHost = url.host();
    view->expectedToken = QString::fromLatin1(
        QUrlQuery(url).queryItemValue("state", QUrl::FullyDecoded).toUtf8().toBase64());
    view->finished = std::move(callback);
    view.navigationDelegate = view;
    [view.configuration.websiteDataStore.httpCookieStore addObserver:view];
    view.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    [host addSubview:view];
    [view loadRequest:[NSURLRequest requestWithURL:url.toNSURL()]];
    [view release];
    return container;
}
