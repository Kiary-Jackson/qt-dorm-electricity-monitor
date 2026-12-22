#include "charts.h"

#include <QChart>
#include <QDateTime>
#include <QDateTimeAxis>
#include <QLineSeries>
#include <QPainter>
#include <QValueAxis>
#include <QtMath>

TelemetryChart::TelemetryChart(const QString &title, const QString &unit, const QColor &color,
                               int maxPoints, int decimals, QWidget *parent)
    : QChartView(parent), m_color(color), m_maxPoints(qMax(2, maxPoints))
{
    m_yFormat = decimals <= 0 ? QStringLiteral("%.0f") : QStringLiteral("%.1f");
    if (decimals >= 2)
        m_yFormat = QStringLiteral("%.2f");

    m_chart = new QChart();
    m_chart->setTitle(title + QStringLiteral(" (") + unit + QStringLiteral(")"));
    m_chart->legend()->hide();
    m_chart->setBackgroundBrush(QColor(255, 255, 255));
    m_chart->setMargins(QMargins(6, 6, 6, 4));
    m_chart->setAnimationOptions(QChart::NoAnimation);

    m_series = new QLineSeries();
    QPen pen(color);
    pen.setWidthF(2.0);
    m_series->setPen(pen);
    m_chart->addSeries(m_series);

    m_axisX = new QDateTimeAxis();
    m_axisX->setFormat(QStringLiteral("HH:mm:ss"));
    m_axisX->setTickCount(4);
    m_axisX->setLabelsColor(QColor(87, 96, 106));
    m_chart->addAxis(m_axisX, Qt::AlignBottom);
    m_series->attachAxis(m_axisX);

    m_axisY = new QValueAxis();
    m_axisY->setLabelFormat(m_yFormat);
    m_axisY->setTickCount(4);
    m_axisY->setLabelsColor(QColor(87, 96, 106));
    m_chart->addAxis(m_axisY, Qt::AlignLeft);
    m_series->attachAxis(m_axisY);

    setChart(m_chart);
    setRenderHint(QPainter::Antialiasing);
    setMinimumHeight(200);
    setFrameShape(QFrame::NoFrame);
    setStyleSheet(QStringLiteral("QChartView{background:#ffffff;border:1px solid #d0d7de;border-radius:8px;}"));
}

void TelemetryChart::appendPoint(qint64 tsMs, double value)
{
    m_points.append(QPointF(static_cast<qreal>(tsMs), value));
    while (m_points.size() > m_maxPoints)
        m_points.removeFirst();
    rebuild();
}

void TelemetryChart::setPoints(const QVector<QPointF> &points)
{
    m_points = points;
    if (m_points.size() > m_maxPoints) {
        // 超出显示上限时等间隔抽稀，保留首尾趋势
        QVector<QPointF> sampled;
        const int n = m_points.size();
        const int step = (n + m_maxPoints - 1) / m_maxPoints;
        for (int i = 0; i < n; i += step)
            sampled.append(m_points.at(i));
        if (sampled.isEmpty() || sampled.last().x() != m_points.last().x())
            sampled.append(m_points.last());
        m_points = sampled;
    }
    rebuild();
}

void TelemetryChart::clear()
{
    m_points.clear();
    m_series->clear();
}

void TelemetryChart::rebuild()
{
    m_series->clear();
    if (m_points.isEmpty())
        return;

    double minY = m_points.first().y();
    double maxY = minY;
    for (const QPointF &p : m_points) {
        m_series->append(p);
        minY = qMin(minY, p.y());
        maxY = qMax(maxY, p.y());
    }

    qint64 minX = static_cast<qint64>(m_points.first().x());
    qint64 maxX = static_cast<qint64>(m_points.last().x());
    if (maxX <= minX)
        maxX = minX + 5000;
    m_axisX->setRange(QDateTime::fromMSecsSinceEpoch(minX), QDateTime::fromMSecsSinceEpoch(maxX));

    double low, high;
    if (qAbs(maxY - minY) < 1e-9) {
        const double pad = qMax(1.0, qAbs(maxY) * 0.1);
        low = minY - pad;
        high = maxY + pad;
    } else {
        const double pad = (maxY - minY) * 0.15;
        low = minY - pad;
        high = maxY + pad;
    }
    if (minY >= 0.0 && low < 0.0)
        low = 0.0;
    m_axisY->setRange(low, high);
}