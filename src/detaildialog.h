#ifndef DETAILDIALOG_H
#define DETAILDIALOG_H

#include <QDialog>
#include <QJsonArray>

namespace Ui {
class DetailDialog;
}

class MistBridge;
class DetailDialog : public QDialog
{
    Q_OBJECT

public:
    explicit DetailDialog(MistBridge *parent);
    ~DetailDialog();

    void setRoutes(const QJsonArray &excludes, const QJsonArray &includes);
    void clear();
    void setTraffic(qint64 sent, qint64 received);
private:
    Ui::DetailDialog *ui;

    QString format(double bytes);  // typedef quint64 qulonglong;
};

#endif // DETAILDIALOG_H
