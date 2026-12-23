#include "detaildialog.h"
#include "ui_detaildialog.h"
#include "mistbridge.h"
#include <QHostAddress>

DetailDialog::DetailDialog(MistBridge *parent) :
    QDialog(parent),
    ui(new Ui::DetailDialog)
{
    ui->setupUi(this);
    // 路由由网关管理，详情页也只允许查看。
    ui->tableExcluded->setEditTriggers(QAbstractItemView::NoEditTriggers);
    ui->tableSecured->setEditTriggers(QAbstractItemView::NoEditTriggers);
    ui->tableExcluded->setColumnCount(2);
    ui->tableSecured->setColumnCount(2);

    QStringList head = { tr("Destination"), tr("Prefix")};
    ui->tableExcluded->setHorizontalHeaderLabels(head);
    ui->tableSecured->setHorizontalHeaderLabels(head);

    setFixedSize(geometry().width(), geometry().height());
}

DetailDialog::~DetailDialog()
{
    delete ui;
}

void DetailDialog::setRoutes(const QJsonArray &excludes, const QJsonArray &includes)
{
//    for(auto it = excludes->constBegin(); it != excludes->constEnd(); it++) {}
    for(int i = 0; i < excludes.size(); i++) {
        QPair<QHostAddress, int> cidr = QHostAddress::parseSubnet(excludes[i].toString());
        QTableWidgetItem *ip = new QTableWidgetItem(static_cast<QHostAddress>(cidr.first).toString());
        QTableWidgetItem *mask = new QTableWidgetItem(QString::number(cidr.second));

        ui->tableExcluded->insertRow(i);
        ui->tableExcluded->setItem(i, 0, ip);
        ui->tableExcluded->setItem(i, 1, mask);
    }

    for(int i = 0; i < includes.size(); i++) {
        QPair<QHostAddress, int> cidr = QHostAddress::parseSubnet(includes[i].toString());
        QTableWidgetItem *ip = new QTableWidgetItem(static_cast<QHostAddress>(cidr.first).toString());
        QTableWidgetItem *mask = new QTableWidgetItem(QString::number(cidr.second));

        ui->tableSecured->insertRow(i);
        ui->tableSecured->setItem(i, 0, ip);
        ui->tableSecured->setItem(i, 1, mask);
    }

    ui->tableExcluded->horizontalHeader()->resizeSections(QHeaderView::ResizeToContents);
    ui->tableSecured->horizontalHeader()->resizeSections(QHeaderView::ResizeToContents);

    ui->tableExcluded->setCurrentCell(-1, -1);
}

void DetailDialog::clear()
{
    ui->tableExcluded->setRowCount(0);
    ui->tableSecured->setRowCount(0);

    ui->labelBytesSent->clear();
    ui->labelBytesReceived->clear();
}

QString DetailDialog::format(double bytes)
{
    QString unit;
    // use 1000 not 1024 same as ip -h -s link show dev tun0
    if(bytes < 1000) {
        unit = "B";
    } else if(bytes < 1000000) {  // 1024*1024
        bytes /= 1000;
        unit = "KB";
    } else if(bytes < 1000000000) {  // 1024*1024*1024
        bytes /= 1000000;
        unit = "MB";
    } else {
        bytes /= 1000000000;
        unit = "GB";
    }
    return QString("%1 %2").arg(QString::number(bytes, 'f', 2)).arg(unit);
}


// 与网关速率卡片共用同一次统计结果，详情仍显示累计字节。
void DetailDialog::setTraffic(qint64 sent, qint64 received)
{
    ui->labelBytesSent->setText(format(sent));
    ui->labelBytesReceived->setText(format(received));
}
