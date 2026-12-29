#ifndef CANIDSTATISTICSMODEL_H
#define CANIDSTATISTICSMODEL_H

#include <QAbstractTableModel>
#include <QElapsedTimer>
#include <QHash>
#include <QVector>

// Statistics for one CAN identifier and frame format.
struct CanIdStatistics
{
    quint32 canId = 0;
    bool extended = false;

    quint64 frameCount = 0;
    quint64 framesSinceLastUpdate = 0;
    double framesPerSecond = 0.0;

    double firstSeenSeconds = 0.0;
    double lastSeenSeconds = 0.0;
    double totalPeriodMilliseconds = 0.0;

    int lastDlc = 0;
};

// Table model displaying per-ID CAN reception statistics.
class CanIdStatisticsModel : public QAbstractTableModel
{
    Q_OBJECT

public:

    enum Column
    {
        CanIdColumn,
        FormatColumn,
        FrameCountColumn,
        FramesPerSecondColumn,
        AveragePeriodColumn,
        DlcColumn,
        FirstSeenColumn,
        LastSeenColumn,
        ColumnCount
    };

    explicit CanIdStatisticsModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;

    int columnCount(const QModelIndex &parent = QModelIndex()) const override;

    QVariant data(const QModelIndex &index,
                  int role = Qt::DisplayRole) const override;

    QVariant headerData(int section,
                        Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;

    void recordFrame(quint32 canId, bool extended, int dlc);

    void updateRates();

private:

    static quint64 makeKey(quint32 canId, bool extended);

    QVector<CanIdStatistics> m_statistics;

    QHash<quint64, int> m_rowByKey;

    // Uptime is independent of CAN connection/reconnection.
    QElapsedTimer m_uptimeClock;

    // Used to calculate a true rate over the elapsed update interval.
    QElapsedTimer m_rateClock;
};

#endif // CANIDSTATISTICSMODEL_H
