#pragma once

#include <QAbstractTableModel>
#include <QList>
#include <QString>

struct CommLogRow {
    QString time;
    QString direction; // RX / TX
    QString deviceId;
    QString msgType;
    qint64 seq = -1;
    bool ok = true;
    QString result;    // 如 已接收 / 解析失败:invalid_json
    QString text;      // 原始报文
};

// 通信日志模型：内存环形缓冲，最多保留 kMaxRows 条，供通信日志页面展示。
class CommLogModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Column {
        ColTime = 0,
        ColDirection,
        ColDevice,
        ColType,
        ColSeq,
        ColResult,
        ColCount
    };
    static constexpr int kMaxRows = 1000;

    explicit CommLogModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

    void append(const QString &direction, const QString &deviceId, const QString &msgType,
                qint64 seq, bool ok, const QString &result, const QString &text);
    void clear();

    const CommLogRow &rowAt(int row) const { return m_rows.at(row); }

private:
    QList<CommLogRow> m_rows;
};