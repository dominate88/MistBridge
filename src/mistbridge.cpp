#include "mistbridge.h"
#include "updater.h"
#include <QCloseEvent>
#include <QFile>
#include <QJsonValue>
#include <QtWidgets>
#include "configmanager.h"
#include "splittunnel.h"
#include "detaildialog.h"
#include "jsonrpcwebsocketclient.h"
#include "keychainclass.h"
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QXmlStreamReader>
#include <QUrlQuery>
#include "textbrowser.h"
#include "ui_mistbridge.h"

#if defined(Q_OS_MACOS)
#include "macdockiconhandler.h"
#include "webauth.h"
#endif

MistBridge::MistBridge(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::MistBridge), m_vpnConnected(false)
{
    ui->setupUi(this);
#ifndef Q_OS_MACOS
    setWindowFlags(Qt::Dialog);
    setWindowTitle(tr("MistBridge") + " v" + appVersion);
#else
    // 导航铺到原生标题栏下方，保留 macOS 窗口按钮。
    setWindowFlags(Qt::CustomizeWindowHint | Qt::WindowTitleHint | Qt::WindowMinimizeButtonHint
                   | Qt::WindowCloseButtonHint | Qt::ExpandedClientAreaHint | Qt::NoTitleBarBackgroundHint);
    setAttribute(Qt::WA_ContentsMarginsRespectsSafeArea, false);

    // 插画与导航共用窗口顶边，原表单仍从插画右侧开始。
    ui->artwork->setParent(ui->tabWidget);
    ui->gatewayLayout->setContentsMargins(ui->artwork->width(), 0, 0, 0);
    ui->artwork->setMaximumHeight(QWIDGETSIZE_MAX);
    ui->artwork->setAttribute(Qt::WA_TransparentForMouseEvents);
    ui->tabWidget->tabBar()->raise();
    connect(ui->tabWidget, &QTabWidget::currentChanged, this, [this]() {
        ui->artwork->setVisible(ui->tabWidget->currentWidget() == ui->tabGateway);
    });
    ui->tabWidget->installEventFilter(this);
    ui->tabWidget->tabBar()->installEventFilter(this);
#endif

    // 使用普通列表委托，去掉系统菜单的勾选列和额外缩进。
    auto *options = new QListView(ui->group);
    options->setObjectName("groupOptions");
    ui->group->setView(options);
    ui->group->setItemDelegate(new QStyledItemDelegate(ui->group));
    // 从导航中移除状态页，保留后台状态更新仍引用的控件。
    ui->tabWidget->removeTab(ui->tabWidget->indexOf(ui->tabStatus));
    loadStyleSheet(":/resource/style.qss");
    setWindowIcon(QIcon(":/assets/mistbridge64.png"));
    ui->aboutVersion->setText("v" + appVersion);
    // 使用编译日期，保证同一版本跨年运行时仍显示构建年份。
    ui->aboutCopyright->setText(QStringLiteral("© %1 <a href='https://github.com/dominate88/MistBridge' "
                                               "style='color:#84cfff;text-decoration:none'>MistBridge</a>")
                                    .arg(QString::fromLatin1(__DATE__).right(4)));
    connect(ui->buttonHelp, &QPushButton::clicked, this, []() {
        QDesktopServices::openUrl(QUrl("https://github.com/dominate88/MistBridge/issues"));
    });
    setFixedSize(size());
    center();

    network = new QNetworkAccessManager(this);
    ui->labelUpdate->setText("<a href='update' style='color:#84cfff'>" + tr("Check for updates") + "</a>");
    updater = new Updater(this);
    connect(ui->labelUpdate, &QLabel::linkActivated, updater, [this]() { updater->check(true); });
    // 首屏加载后静默检查，离线时不干扰登录。
    if (QCoreApplication::arguments().contains("--update-failed")) {
        QTimer::singleShot(0, this, [this]() { error(tr("Update failed. The previous version was restored."), this); });
    } else {
        QTimer::singleShot(3000, updater, [this]() { updater->check(false); });
    }
    keyChain = new KeyChainClass(this);
    const auto saved = configManager->config["gateway"].toObject();
    ui->host->setText(saved.value("url").toString());
    connect(ui->next, &QPushButton::clicked, this, &MistBridge::discoverGateway);
    connect(ui->host, &QLineEdit::returnPressed, ui->next, &QPushButton::click);
    connect(ui->back, &QPushButton::clicked, this, &MistBridge::showHost);
    connect(ui->account, &QLineEdit::returnPressed, this, [this]() { ui->password->setFocus(); });
    connect(ui->password, &QLineEdit::returnPressed, ui->buttonConnect, &QPushButton::click);
    connect(ui->account, &QLineEdit::textEdited, ui->password, &QLineEdit::clear);
    connect(keyChain, &KeyChainClass::keyRestored, this, [this](const QString &key, const QString &password) {
        // 钥匙串异步返回时，用户可能已切换主机或手动输入密码。
        if (ui->checkBoxRemember->isChecked() && key == gateway + "/" + ui->account->text()
            && ui->password->text().isEmpty() && ui->password->isEnabled()) {
            ui->password->setText(password);
        }
    });
    connect(keyChain, &KeyChainClass::error, this, [this](const QString &message) {
        ui->statusBar->setText(message);
    });
    ui->connectedForm->hide();
    ui->upload->setup("↑  " + tr("Upload"), QColor("#b398ff"));
    ui->download->setup("↓  " + tr("Download"), QColor("#50e8eb"));
    connect(ui->buttonDisconnect, &QPushButton::clicked, this, &MistBridge::disconnectVPN);
    showHost();
}

void MistBridge::showHost()
{
    // 更换主机时销毁浏览器及本次认证的临时会话。
    delete webAuth;
    webAuth = nullptr;
    ui->back->hide();
    // 同时隐藏其他页签，避免通过 Ctrl+Tab 绕过主机验证。
    for (int i = 1; i < ui->tabWidget->count(); ++i) {
        ui->tabWidget->setTabVisible(i, false);
    }
    ui->tabWidget->tabBar()->hide();
    gateway.clear();
    ui->account->clear();
    ui->password->clear();
    ui->group->clear();
    ui->loginForm->hide();
    ui->hostForm->show();
    ui->heading->setText(tr("Configure host"));
    ui->subtitle->setText(tr("Enter your company VPN address to load user groups."));
    ui->statusBar->setText(tr("Waiting for host verification"));
    ui->host->setFocus();
    ui->host->selectAll();
    if (actionConnect) {
        actionConnect->setEnabled(false);
    }
}

// 仅发送 OpenConnect 初始化报文，验证成功前不读取或发送账号密码。
void MistBridge::discoverGateway()
{
    QString address = ui->host->text().trimmed();
    if (!address.contains("://")) {
        address.prepend("https://");
    }
    QUrl url(address, QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != "https" || url.host().isEmpty() || url.port() == 0
        || url.authority().contains('@') || url.hasQuery() || url.hasFragment()
        || (!url.path().isEmpty() && url.path() != "/")) {
        ui->statusBar->setText(tr("Enter a valid HTTPS host address."));
        ui->host->setFocus();
        return;
    }
    url.setPath("/");
    ui->host->setText(url.toString());
    ui->hostForm->setEnabled(false);
    ui->back->setEnabled(false);
    ui->statusBar->setText(tr("Verifying host…"));

    QNetworkRequest request(url);
    request.setTransferTimeout(10000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/xml");
    request.setRawHeader("User-Agent", "AnyConnect " + QSysInfo::kernelType().toLatin1() + " 4.10.05095");
    request.setRawHeader("X-Aggregate-Auth", "1");
    request.setRawHeader("X-Transcend-Version", "1");
    const QByteArray body = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<config-auth client=\"vpn\" type=\"init\" aggregate-auth-version=\"2\">"
        "<version who=\"vpn\">4.10.05095</version><device-id>" + QSysInfo::productType().toLatin1()
        + "</device-id><group-access>" + url.toEncoded() + "</group-access></config-auth>";
    auto *reply = network->post(request, body);
    connect(reply, &QNetworkReply::finished, this, [this, reply, url]() {
        reply->deleteLater();
        ui->hostForm->setEnabled(true);
        ui->back->setEnabled(true);
        if (reply->error() != QNetworkReply::NoError) {
            ui->statusBar->setText(tr("Host verification failed: %1").arg(reply->errorString()));
            return;
        }

        // 只接受认证表单内的组列表；门户首页和跳转页面均不表示验证通过。
        QXmlStreamReader xml(reply->readAll());
        bool auth = xml.readNextStartElement() && xml.name() == u"config-auth"
                    && xml.attributes().value("type") == u"auth-request";
        bool form = false, groups = false, username = false, password = false;
        QUrl webUrl;
        QString cookieName;
        bool sso = false;
        otpRequired = false;
        ui->group->clear();
        while (auth && !xml.atEnd()) {
            xml.readNext();
            if (xml.isEndElement()) {
                if (xml.name() == u"form") {
                    form = false;
                }
                if (xml.name() == u"select") {
                    groups = false;
                }
            }
            if (!xml.isStartElement()) {
                continue;
            }
            const auto name = xml.attributes().value("name").toString().toLower();
            if (xml.name() == u"sso-v2-login") {
                webUrl = QUrl(xml.readElementText().trimmed(), QUrl::StrictMode);
            } else if (xml.name() == u"sso-v2-token-cookie-name") {
                cookieName = xml.readElementText().trimmed();
            } else if (xml.name() == u"form") {
                form = true;
            } else if (form && xml.name() == u"input") {
                sso |= name == "sso-token";
                username |= name == "username";
                password |= name == "password";
                otpRequired |= name == "otp" || name == "secondary_password";
            } else if (form && xml.name() == u"select") {
                groups = name == "group_list";
            } else if (groups && xml.name() == u"option") {
                const QString value = xml.attributes().value("value").toString();
                const QString label = xml.readElementText().trimmed();
                if (!label.isEmpty()) {
                    ui->group->addItem(label, value.isEmpty() ? label : value);
                }
            }
        }
        // 只接受当前 HTTPS 网关下发的 RemLink 入口，不能把普通门户或跳转当作登录成功。
        const bool web = sso || !webUrl.isEmpty();
        const bool validWeb = sso && cookieName == "acSamlv2Token" && webUrl.isValid()
            && webUrl.scheme() == "https" && webUrl.host() == url.host() && webUrl.port(443) == url.port(443)
            && !webUrl.authority().contains('@') && webUrl.path() == "/+CSCOE+/web-auth/sp/login"
            && !QUrlQuery(webUrl).queryItemValue("state").isEmpty();
        if (xml.hasError() || (web ? !validWeb : !username || !password || ui->group->count() == 0)) {
            ui->statusBar->setText(tr("No valid sign-in form received. Check the host address."));
            return;
        }
#ifndef Q_OS_MACOS
        if (web) {
            ui->statusBar->setText(tr("Web sign-in is unavailable on this platform."));
            return;
        }
#endif
        gateway = url.authority(QUrl::FullyEncoded);
        if (!webAuth) {
            ui->statusBar->setText(otpRequired ? tr("Host verified · OTP required") : tr("Host verified"));
        }
        if (!rpc->isConnected()) {
            ui->statusBar->setText(tr("Local VPN service unavailable"));
        }
        showLogin(webUrl);
    });
}

void MistBridge::showLogin(const QUrl &webUrl)
{
    // 重新认证时替换已用过的网页会话，不重复提交旧令牌。
    delete webAuth;
    webAuth = nullptr;
    for (int i = 1; i < ui->tabWidget->count(); ++i) {
        ui->tabWidget->setTabVisible(i, true);
    }
    ui->tabWidget->tabBar()->show();
    ui->hostForm->hide();
    ui->back->show();
    ui->loginForm->setVisible(webUrl.isEmpty());
#ifdef Q_OS_MACOS
    if (!webUrl.isEmpty()) {
        webAuth = createWebAuth(ui->tabGateway, webUrl, [this](const QString &token) {
            if (token.isEmpty()) {
                ui->statusBar->setText(tr("Web sign-in failed. Change host to retry."));
                return;
            }
            if (!rpc->isConnected()) {
                ui->statusBar->setText(tr("Local VPN service unavailable"));
                return;
            }
            // 清空服务上一次连接的表单字段，令牌只用于本次 RPC。
            startConnection(false, {{"host", gateway}, {"sso_token", token}, {"username", ""},
                                    {"password", ""}, {"group", ""}, {"secret", ""}});
        });
        ui->gatewayForm->insertWidget(ui->gatewayForm->indexOf(ui->back), webAuth, 1);
        webAuth->show();
    }
#endif
    ui->heading->setText(tr("Gateway sign-in"));
    ui->subtitle->setText(gateway);
    // 本地文件会同步回填，读取前先恢复密码框的可编辑状态。
    setBusy(false);
    if (!webAuth) {
        ui->account->setFocus();
    }
    const auto saved = configManager->config["gateway"].toObject();
    if (saved["url"].toString() != ui->host->text()) {
        // 只有新主机通过验证才替换本地配置，输错地址仍保留原配置。
        ui->checkBoxRemember->setChecked(false);
        configManager->config["gateway"] = QJsonObject{{"url", ui->host->text()}};
        saveConfig();
    } else if (!webAuth) {
        if (ui->checkBoxRemember->isChecked()) {
            ui->account->setText(saved["username"].toString());
        }
        int index = ui->group->findData(saved["group"].toString());
        if (index >= 0) {
            ui->group->setCurrentIndex(index);
        }
        if (!ui->account->text().isEmpty()) {
            ui->password->setFocus();
            keyChain->readKey(gateway + "/" + ui->account->text());
        }
    }
}

void MistBridge::forgetPassword()
{
    const auto saved = configManager->config["gateway"].toObject();
    const QString account = saved["username"].toString();
    if (configManager->config["rememberPassword"].toBool() && !account.isEmpty()) {
        const QUrl url(saved["url"].toString());
        keyChain->deleteKey(url.authority(QUrl::FullyEncoded) + "/" + account);
    }
}

void MistBridge::setBusy(bool busy)
{
    bool editable = !busy && !m_vpnConnected;
    ui->account->setEnabled(editable);
    ui->password->setEnabled(editable);
    ui->group->setEnabled(editable);
    ui->back->setEnabled(editable);
    ui->checkBoxRemember->setEnabled(editable);
    ui->tabSetting->setEnabled(editable);
    ui->buttonConnect->setEnabled(!busy && rpc->isConnected());
    actionConnect->setEnabled(editable && !webAuth && !gateway.isEmpty() && rpc->isConnected());
    actionDisconnect->setEnabled(!busy && m_vpnConnected);
    ui->buttonDisconnect->setEnabled(actionDisconnect->isEnabled());
}

MistBridge::~MistBridge() { delete ui; }

void MistBridge::closeEvent(QCloseEvent *event)
{
    if(m_vpnConnected) {
        hide();
        event->accept();
        if(!trayIcon->isVisible()) {
            trayIcon->show();
        }
    } else {
        qApp->quit();
    }
}

#ifdef Q_OS_MACOS
bool MistBridge::eventFilter(QObject *watched, QEvent *event)
{
    auto *bar = ui->tabWidget->tabBar();
    if (watched == ui->tabWidget && event->type() == QEvent::Resize) {
        ui->artwork->setGeometry(0, 0, ui->artwork->width(), ui->tabWidget->height());
    }
    if (event->type() == QEvent::MouseButtonPress) {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() == Qt::LeftButton && mouse->position().y() < bar->sizeHint().height()) {
            // 插画、空白和页签共用拖动区域，保留按下时鼠标相对窗口的位置。
            pressPosition = mouse->globalPosition().toPoint();
            dragOffset = pressPosition - pos();
            headerPressed = true;
            draggingWindow = false;
            return true;
        }
    } else if (headerPressed && event->type() == QEvent::MouseMove) {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (!(mouse->buttons() & Qt::LeftButton)) {
            headerPressed = false;
            return false;
        }
        const QPoint cursor = mouse->globalPosition().toPoint();
        if (draggingWindow || (cursor - pressPosition).manhattanLength() >= QApplication::startDragDistance()) {
            draggingWindow = true;
            move(cursor - dragOffset);
        }
        return true;
    } else if (headerPressed && event->type() == QEvent::MouseButtonRelease) {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() == Qt::LeftButton) {
            headerPressed = false;
            // 只有在同一页签上单击松开才切页，拖过其他页签时不触发。
            if (!draggingWindow && watched == bar) {
                const int index = bar->tabAt(bar->mapFromGlobal(pressPosition));
                if (index >= 0 && bar->isTabEnabled(index) && bar->tabAt(mouse->position().toPoint()) == index) {
                    bar->setCurrentIndex(index);
                }
            }
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}
#endif

void MistBridge::showEvent(QShowEvent *event)
{
#ifdef Q_OS_MACOS
    // 等系统完成标题栏布局后再对齐，包含从托盘重新打开的情况。
    QTimer::singleShot(0, this, [this]() {
        alignWindowButtons(winId(), ui->tabWidget->tabBar()->sizeHint().height());
    });
#endif
    if(trayIcon == nullptr) {
        afterShowOneTime();
    }
    event->accept();
}

void MistBridge::center()
{
    QRect screenGeometry = screen()->geometry();
    QRect windowGeometry = frameGeometry();
    QPoint centerPoint = screenGeometry.center() - windowGeometry.center();
    if (screen()->devicePixelRatio() > 1.0) {
        centerPoint -= QPoint(0,120);
    }
    // 将窗口移动到居中位置
    move(centerPoint);
}

void MistBridge::loadStyleSheet(const QString &styleSheetFile)

{
    QFile file(styleSheetFile);
    if (file.open(QFile::ReadOnly))
    {
        QString styleSheet = this->styleSheet();
        styleSheet += QLatin1String(file.readAll());//读取样式表文件
        setStyleSheet(styleSheet);//把文件内容传参
        file.close();
    }
}

void MistBridge::createTrayActions()
{
    actionConnect = new QAction(tr("Connect Gateway"), this);
    // not lambda must have this
    connect(actionConnect, &QAction::triggered, this, &MistBridge::connectVPN);

    actionDisconnect = new QAction(tr("Disconnect Gateway"), this);
    connect(actionDisconnect, &QAction::triggered, this, &MistBridge::disconnectVPN);

    actionConfig = new QAction(tr("Show Panel"), this);
    connect(actionConfig, &QAction::triggered, this, [this]() {
        // 有最小化按钮并最小化时 show 不起作用
        showNormal();
    });

    actionQuit = new QAction(tr("Quit"), this);
    connect(actionQuit, &QAction::triggered, this, [this]() {
        // if not connected, the app will quit, see closeEvent
        close();
        if(m_vpnConnected) {
            qApp->quit();
        }
    });
}

void MistBridge::createTrayIcon()
{
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
    // 共用头像和状态点，白色描边让深浅背景下的托盘图标都能看清。
    const QPixmap portrait = QPixmap(":/assets/menu-girl.png").scaled(
        36, 36, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    auto menuIcon = [&portrait](const QColor &color) {
        QPixmap icon(40, 40);
        icon.fill(Qt::transparent);
        QPainter painter(&icon);
        painter.drawPixmap((40 - portrait.width()) / 2, (40 - portrait.height()) / 2, portrait);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(Qt::white, 2));
        painter.setBrush(color);
        painter.drawEllipse(QPoint(32, 32), 6, 6);
        painter.end();
        return QIcon(icon);
    };
    iconConnected = menuIcon(QColor("#14bd79"));
    iconConnecting = menuIcon(QColor("#ffad20"));
    iconNotConnected = menuIcon(QColor("#818698"));
#endif
    trayIconMenu = new QMenu(this);
    trayIconMenu->addAction(actionConnect);
    trayIconMenu->addAction(actionDisconnect);
    trayIconMenu->addSeparator();
    trayIconMenu->addAction(actionConfig);
    trayIconMenu->addSeparator();
    trayIconMenu->addAction(tr("Check for updates"), this, [this]() {
        showNormal();
        updater->check(true);
    });
    trayIconMenu->addAction(actionQuit);

    trayIcon = new QSystemTrayIcon(this);
    trayIcon->setContextMenu(trayIconMenu);
    trayIcon->setIcon(iconNotConnected);

#if defined(Q_OS_MACOS)
    // 启动即显示菜单栏头像，连接状态变化时原位更新，不依赖关闭窗口。
    trayIcon->show();
    MacDockIconHandler* dockIconHandler = MacDockIconHandler::instance();
    connect(dockIconHandler, &MacDockIconHandler::dockIconClicked, this, [this]() { showNormal(); });
    trayIconMenu->setAsDockMenu();
#endif

#if defined(Q_OS_WIN)
    connect(trayIcon,
            &QSystemTrayIcon::activated,
            this,
            [this](QSystemTrayIcon::ActivationReason reason) {
                if (reason == QSystemTrayIcon::Trigger) {
                    showNormal();
                }
            });
#endif
}

void MistBridge::initConfig()
{
    splitTunnel = new SplitTunnel(ui->tabSplit);
    ui->splitLayout->addWidget(splitTunnel);
    connect(splitTunnel, &SplitTunnel::finished, this, [this]() {
        ui->tabWidget->setCurrentWidget(ui->tabGateway);
    });
    ui->checkBoxRemember->setChecked(configManager->config["rememberPassword"].toBool());
    ui->checkBoxMinimize->setChecked(configManager->config["minimize"].toBool());
    ui->checkBoxBlock->setChecked(configManager->config["block"].toBool());
    ui->checkBoxDebug->setChecked(configManager->config["debug"].toBool());
    ui->checkBoxLang->setChecked(configManager->config["local"].toBool());
    ui->checkBoxCiscoCompat->setChecked(configManager->config["cisco_compat"].toBool());
    ui->checkBoxDtls->setChecked(configManager->config["no_dtls"].toBool());

    connect(ui->checkBoxRemember, &QCheckBox::toggled, this, [this](bool checked) {
        if (!checked) {
            // 取消记住时立即清除持久化账号，保留正在编辑的表单。
            forgetPassword();
            auto saved = configManager->config["gateway"].toObject();
            saved.remove("username");
            configManager->config["gateway"] = saved;
        }
        configManager->config["rememberPassword"] = checked;
        saveConfig();
    });
    connect(ui->checkBoxMinimize, &QCheckBox::toggled, this, [this](bool checked) {
        configManager->config["minimize"] = checked;
        saveConfig();
    });
    connect(ui->checkBoxBlock, &QCheckBox::toggled, this, [this](bool checked) {
        configManager->config["block"] = checked;
        configVPN();
        saveConfig();
    });
    connect(ui->checkBoxDebug, &QCheckBox::toggled, this, [this](bool checked) {
        configManager->config["debug"] = checked;
        configVPN();
        saveConfig();
    });
    connect(ui->checkBoxLang, &QCheckBox::toggled, this, [this](bool checked) {
        configManager->config["local"] = checked;
        saveConfig();
    });
    connect(ui->checkBoxCiscoCompat, &QCheckBox::toggled, this, [this](bool checked) {
        configManager->config["cisco_compat"] = checked;
        configVPN();
        saveConfig();
    });
    connect(ui->checkBoxDtls, &QCheckBox::toggled, this, [this](bool checked) {
        configManager->config["no_dtls"] = checked;
        configVPN();
        saveConfig();
    });
}

void MistBridge::afterShowOneTime()
{
    createTrayActions();
    createTrayIcon();
    initConfig();
    actionConnect->setEnabled(false);
    actionDisconnect->setEnabled(false);
    detailDialog = new DetailDialog(this);

    // 每隔 60 秒获取 DTLS 状态，因为是 afterShowOneTime，不能关闭定时器
    connect(&timer, &QTimer::timeout, this, [this]() {
        if (!configManager->config["no_dtls"].toBool()) {
            rpc->callAsync("status", STATUS, [this](const QJsonValue &result) {
                const QJsonObject &status = result.toObject();
                if (!status.contains("code")) {
                    ui->labelChannelType->setText(status["DtlsConnected"].toBool() ? "DTLS" : "TLS");
                    ui->labelDtlsCipherSuite->setText(status["DTLSCipherSuite"].toString());
                }
            });
        }
    });

    // 统计请求共用一个 RPC 回调，按两次有效回包的实际间隔换算速率。
    connect(&trafficTimer, &QTimer::timeout, this, [this]() {
        if (rpc->isConnected()) {
            rpc->callAsync("stat", STAT);
        }
    });
    connect(this, &MistBridge::vpnConnected, this, [this]() {
        m_vpnConnected = true;
        ui->tabWidget->setCurrentWidget(ui->tabGateway);
        ui->loginForm->hide();
        ui->back->hide();
        if (webAuth) {
            webAuth->hide();
        }
        ui->heading->setText("<span style='color:#52efbd'>●</span>  " + tr("Connected"));
        ui->assignedIp->setText("—");
        ui->connectedForm->show();
        getVPNStatus();
        rpc->callAsync("stat", STAT);
        trafficTimer.start(1000);
        activeDisconnect = false;
        trayIcon->setIcon(iconConnected);
        setBusy(false);
        if(ui->checkBoxMinimize->isChecked()) {
            close();
            trayIcon->setToolTip(tr("Connected to: ") + gateway);
        }
        timer.start(60 * 1000);
    });

    connect(this, &MistBridge::vpnClosed, [this]() {
        // 服务未就绪也可能发出关闭信号，只有已连接页面需要恢复登录表单。
        if (m_vpnConnected) {
            trafficTimer.stop();
            resetTraffic();
            ui->connectedForm->hide();
            ui->assignedIp->clear();
            ui->heading->setText(tr("Gateway sign-in"));
            if (webAuth) {
                // 一次性令牌已消费，断开后重新获取入口。
                showHost();
                discoverGateway();
            } else {
                ui->loginForm->show();
                ui->back->show();
            }
        }
        m_vpnConnected = false;
        trayIcon->setIcon(iconNotConnected);
        trayIcon->setToolTip("");

        setBusy(false);
        resetVPNStatus();

        timer.stop();
    });

    connect(qApp, &QApplication::aboutToQuit, this, [this]() {
        if(m_vpnConnected) {
            disconnectVPN();
        }
    });

    rpc = new JsonRpcWebSocketClient(this);
    rpc->registerCallback(STAT, [this](const QJsonValue &result) {
        if (!m_vpnConnected) {
            return;
        }
        const auto stat = result.toObject();
        const auto sent = stat["bytesSent"].toInteger(-1);
        const auto received = stat["bytesReceived"].toInteger(-1);
        if (sent < 0 || received < 0) {
            resetTraffic();
            return;
        }
        const qint64 elapsed = sampleClock.isValid() ? sampleClock.elapsed() : 0;
        sampleClock.start();
        ui->upload->sample(sent, elapsed);
        ui->download->sample(received, elapsed);
        detailDialog->setTraffic(sent, received);
    });
    connect(rpc, &JsonRpcWebSocketClient::error, this, [this](const QString &error) {
        Q_UNUSED(error)
        ui->statusBar->setText(tr("Failed to connect to vpnagent, please reinstall the software!"));
        ui->buttonConnect->setEnabled(false);
        emit vpnClosed();
        if(isHidden()) {
            show();
        }
    });
    connect(rpc, &JsonRpcWebSocketClient::connected, this, [this]() {
        setBusy(false);
        configVPN();
    });
    // may be exited normally by other clients, do not automatically reconnect
    rpc->registerCallback(DISCONNECT, [this](const QJsonValue & result) {
        ui->statusBar->setText(result.toString());
        emit vpnClosed();
        if(!activeDisconnect && isHidden()) {
            show();
        }
    });
    // unusual exited
    rpc->registerCallback(ABORT, [this](const QJsonValue & result) {
        ui->statusBar->setText(result.toString());
        emit vpnClosed();
        if (!activeDisconnect && !gateway.isEmpty()) {
            // 快速重连，不需要再次进行用户认证
            QTimer::singleShot(1500, this, [this, host = gateway]() {
                if (gateway == host && !activeDisconnect) {
                    connectVPN(true);
                }
            });
        }
    });
    rpc->connectToServer(QUrl("ws://127.0.0.1:6210/rpc"));

    // 仅首次启动复用“下一步”，更换主机和恢复窗口时等待手动确认。
    if (!ui->host->text().trimmed().isEmpty()) {
        discoverGateway();
    }
}

void MistBridge::resetTraffic()
{
    sampleClock.invalidate();
    ui->upload->reset();
    ui->download->reset();
}

void MistBridge::resetVPNStatus()
{
    ui->labelChannelType->clear();
    ui->labelTlsCipherSuite->clear();
    ui->labelDtlsCipherSuite->clear();
    ui->labelDTLSPort->clear();
    ui->labelServerAddress->clear();
    ui->labelLocalAddress->clear();
    ui->labelVPNAddress->clear();
    ui->labelMTU->clear();
    ui->labelDNS->clear();

    ui->buttonDetails->setEnabled(false);
    detailDialog->clear();
    splitTunnel->setStatus({});
}

void MistBridge::saveConfig()
{
    configManager->saveConfig();
}

/**
 * called by JsonRpcWebSocketClient::connected and every time setting changed
 */
void MistBridge::configVPN()
{
    if(rpc->isConnected()) {
        QJsonObject args{{"log_level", ui->checkBoxDebug->isChecked() ? "Debug" : "Info"},
                         {"log_path", tempLocation},
                         {"skip_verify", !ui->checkBoxBlock->isChecked()},
                         {"cisco_compat", ui->checkBoxCiscoCompat->isChecked()},
                         {"no_dtls", ui->checkBoxDtls->isChecked()},
                         {"agent_name", agentName},
                         {"agent_version", appVersion}};
        rpc->callAsync("config", CONFIG, args);
    }
}

// 口令仅存活于本次弹窗，取消或关闭时不发起认证。
QString MistBridge::requestOtp()
{
    QDialog dialog(this, Qt::Dialog | Qt::FramelessWindowHint);
    dialog.setObjectName("otpDialog");
    dialog.setWindowTitle(tr("One-time password"));
    dialog.setAttribute(Qt::WA_TranslucentBackground);
    // 透明顶层窗口不会绘制自身底色，使用独立遮罩压暗下方表单。
    auto *shade = new QFrame(&dialog);
    shade->setObjectName("otpShade");
    shade->setGeometry(rect());
    auto *overlay = new QVBoxLayout(&dialog);
    overlay->setContentsMargins(0, 0, 0, 0);
    auto *card = new QFrame(&dialog);
    card->setObjectName("otpCard");
    overlay->addWidget(card, 0, Qt::AlignCenter);
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(30, 26, 30, 26);
    layout->setSpacing(12);

    auto *icon = new QLabel(card);
    icon->setPixmap(QIcon(":/assets/otp.svg").pixmap(52, 52));
    layout->addWidget(icon, 0, Qt::AlignCenter);
    auto *title = new QLabel(tr("One-time password"), card);
    title->setObjectName("otpTitle");
    layout->addWidget(title, 0, Qt::AlignCenter);
    layout->addWidget(new QLabel(tr("Enter the 6-digit code from your authenticator."), card), 0, Qt::AlignCenter);

    // 单一输入框支持整段粘贴并保留前导零，校验通过后才允许提交。
    auto *code = new QLineEdit(card);
    code->setObjectName("otpCode");
    code->setAccessibleName(title->text());
    code->setAlignment(Qt::AlignCenter);
    code->setEchoMode(QLineEdit::Password);
    code->setInputMethodHints(Qt::ImhDigitsOnly | Qt::ImhSensitiveData);
    code->setValidator(new QRegularExpressionValidator(QRegularExpression("[0-9]{6}"), code));
    code->setPlaceholderText("– – – – – –");
    layout->addWidget(code);
    auto *buttons = new QHBoxLayout;
    auto *cancel = new QPushButton(tr("Cancel"), card);
    cancel->setAutoDefault(false);
    auto *confirm = new QPushButton(tr("Verify and connect"), card);
    confirm->setObjectName("otpConfirm");
    confirm->setDefault(true);
    confirm->setEnabled(false);
    buttons->addWidget(cancel, 1);
    buttons->addWidget(confirm, 2);
    layout->addLayout(buttons);
    connect(code, &QLineEdit::textChanged, &dialog, [code, confirm]() {
        confirm->setEnabled(code->hasAcceptableInput());
    });
    connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    connect(confirm, &QPushButton::clicked, &dialog, &QDialog::accept);
    code->setFocus();
    dialog.setGeometry(QRect(mapToGlobal(QPoint()), size()));
    return dialog.exec() == QDialog::Accepted ? code->text() : QString();
}

void MistBridge::connectVPN(bool reconnect)
{
    if (webAuth || !rpc || !rpc->isConnected() || gateway.isEmpty() || !ui->buttonConnect->isEnabled() || m_vpnConnected) {
        return;
    }
    // 首次连接和重连都沿用网关下发的策略，忽略旧版本地配置。
    QJsonObject args;
    if (!reconnect) {
        const QString account = ui->account->text().trimmed();
        QString password = ui->password->text();
        if (account.isEmpty() || password.isEmpty()) {
            ui->statusBar->setText(tr("Enter your account and password."));
            (account.isEmpty() ? ui->account : ui->password)->setFocus();
            return;
        }
        // 动态码只拼接到本次认证请求，不写入配置或钥匙串。
        if (otpRequired) {
            const QString otp = requestOtp();
            if (otp.isEmpty() || !rpc->isConnected()) {
                return;
            }
            password += otp;
        }
        args = {{"host", gateway}, {"username", account}, {"password", password},
                {"group", ui->group->currentData().toString()}, {"secret", ""}};
    }
    startConnection(reconnect, args);
}

void MistBridge::startConnection(bool reconnect, const QJsonObject &args)
{
    setBusy(true);
    ui->statusBar->setText(tr("Connecting…"));
    trayIcon->setIcon(iconConnecting);
    rpc->callAsync(reconnect ? "reconnect" : "connect", reconnect ? RECONNECT : CONNECT, args,
                   [this, reconnect](const QJsonValue &result) {
        if (result.isObject()) {
            trayIcon->setIcon(iconNotConnected);
            setBusy(false);
            const QString message = result.toObject().value("message").toString();
            if (reconnect) {
                connectVPN();
            } else {
                showNormal();
                if (webAuth) {
                    // 旧服务忽略 Web 令牌后会误走普通组校验，更换主机无法解决。
                    if (message.startsWith("available user groups are:")) {
                        ui->statusBar->setText(tr("Update and restart vpnagent to use web sign-in."));
                        return;
                    }
                    discoverGateway();
                }
                ui->statusBar->setText(message);
            }
            return;
        }
        ui->statusBar->setText(result.toString());
        if (!reconnect && !webAuth) {
            const QString username = ui->account->text().trimmed();
            QJsonObject saved{{"url", ui->host->text()}, {"group", ui->group->currentData().toString()}};
            // 认证成功后才保存账号，配置文件中不包含密码和动态码。
            if (ui->checkBoxRemember->isChecked()) {
                if (configManager->config["gateway"].toObject()["username"].toString() != username) {
                    forgetPassword();
                }
                saved["username"] = username;
                keyChain->writeKey(gateway + "/" + username, ui->password->text());
            }
            configManager->config["gateway"] = saved;
            saveConfig();
        }
        emit vpnConnected();
    });
}

void MistBridge::disconnectVPN()
{
    if(rpc->isConnected()) {
        setBusy(true);
        // because on_buttonConnect_clicked, must check m_vpnConnected outside
        rpc->callAsync("disconnect", DISCONNECT);
        activeDisconnect = true;
    }
}

void MistBridge::getVPNStatus()
{
    rpc->callAsync("status", STATUS, [this](const QJsonValue & result) {
        const QJsonObject &status = result.toObject();
        if (m_vpnConnected && !status.contains("code")) {
            ui->labelChannelType->setText(status["DtlsConnected"].toBool() ? "DTLS" : "TLS");
            ui->labelTlsCipherSuite->setText(status["TLSCipherSuite"].toString());
            ui->labelDtlsCipherSuite->setText(status["DTLSCipherSuite"].toString());
            ui->labelDTLSPort->setText(status["DTLSPort"].toString());
            ui->labelServerAddress->setText(status["ServerAddress"].toString());
            ui->labelLocalAddress->setText(status["LocalAddress"].toString());
            const QString address = status["VPNAddress"].toString();
            ui->labelVPNAddress->setText(address);
            ui->assignedIp->setText(address.isEmpty() ? "—" : address);
            ui->labelMTU->setText(QString::number(status["MTU"].toInt()));
            ui->labelDNS->setText(status["DNS"].toVariant().toStringList().join(","));

            if (!ui->buttonDetails->isEnabled()) {
                ui->buttonDetails->setEnabled(true);
                splitTunnel->setStatus(status);
                detailDialog->setRoutes(status["SplitExclude"].toArray(), status["SplitInclude"].toArray());
            }
        }
    });
}

void MistBridge::on_buttonConnect_clicked()
{
    if(rpc && rpc->isConnected()) {
        if(m_vpnConnected) {
            disconnectVPN();
        } else {
            connectVPN();
        }
    }
}

void MistBridge::on_buttonViewLog_clicked()
{
    QString filePath = tempLocation + "/vpnagent.log";
    QFile loadFile(filePath);
    if(!loadFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        error(tr("Couldn't open log file"), this);
        return;
    }
    TextBrowser textBrowser(tr("Log Viewer"),this);


    QString data = loadFile.readAll();
    textBrowser.setText(data);
    loadFile.close();

    // 创建文件系统监视器
    QFileSystemWatcher watcher;
    watcher.addPath(filePath);

    // 监视文件变化的信号槽连接
    QObject::connect(&watcher, &QFileSystemWatcher::fileChanged, [&]() {
        QFile updatedFile(filePath);
        if (updatedFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
            // 重新读取文件内容
            data = updatedFile.readAll();
            textBrowser.setText(data);
            updatedFile.close();
        }
    });

    textBrowser.exec();
}

void MistBridge::on_buttonDetails_clicked()
{
    detailDialog->exec();
}

void MistBridge::on_buttonSecurityTips_clicked()
{
    QString readme = "README.md";
    if (QLocale::system().name() == "zh_CN") {
        readme = "README_zh_CN.md";
    }
    QFile loadFile(":/resource/" + readme);
    if(!loadFile.open(QIODevice::ReadOnly)) {
        error(tr("Couldn't open README.md"), this);
        return;
    }
    QByteArray data = loadFile.readAll();
    TextBrowser textBrowser(tr("Security Tips"),this);
    textBrowser.setMarkdown(data);
    textBrowser.exec();
}
