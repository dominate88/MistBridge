#pragma once

#include <QNetworkAccessManager>
#include <QTemporaryDir>
#include <memory>

class QProgressDialog;
class QWidget;

// 每次只保留一个更新任务，下载和解包完成后才交给外部进程。
class Updater : public QObject
{
    Q_OBJECT
public:
    explicit Updater(QWidget *parent);
    void check(bool manual);

private:
    void finish(const QString &message = {});
    void download(const QJsonObject &asset);
    void install();

    QWidget *window;
    QNetworkAccessManager network;
    QProgressDialog *progress = nullptr;
    std::unique_ptr<QTemporaryDir> stage;
    bool busy = false;
    bool interactive = false;
};
