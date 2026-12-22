#include "anylink.h"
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
#include "textbrowser.h"
#include "ui_anylink.h"

#if defined(Q_OS_MACOS)
#include "macdockiconhandler.h"
#endif

AnyLink::AnyLink(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::AnyLink), m_vpnConnected(false)
{
    ui->setupUi(this);
#ifndef Q_OS_MACOS
    setWindowFlags(Qt::Dialog);
#else
    setWindowFlags(Qt::CustomizeWindowHint | Qt::WindowTitleHint | Qt::WindowMinimizeButtonHint
                   | Qt::WindowCloseButtonHint);
#endif
    setWindowTitle(tr("MistBridge") + " v" + appVersion);

    // 使用普通列表委托，去掉系统菜单的勾选列和额外缩进。
    auto *options = new QListView(ui->group);
    options->setObjectName("groupOptions");
    ui->group->setView(options);
    ui->group->setItemDelegate(new QStyledItemDelegate(ui->group));
    // 从导航中移除状态页，保留后台状态更新仍引用的控件。
    ui->tabWidget->removeTab(ui->tabWidget->indexOf(ui->tabStatus));
    loadStyleSheet(":/resource/style.qss");
    setWindowIcon(QIcon(":/assets/anylink64.png"));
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
    connect(ui->next, &QPushButton::clicked, this, &AnyLink::discoverGateway);
    connect(ui->host, &QLineEdit::returnPressed, ui->next, &QPushButton::click);
    connect(ui->back, &QPushButton::clicked, this, &AnyLink::showHost);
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
    connect(ui->buttonDisconnect, &QPushButton::clicked, this, &AnyLink::disconnectVPN);
    showHost();
}

void AnyLink::showHost()
{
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
void AnyLink::discoverGateway()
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
        if (reply->error() != QNetworkReply::NoError) {
            ui->statusBar->setText(tr("Host verification failed: %1").arg(reply->errorString()));
            return;
        }

        // 只接受认证表单内的组列表；门户首页和跳转页面均不表示验证通过。
        QXmlStreamReader xml(reply->readAll());
        bool auth = xml.readNextStartElement() && xml.name() == u"config-auth"
                    && xml.attributes().value("type") == u"auth-request";
        bool form = false, groups = false, username = false, password = false;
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
            if (xml.name() == u"form") {
                form = true;
            } else if (form && xml.name() == u"input") {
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
        if (xml.hasError() || !username || !password || ui->group->count() == 0) {
            ui->statusBar->setText(tr("No valid sign-in form received. Check the host address."));
            return;
        }
        gateway = url.authority(QUrl::FullyEncoded);
        ui->statusBar->setText(otpRequired ? tr("Host verified · OTP required") : tr("Host verified"));
        if (!rpc->isConnected()) {
            ui->statusBar->setText(tr("Local VPN service unavailable"));
        }
        showLogin();
    });
}

void AnyLink::showLogin()
{
    for (int i = 1; i < ui->tabWidget->count(); ++i) {
        ui->tabWidget->setTabVisible(i, true);
    }
    ui->tabWidget->tabBar()->show();
    ui->hostForm->hide();
    ui->loginForm->show();
    ui->heading->setText(tr("Gateway sign-in"));
    ui->subtitle->setText(gateway);
    ui->account->setFocus();
    const auto saved = configManager->config["gateway"].toObject();
    if (saved["url"].toString() != ui->host->text()) {
        // 只有新主机通过验证才替换本地配置，输错地址仍保留原配置。
        ui->checkBoxRemember->setChecked(false);
        configManager->config["gateway"] = QJsonObject{{"url", ui->host->text()}};
        saveConfig();
    } else {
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
    setBusy(false);
}

void AnyLink::forgetPassword()
{
    const auto saved = configManager->config["gateway"].toObject();
    const QString account = saved["username"].toString();
    if (configManager->config["rememberPassword"].toBool() && !account.isEmpty()) {
        const QUrl url(saved["url"].toString());
        keyChain->deleteKey(url.authority(QUrl::FullyEncoded) + "/" + account);
    }
}

void AnyLink::setBusy(bool busy)
{
    bool editable = !busy && !m_vpnConnected;
    ui->account->setEnabled(editable);
    ui->password->setEnabled(editable);
    ui->group->setEnabled(editable);
    ui->back->setEnabled(editable);
    ui->checkBoxRemember->setEnabled(editable);
    ui->tabSetting->setEnabled(editable);
    ui->buttonConnect->setEnabled(!busy && rpc->isConnected());
    actionConnect->setEnabled(editable && !gateway.isEmpty() && rpc->isConnected());
    actionDisconnect->setEnabled(!busy && m_vpnConnected);
    ui->buttonDisconnect->setEnabled(actionDisconnect->isEnabled());
}

AnyLink::~AnyLink() { delete ui; }

void AnyLink::closeEvent(QCloseEvent *event)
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

void AnyLink::showEvent(QShowEvent *event)
{
    if(trayIcon == nullptr) {
        afterShowOneTime();
    }
    event->accept();
}

void AnyLink::center()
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

void AnyLink::loadStyleSheet(const QString &styleSheetFile)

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

void AnyLink::createTrayActions()
{
    actionConnect = new QAction(tr("Connect Gateway"), this);
    // not lambda must have this
    connect(actionConnect, &QAction::triggered, this, &AnyLink::connectVPN);

    actionDisconnect = new QAction(tr("Disconnect Gateway"), this);
    connect(actionDisconnect, &QAction::triggered, this, &AnyLink::disconnectVPN);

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

void AnyLink::createTrayIcon()
{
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
    // Note: On macOS, the Dock icon is used to provide the tray's functionality.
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

void AnyLink::initConfig()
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

void AnyLink::afterShowOneTime()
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
    connect(this, &AnyLink::vpnConnected, this, [this]() {
        m_vpnConnected = true;
        ui->tabWidget->setCurrentWidget(ui->tabGateway);
        ui->loginForm->hide();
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

    connect(this, &AnyLink::vpnClosed, [this]() {
        // 服务未就绪也可能发出关闭信号，只有已连接页面需要恢复登录表单。
        if (m_vpnConnected) {
            trafficTimer.stop();
            resetTraffic();
            ui->connectedForm->hide();
            ui->assignedIp->clear();
            ui->heading->setText(tr("Gateway sign-in"));
            ui->loginForm->show();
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
        if (!activeDisconnect) {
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

void AnyLink::resetTraffic()
{
    sampleClock.invalidate();
    ui->upload->reset();
    ui->download->reset();
}

void AnyLink::resetVPNStatus()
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

void AnyLink::saveConfig()
{
    configManager->saveConfig();
}

/**
 * called by JsonRpcWebSocketClient::connected and every time setting changed
 */
void AnyLink::configVPN()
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
QString AnyLink::requestOtp()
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

void AnyLink::connectVPN(bool reconnect)
{
    if (!rpc || !rpc->isConnected() || gateway.isEmpty() || !ui->buttonConnect->isEnabled() || m_vpnConnected) {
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
                ui->statusBar->setText(message);
            }
            return;
        }
        if (!reconnect) {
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
        ui->statusBar->setText(result.toString());
        emit vpnConnected();
    });
}

void AnyLink::disconnectVPN()
{
    if(rpc->isConnected()) {
        setBusy(true);
        // because on_buttonConnect_clicked, must check m_vpnConnected outside
        rpc->callAsync("disconnect", DISCONNECT);
        activeDisconnect = true;
    }
}

void AnyLink::getVPNStatus()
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

void AnyLink::on_buttonConnect_clicked()
{
    if(rpc && rpc->isConnected()) {
        if(m_vpnConnected) {
            disconnectVPN();
        } else {
            connectVPN();
        }
    }
}

void AnyLink::on_buttonViewLog_clicked()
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

void AnyLink::on_buttonDetails_clicked()
{
    detailDialog->exec();
}

void AnyLink::on_buttonSecurityTips_clicked()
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
