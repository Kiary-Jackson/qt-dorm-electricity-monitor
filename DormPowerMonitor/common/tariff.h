#pragma once

#include <QString>

// 分时电价（峰 / 平 / 谷）配置：峰、谷各一段连续时段，其余小时按平段计费。
// 小时区间为左闭右开 [start, end)；start > end 表示跨零点（如 22 至 6 表示 22:00–次日 06:00），
// end 可取 24 表示到当日 24:00。
struct TariffConfig {
    int valleyStart = 0;
    int valleyEnd = 8;
    int peakStart = 10;
    int peakEnd = 22;
    double valleyPrice = 0.30; // 元/kWh
    double flatPrice = 0.60;
    double peakPrice = 1.05;

    static bool inRange(int hour, int start, int end)
    {
        if (start == end)
            return false;
        if (start < end)
            return hour >= start && hour < end;
        return hour >= start || hour < end; // 跨零点
    }

    bool isValleyHour(int hour) const { return inRange(hour, valleyStart, valleyEnd); }
    bool isPeakHour(int hour) const { return inRange(hour, peakStart, peakEnd); }

    // 返回 "谷" / "平" / "峰"
    QString periodOfHour(int hour) const
    {
        if (isValleyHour(hour))
            return QStringLiteral("谷");
        if (isPeakHour(hour))
            return QStringLiteral("峰");
        return QStringLiteral("平");
    }

    double priceOfHour(int hour) const
    {
        const QString p = periodOfHour(hour);
        if (p == QStringLiteral("谷"))
            return valleyPrice;
        if (p == QStringLiteral("峰"))
            return peakPrice;
        return flatPrice;
    }

    // 校验小时范围合法且峰、谷时段不重叠；不通过时返回 false 并写入 error。
    bool validate(QString *error = nullptr) const
    {
        auto fail = [error](const QString &msg) {
            if (error)
                *error = msg;
            return false;
        };
        if (valleyStart < 0 || valleyStart > 23 || peakStart < 0 || peakStart > 23 ||
            valleyEnd < 0 || valleyEnd > 24 || peakEnd < 0 || peakEnd > 24)
            return fail(QStringLiteral("时段小时必须在 0–24 之间。"));
        if (valleyStart == valleyEnd)
            return fail(QStringLiteral("谷时段开始与结束小时不能相同。"));
        if (peakStart == peakEnd)
            return fail(QStringLiteral("峰时段开始与结束小时不能相同。"));
        for (int h = 0; h < 24; ++h) {
            if (isValleyHour(h) && isPeakHour(h))
                return fail(QStringLiteral("峰时段与谷时段存在重叠（%1 时同时落在两段内），请调整。").arg(h));
        }
        if (valleyPrice < 0.0 || flatPrice < 0.0 || peakPrice < 0.0)
            return fail(QStringLiteral("电价不能为负数。"));
        return true;
    }
};