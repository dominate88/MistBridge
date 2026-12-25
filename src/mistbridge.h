#ifndef MISTBRIDGE_H
#define MISTBRIDGE_H

#include <QWidget>
#include <QIcon>
#include <QTimer>
#include <QElapsedTimer>

QT_BEGIN_NAMESPACE
namespace Ui {
class MistBridge;
}
QT_END_NAMESPACE

class JsonRpcWebSocketClient;
class QNetworkAccessManager;
class KeyChainClass;
class DetailDialog;
class Updater;
class SplitTunnel;
class QSystemTrayIcon;
class QMenu;
class QComboBox;

class MistBridge : public QWidget
{
    Q_OBJECT

public:
    enum { STATUS, CONFIG, CONNECT, DISCONNECT, RECONNECT, INTERFACE, ABORT, STAT };

    MistBridge(QWidget *parent = nullptr);
    ~MistBridge();

    JsonRpcWebSocketClient *rpc = nullptr;

signals:
    void vpnConnected();
    void vpnClosed();

    // QWidget interface
protected:
    void closeEvent(QCloseEvent *event) override;
    void showEvent(QShowEvent *event) override;
#ifdef Q_OS_MACOS
    bool eventFilter(QObject *watched, QEvent *event) override;
#endif

private:
#ifdef Q_OS_MACOS
    // 记录页签按下位置，区分点击切页和拖动窗口。
    QPoint pressPosition;
    QPoint dragOffset;
    bool headerPressed = false;
    bool draggingWindow = false;
#endif
    Ui::MistBridge *ui;
    QSystemTrayIcon *trayIcon = nullptr;
    QMenu *trayIconMenu;
    QComboBox *iconComboBox;
    QAction *actionConnect = nullptr, *actionDisconnect, *actionQuit, *actionConfig;
    QTimer timer;
    QTimer trafficTimer;
    QElapsedTimer sampleClock;

    void resetTraffic();

    // 托盘头像在创建托盘时绘制，窗口仍用应用图标。
    QIcon iconConnected, iconNotConnected, iconConnecting;

// #if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
    // 托盘头像在创建托盘时绘制，窗口仍用应用图标。
//    QIcon iconConnected, iconNotConnected, iconConnecting;
// #else
//    QIcon iconConnected = QIcon(":/assets/connected.png");
//    QIcon iconNotConnected = QIcon(":/assets/notconnected.png");
//    QIcon iconConnecting = QIcon(":/assets/connecting.png");
// #endif

    QNetworkAccessManager *network;
    KeyChainClass *keyChain;
    Updater *updater;
    QString gateway;
    QWidget *webAuth = nullptr;
    bool otpRequired = false;
    SplitTunnel *splitTunnel = nullptr;

    void showHost();
    void discoverGateway();
    void setBusy(bool busy);
    void showLogin(const QUrl &webUrl);
    void startConnection(bool reconnect, const QJsonObject &args);
    QString requestOtp();
    void forgetPassword();
    bool m_vpnConnected;
    bool activeDisconnect = false;
    DetailDialog *detailDialog = nullptr;

    void center();
    void loadStyleSheet(const QString &styleSheetFile);

    void createTrayActions();
    void createTrayIcon();
    void initConfig();
    void afterShowOneTime();

    void resetVPNStatus();

    void saveConfig();

private slots:
    void configVPN();
    void connectVPN(bool reconnect = false);
    void disconnectVPN();
    void getVPNStatus();

    //  QMetaObject::connectSlotsByName
    void on_buttonConnect_clicked();
    void on_buttonViewLog_clicked();
    void on_buttonDetails_clicked();
    void on_buttonSecurityTips_clicked();
};
#endif // MISTBRIDGE_H
