#pragma once

#include <QChartView>
#include <QColor>
#include <QDateTimeAxis>
#include <QLineSeries>
#include <QPointF>
#include <QValueAxis>
#include <QVector>

// 单序列时间曲线控件：X 轴为时间，Y 轴为数值，保留最近 maxPoints 个点实现滑动窗口。
class TelemetryChart : public QChartView
{
    Q_OBJECT
public:
    explicit TelemetryChart(const QString &title, const QString &unit, const QColor &color,
                            int maxPoints = 120, int decimals = 1, QWidget *parent = nullptr);

    // x 为毫秒时间戳
    void appendPoint(qint64 tsMs, double value);
    void setPoints(const QVector<QPointF> &points);
    void clear();

private:
    void rebuild();

    QChart *m_chart = nullptr;
    QLineSeries *m_series = nullptr;
    QDateTimeAxis *m_axisX = nullptr;
    QValueAxis *m_axisY = nullptr;
    QVector<QPointF> m_points;
    QString m_unit;
    QColor m_color;
    int m_maxPoints = 120;
    QString m_yFormat;
};