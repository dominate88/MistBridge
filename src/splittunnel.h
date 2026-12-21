#pragma once

#include <QJsonObject>
#include <QWidget>

class QLabel;
class QListWidget;

// 只展示当前会话的网关策略，断开后不保留旧规则。
class SplitTunnel : public QWidget
{
    Q_OBJECT
public:
    explicit SplitTunnel(QWidget *parent);
    void setStatus(const QJsonObject &status);

signals:
    void finished();

private:
    QLabel *hint;
    QListWidget *rules;
};
