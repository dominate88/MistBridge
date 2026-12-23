#include "gatewayart.h"
#include <QPainter>
#include <QPainterPath>
#include <QtMath>

GatewayArt::GatewayArt(QWidget *parent)
    : QWidget(parent), background(":/assets/gateway.svg")
{
    connect(&timer, &QTimer::timeout, this, [this]() {
        frame = (frame + 1) % 360;
        update();
    });
}

void GatewayArt::showEvent(QShowEvent *)
{
    timer.start(40);
}

void GatewayArt::hideEvent(QHideEvent *)
{
    timer.stop();
}

void GatewayArt::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    // 延展上下边缘的渐变，保持盾牌、品牌文字和动画的尺寸与位置。
    const int inset = (height() - minimumHeight()) / 2;
    if (inset > 0) {
        p.drawPixmap(0, 0, width(), inset, background, 0, 0, background.width(), 1);
        p.drawPixmap(0, height() - inset - 1, width(), inset + 1, background,
                     0, background.height() - 1, background.width(), 1);
    }
    p.translate(0, inset);
    p.drawPixmap(0, 0, width(), minimumHeight(), background);
    const double phase = qDegreesToRadians(double(frame));

    // 星点位置固定，只改变亮度，避免重绘时随机闪烁。
    for (int i = 1; i <= 90; ++i) {
        QPointF point(i * 73 % 307, i * i * 13 % 451);
        if (QLineF(point, QPointF(155, 216)).length() > 95) {
            p.setPen(QPen(QColor(160, 227, 255, 125 + 90 * qSin(i + phase * 2)), 1 + i % 3 * .45));
            p.drawPoint(point);
        }
    }
    QFont brand = font();
    brand.setPixelSize(24);
    brand.setBold(true);
    p.setFont(brand);
    p.setPen(Qt::white);
    p.drawText(26, 47, "MistBridge");
    brand.setPixelSize(10);
    brand.setLetterSpacing(QFont::AbsoluteSpacing, 2);
    p.setFont(brand);
    p.setPen(QColor("#82cdff"));
    p.drawText(28, 66, "SECURE VPN");

    // 两条弧光沿盾牌外圈运动，中心图案保持静止。
    p.save();
    p.translate(155, 216);
    p.rotate(frame);
    for (int i = 0; i < 2; ++i) {
        QColor light(i ? "#d2acff" : "#64ffff");
        QConicalGradient trail(0, 0, 0);
        trail.setColorAt(0, light);
        trail.setColorAt(.22, Qt::transparent);
        trail.setColorAt(1, Qt::transparent);
        p.setPen(QPen(trail, 2));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(), 113, 113);
        QRadialGradient glow(113, 0, 14);
        glow.setColorAt(0, Qt::white);
        glow.setColorAt(.18, light);
        glow.setColorAt(1, Qt::transparent);
        p.setPen(Qt::NoPen);
        p.setBrush(glow);
        p.drawEllipse(QPointF(113, 0), 14, 14);
        p.rotate(180);
    }
    p.restore();
    p.setBrush(Qt::NoBrush);
    QLinearGradient wave(0, 0, width(), 0);
    wave.setColorAt(0, QColor("#15ecff"));
    wave.setColorAt(.45, QColor("#4c8cff"));
    wave.setColorAt(1, QColor("#db71ff"));
    p.setPen(QPen(wave, .8));
    for (int i = 0; i < 34; ++i) {
        p.setOpacity(.8 - i * .02);
        QPainterPath line;
        line.moveTo(-1, 350 + i * 3);
        line.cubicTo(95, 435 - i * 2 + 18 * qSin(phase), 200, 295 + i * 5,
                     311, 378 + i * 2 + 18 * qCos(phase));
        p.drawPath(line);
    }
}
