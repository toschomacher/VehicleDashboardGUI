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

    void clear();

private:

    QVector<CanFrameData> m_frames;

    quint64 m_nextFrameNumber = 1;

    int m_maximumRows = 10000;
};

#endif // CANFRAMEMODEL_H