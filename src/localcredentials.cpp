#include "keychainclass.h"
#include "common.h"
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

// 客户端只记住最后一次成功登录的网关和账号，密码与普通配置分开保存。
static QString passwordPath()
{
    return configLocation + "/credentials.json";
}

KeyChainClass::KeyChainClass(QObject *parent) : QObject(parent)
{
}

void KeyChainClass::readKey(const QString &key)
{
    QFile file(passwordPath());
    if (!file.exists()) {
        return;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        emit error(file.errorString());
        return;
    }
    // 配置与密码文件可能分别被替换，必须同时匹配网关和账号。
    const auto password = QJsonDocument::fromJson(file.readAll()).object().value(key);
    if (password.isString()) {
        emit keyRestored(key, password.toString());
    }
}

void KeyChainClass::writeKey(const QString &key, const QString &value)
{
    // 文件内是明文密码，先收紧临时文件权限，再写入并原子替换。
    QSaveFile file(passwordPath());
    const auto data = QJsonDocument(QJsonObject{{key, value}}).toJson(QJsonDocument::Compact);
    if (!file.open(QIODevice::WriteOnly)
        || !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner)
        || file.write(data) != data.size() || !file.commit()) {
        emit error(file.errorString());
        return;
    }
    emit keyStored(key);
}

void KeyChainClass::deleteKey(const QString &key)
{
    QFile file(passwordPath());
    if (file.exists() && !file.remove()) {
        emit error(file.errorString());
        return;
    }
    emit keyDeleted(key);
}
