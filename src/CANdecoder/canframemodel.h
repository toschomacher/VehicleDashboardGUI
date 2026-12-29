#ifndef CANFRAMEMODEL_H
#define CANFRAMEMODEL_H

#include <QAbstractTableModel>
#include <QByteArray>
#include <QVector>

// Data structure representing one CAN frame
struct CanFrameData
{
    quint64 number = 0;
    double timestampSeconds = 0.0;

    quint32 canId = 0;
    int dlc = 0;

    QByteArray payload;

    bool extended = false;
    bool remote = false;
    bool error = false;
};

// Table model for displaying received CAN frames
class CanFrameModel : public QAbstractTableModel
{
    Q_OBJECT

public:

    enum class FrameFormatFilter
    {
        Both,
        Standard,
        Extended
    };

    enum Column
    {
        NumberColumn,
        TimestampColumn,
        CanIdColumn,
        FrameTypeColumn,
        DlcColumn,
        DataHexColumn,
        AsciiColumn,
        ColumnCount
    };

    explicit CanFrameModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;

    int columnCount(const QModelIndex &parent = QModelIndex()) const override;

    QVariant data(const QModelIndex &index,
                  int role = Qt::DisplayRole) const override;

    QVariant headerData(int section,
                        Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;

    void appendFrame(const CanFrameData &frame);

    bool getVisibleFrame(int visibleRow, CanFrameData &frame) const;

    void setCanIdFilter(
        bool enabled,
        quint32 canId,
        quint32 mask,
        FrameFormatFilter frameFormat);

    void clear();

private:

    bool matchesFilter(const CanFrameData &frame) const;

    QVector<CanFrameData> m_frames;

    // Row indexes into m_frames that are currently visible in the table.
    QVector<int> m_visibleRows;

    bool m_filterEnabled = false;
    quint32 m_filterCanId = 0;
    quint32 m_filterMask = 0x7FF;
    FrameFormatFilter m_frameFormatFilter = FrameFormatFilter::Both;

    quint64 m_nextFrameNumber = 1;

    int m_maximumRows = 10000;
};

#endif // CANFRAMEMODEL_H