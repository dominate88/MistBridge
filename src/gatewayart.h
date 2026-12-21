#pragma once

#include <QWidget>
#include <QPixmap>
#include <QTimer>

// 仅在网关页可见时绘制轨道与流光。
class GatewayArt : public QWidget
{
public:
    explicit GatewayArt(QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *) override;
    void showEvent(QShowEvent *) override;
    void hideEvent(QHideEvent *) override;

private:
    QPixmap background;
    QTimer timer;
    int frame = 0;
};
