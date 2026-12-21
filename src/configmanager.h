#ifndef CONFIGMANAGER_H
#define CONFIGMANAGER_H

#include "common.h"
#include <QObject>
#include <QJsonObject>

class ConfigManager : public QObject
{
    Q_OBJECT
public:
    explicit ConfigManager(QObject *parent = nullptr);

    QJsonObject config{{"gateway", QJsonObject{}},
                       {"rememberPassword", false},
                       {"minimize", false}, // 首次连接默认展示状态页，已有配置仍按用户选择加载。
                       {"block", true},
                       {"debug", false},
                       {"local", true},
                       {"no_dtls", false},
                       {"cisco_compat", false}};
    bool loadConfig(SaveFormat saveFormat);
    void saveConfig(SaveFormat saveFormat);
    void saveConfig();
};

#endif // CONFIGMANAGER_H
