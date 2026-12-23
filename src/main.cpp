#include "mistbridge.h"
#include "common.h"
#include "configmanager.h"
#include <QApplication>
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QTranslator>
#if defined(Q_OS_LINUX) || defined(Q_OS_MACOS) || defined(Q_OS_WIN)
#include "singleapplication.h"
#endif
#include <QDesktopServices>

void outdateCheck(QWidget *parent)
{
    if (QDate::currentDate().daysTo(QDate(2030, 5, 1)) < 0) {
        error(QObject::tr("The current version of the software has expired, please install the "
                          "latest version!"),
              parent);
    }
}

int main(int argc, char *argv[])
{
    qSetMessagePattern("%{type}:[%{file}:%{line}]  %{message}");
    //    qDebug() << QStyleFactory::keys();
    //    QApplication::setStyle("fusion");
    QApplication::setApplicationName("MistBridge");
    configLocation = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
//    qDebug() << configLocation;
    tempLocation = QStandardPaths::writableLocation(QStandardPaths::TempLocation);

#if defined(Q_OS_LINUX) || defined(Q_OS_MACOS) || defined(Q_OS_WIN)
    SingleApplication app(argc, argv);
#else
    QApplication app(argc, argv);
#endif
    // 首次升级只移动旧目录，不覆盖已有配置，也不复制明文密码。
    QDir configDir(configLocation);
    const QString oldConfig = QDir::cleanPath(configDir.filePath("../AnyLink"));
    if (!configDir.exists() && QFile::exists(oldConfig + "/config.json")
        && !QDir().rename(oldConfig, configLocation)) {
        error(QObject::tr("Could not move settings from %1 to %2.").arg(oldConfig, configLocation));
        return 1;
    }
    QDir().mkpath(configLocation);
    configManager = new ConfigManager();
    // Multiple translation files can be installed.
    // Translations are searched for in the reverse order in which they were installed
    QTranslator myTranslator; // must global

    if(configManager->loadConfig(Json)) {
        if(configManager->config["local"].toBool()) {
//            qDebug() << QLocale::system().name();
            // embedded in qrc
            if(myTranslator.load(QLocale(), QLatin1String("mistbridge"), QLatin1String("_"), QLatin1String(":/i18n"))) {
                app.installTranslator(&myTranslator);
            }
        }
    }


    MistBridge w;
    w.show();

    outdateCheck(&w);

    QApplication::setQuitOnLastWindowClosed(false);
    QObject::connect(&app, &SingleApplication::instanceStarted, &w, &MistBridge::showNormal);

    return app.exec();
}
