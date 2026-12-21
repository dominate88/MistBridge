#pragma once

#include <QWidget>

// 每个方向保留最近 30 个有效速率样本，首个累计值只用于建立基线。
class SpeedCard : public QWidget
{
public:
    explicit SpeedCard(QWidget *parent = nullptr);
    void setup(const QString &title, const QColor &color);
    void sample(qint64 bytes, qint64 elapsedMs);
    void reset();

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QColor accent;
    QString title;
    QString rate;
    qint64 previous = -1;
    QList<double> history;
};
