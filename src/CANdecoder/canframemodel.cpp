#include "canframemodel.h"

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

    return m_visibleRows.size();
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

    if (index.row() < 0 || index.row() >= m_visibleRows.size())
        return {};

    const CanFrameData &frame =
        m_frames.at(m_visibleRows.at(index.row()));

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
// GET VISIBLE FRAME
// ============================

bool CanFrameModel::getVisibleFrame(
    int visibleRow,
    CanFrameData &frame) const
{
    if (visibleRow < 0 || visibleRow >= m_visibleRows.size())
        return false;

    const int storedRow = m_visibleRows.at(visibleRow);

    if (storedRow < 0 || storedRow >= m_frames.size())
        return false;

    frame = m_frames.at(storedRow);
    return true;
}

// ============================
// CAN ID FILTER MATCHING
// ============================

bool CanFrameModel::matchesFilter(const CanFrameData &frame) const
{
    if (!m_filterEnabled)
        return true;

    // Frame format is checked separately from the numerical CAN ID.
    if (m_frameFormatFilter == FrameFormatFilter::Standard &&
        frame.extended)
    {
        return false;
    }

    if (m_frameFormatFilter == FrameFormatFilter::Extended &&
        !frame.extended)
    {
        return false;
    }

    return (frame.canId & m_filterMask) ==
           (m_filterCanId & m_filterMask);
}

// ============================
// SET CAN ID FILTER
// ============================

void CanFrameModel::setCanIdFilter(
    bool enabled,
    quint32 canId,
    quint32 mask,
    FrameFormatFilter frameFormat)
{
    beginResetModel();

    m_filterEnabled = enabled;
    m_filterCanId = canId;
    m_filterMask = mask;
    m_frameFormatFilter = frameFormat;

    m_visibleRows.clear();

    for (int i = 0; i < m_frames.size(); ++i)
    {
        if (matchesFilter(m_frames.at(i)))
            m_visibleRows.append(i);
    }

    endResetModel();
}

// ============================
// APPEND CAN FRAME
// ============================

void CanFrameModel::appendFrame(const CanFrameData &frame)
{
    CanFrameData newFrame = frame;

    newFrame.number = m_nextFrameNumber++;

    // Keep the capture buffer bounded.
    if (m_frames.size() >= m_maximumRows)
    {
        // Remove a visible table row only when the oldest captured
        // frame is currently part of the filtered view.
        const bool oldestFrameVisible =
            !m_visibleRows.isEmpty() && m_visibleRows.first() == 0;

        if (oldestFrameVisible)
        {
            beginRemoveRows(QModelIndex(), 0, 0);

            m_frames.removeAt(0);
            m_visibleRows.removeFirst();

            for (int &row : m_visibleRows)
                --row;

            endRemoveRows();
        }
        else
        {
            // The oldest captured frame is filtered out, so the
            // table row count does not change.
            m_frames.removeAt(0);

            for (int &row : m_visibleRows)
                --row;
        }
    }

    const bool visible = matchesFilter(newFrame);

    if (visible)
    {
        const int newVisibleRow = m_visibleRows.size();

        beginInsertRows(
            QModelIndex(),
            newVisibleRow,
            newVisibleRow);
    }

    m_frames.append(newFrame);

    if (visible)
    {
        m_visibleRows.append(m_frames.size() - 1);
        endInsertRows();
    }
}

// ============================
// CLEAR TABLE
// ============================

void CanFrameModel::clear()
{
    beginResetModel();

    m_frames.clear();
    m_visibleRows.clear();

    m_nextFrameNumber = 1;

    endResetModel();
}