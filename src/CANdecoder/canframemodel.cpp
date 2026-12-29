#include "CanFrameModel.h"

#include <QStringList>

// ============================
// CONSTRUCTOR
// ============================

CanFrameModel::CanFrameModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

// ============================
// ROW COUNT
// ============================

int CanFrameModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;

    return m_frames.size();
}

// ============================
// COLUMN COUNT
// ============================

int CanFrameModel::columnCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;

    return ColumnCount;
}

// ============================
// DATA
// ============================

QVariant CanFrameModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return {};

    if (index.row() >= m_frames.size())
        return {};

    const CanFrameData &frame = m_frames.at(index.row());

    // Column alignment
    if (role == Qt::TextAlignmentRole)
    {
        return static_cast<int>(Qt::AlignCenter);
    }

    if (role != Qt::DisplayRole)
        return {};

    switch (index.column())
    {
    case NumberColumn:
        return frame.number;

    case TimestampColumn:
        return QString::number(frame.timestampSeconds, 'f', 6);

    case CanIdColumn:
    {
        const int width = frame.extended ? 8 : 3;

        const QString hexId =
            QString::number(frame.canId, 16)
                .rightJustified(width, QLatin1Char('0'))
                .toUpper();

        return QStringLiteral("0x") + hexId;
    }

    case FrameTypeColumn:

        if (frame.error)
            return QStringLiteral("Error");

        if (frame.remote)
            return QStringLiteral("RTR");

        return frame.extended
                   ? QStringLiteral("Extended")
                   : QStringLiteral("Standard");

    case DlcColumn:
        return frame.dlc;

    case DataHexColumn:
    {
        QStringList bytes;

        for (char byte : frame.payload)
        {
            const auto value =
                static_cast<unsigned char>(byte);

            bytes.append(
                QString::number(value, 16)
                    .rightJustified(2, QLatin1Char('0'))
                    .toUpper()
                );
        }

        return bytes.join(QLatin1Char(' '));
    }

    case AsciiColumn:
    {
        QString ascii;

        for (char byte : frame.payload)
        {
            const auto value =
                static_cast<unsigned char>(byte);

            if (value >= 32 && value <= 126)
            {
                ascii.append(QChar::fromLatin1(
                    static_cast<char>(value)));
            }
            else
            {
                ascii.append(QLatin1Char('.'));
            }
        }

        return ascii;
    }

    default:
        return {};
    }
}

// ============================
// HEADER DATA
// ============================

QVariant CanFrameModel::headerData(
    int section,
    Qt::Orientation orientation,
    int role) const
{
    if (role != Qt::DisplayRole)
        return {};

    if (orientation == Qt::Horizontal)
    {
        static const QStringList headers =
            {
                "#",
                "Timestamp (s)",
                "CAN ID",
                "Type",
                "DLC",
                "Data (Hex)",
                "ASCII"
            };

        if (section >= 0 && section < headers.size())
            return headers.at(section);
    }

    if (orientation == Qt::Vertical)
        return section + 1;

    return {};
}

// ============================
// APPEND CAN FRAME
// ============================

void CanFrameModel::appendFrame(const CanFrameData &frame)
{
    CanFrameData newFrame = frame;

    newFrame.number = m_nextFrameNumber++;

    // Limit stored rows to prevent unlimited memory growth
    if (m_frames.size() >= m_maximumRows)
    {
        beginRemoveRows(QModelIndex(), 0, 0);

        m_frames.removeAt(0);

        endRemoveRows();
    }

    const int newRow = m_frames.size();

    beginInsertRows(QModelIndex(), newRow, newRow);

    m_frames.append(newFrame);

    endInsertRows();
}

// ============================
// CLEAR TABLE
// ============================

void CanFrameModel::clear()
{
    beginResetModel();

    m_frames.clear();

    m_nextFrameNumber = 1;

    endResetModel();
}