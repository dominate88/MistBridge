#include "common.h"
#include "configmanager.h"
#include <QMessageBox>

// 网关可能按 User-Agent 识别客户端，协议标识沿用改名前的值。
QString agentName = "AnyLink Secure Client";

QString appVersion = MIST_VERSION;

QString configLocation = "";
QString tempLocation = "";
ConfigManager *configManager = nullptr;

void error(const QString &message, QWidget *parent)
{
    QMessageBox msgBox(QMessageBox::Critical, QObject::tr("Error"), message, QMessageBox::Ok, parent);
    msgBox.exec();
}

void info(const QString &message, QWidget *parent)
{
    QMessageBox msgBox(QMessageBox::Information, QObject::tr("Tips"), message, QMessageBox::Ok, parent);
    msgBox.exec();
}
