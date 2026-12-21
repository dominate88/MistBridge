#include "speedcard.h"
#include <QPainter>
#include <QPainterPath>
#include <algorithm>

SpeedCard::SpeedCard(QWidget *parent) : QWidget(parent)
{
    setFixedHeight(136);
    reset();
}

void SpeedCard::setup(const QString &label, const QColor &color)
{
    title = label;
    accent = color;
    setAccessibleName(title);
}

void SpeedCard::reset()
{
    previous = -1;
    history.clear();
    rate = QStringLiteral("—");
    setAccessibleDescription(rate);
    update();
}

void SpeedCard::sample(qint64 bytes, qint64 elapsedMs)
{
    // 重连或计数器回退时重新采样，避免显示负速率或跨会话尖峰。
    if (previous < 0 || bytes < previous || elapsedMs <= 0) {
        reset();
        previous = bytes;
        return;
    }
    double speed = (bytes - previous) * 1000.0 / elapsedMs;
    previous = bytes;
    history.append(speed);
    if (history.size() > 30) {
        history.removeFirst();
    }
    const char *units[] = {"B/s", "KB/s", "MB/s", "GB/s"};
    int unit = 0;
    while (speed >= 1000 && unit < 3) {
        speed /= 1000;
        ++unit;
    }
    rate = QString::number(speed, 'f', unit ? 2 : 0) + " " + units[unit];
    setAccessibleDescription(rate);
    update();
}

void SpeedCard::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF card = QRectF(rect()).adjusted(.5, .5, -.5, -.5);
    QLinearGradient surface(0, 0, 0, height());
    surface.setColorAt(0, QColor("#192744"));
    surface.setColorAt(1, QColor("#101a33"));
    p.setBrush(surface);
    p.setPen(QColor("#304363"));
    p.drawRoundedRect(card, 14, 14);

    QFont label = font();
    label.setPixelSize(14);
    p.setFont(label);
    p.setPen(accent);
    p.drawText(16, 28, title);
    label.setPixelSize(21);
    label.setBold(true);
    p.setFont(label);
    p.setPen(Qt::white);
    p.drawText(16, 61, rate);

    // 时间轴从右向左填充，未采样的部分保持空白。
    const double base = height() - 16;
    p.setPen(QColor("#2b3d5c"));
    p.drawLine(QPointF(16, base), QPointF(width() - 16, base));
    if (history.isEmpty()) {
        return;
    }
    const double peak = qMax(1.0, *std::max_element(history.begin(), history.end()));
    const double step = (width() - 32.0) / 29;
    const double start = width() - 16 - (history.size() - 1) * step;
    QPainterPath curve(QPointF(start, base - 38 * history.first() / peak));
    for (int i = 1; i < history.size(); ++i) {
        curve.lineTo(start + i * step, base - 38 * history[i] / peak);
    }
    const QPointF end = curve.currentPosition();
    p.strokePath(curve, QPen(accent, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    curve.lineTo(end.x(), base);
    curve.lineTo(start, base);
    QLinearGradient fill(0, base - 38, 0, base);
    QColor tint = accent;
    tint.setAlpha(100);
    fill.setColorAt(0, tint);
    tint.setAlpha(0);
    fill.setColorAt(1, tint);
    p.fillPath(curve, fill);
    p.setPen(Qt::NoPen);
    p.setBrush(accent);
    p.drawEllipse(end, 3, 3);
}
