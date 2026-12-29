#include "canidstatisticsmodel.h"

#include <QStringList>

// ============================
// CONSTRUCTOR
// ============================

CanIdStatisticsModel::CanIdStatisticsModel(QObject *parent)
    : QAbstractTableModel(parent)
{
    m_uptimeClock.start();
    m_rateClock.start();
}

// ============================
// ROW COUNT
// ============================

int CanIdStatisticsModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;

    return m_statistics.size();
}

// ============================
// COLUMN COUNT
// ============================

int CanIdStatisticsModel::columnCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;

    return ColumnCount;
}

// ============================
// DATA
// ============================

QVariant CanIdStatisticsModel::data(
    const QModelIndex &index,
    int role) const
{
    if (!index.isValid() ||
        index.row() < 0 ||
        index.row() >= m_statistics.size())
    {
        return {};
    }

    const CanIdStatistics &stat =
        m_statistics.at(index.row());

    const double averagePeriod =
        stat.frameCount > 1
            ? stat.totalPeriodMilliseconds /
                  static_cast<double>(stat.frameCount - 1)
            : -1.0;

    // Sort using underlying numeric values rather than formatted text.
    if (role == Qt::UserRole)
    {
        switch (index.column())
        {
        case CanIdColumn:
            return QVariant::fromValue(
                (static_cast<quint64>(stat.extended) << 32) |
                static_cast<quint64>(stat.canId));

        case FormatColumn:
            return stat.extended
                ? QStringLiteral("Extended")
                : QStringLiteral("Standard");

        case FrameCountColumn:
            return QVariant::fromValue(
                static_cast<qulonglong>(stat.frameCount));

        case FramesPerSecondColumn:
            return stat.framesPerSecond;

        case AveragePeriodColumn:
            return averagePeriod;

        case DlcColumn:
            return stat.lastDlc;

        case FirstSeenColumn:
            return stat.firstSeenSeconds;

        case LastSeenColumn:
            return stat.lastSeenSeconds;

        default:
            return {};
        }
    }

    if (role == Qt::TextAlignmentRole)
        return static_cast<int>(Qt::AlignCenter);

    if (role != Qt::DisplayRole)
        return {};

    switch (index.column())
    {
    case CanIdColumn:
    {
        const int width = stat.extended ? 8 : 3;

        const QString hexId =
            QString::number(stat.canId, 16)
                .rightJustified(width, QLatin1Char('0'))
                .toUpper();

        return QStringLiteral("0x") + hexId;
    }

    case FormatColumn:
        return stat.extended
            ? QStringLiteral("Extended")
            : QStringLiteral("Standard");

    case FrameCountColumn:
        return QString::number(stat.frameCount);

    case FramesPerSecondColumn:
        return QString::number(stat.framesPerSecond, 'f', 1);

    case AveragePeriodColumn:
        return averagePeriod < 0.0
            ? QStringLiteral("--")
            : QString::number(averagePeriod, 'f', 3);

    case DlcColumn:
        return stat.lastDlc;

    case FirstSeenColumn:
        return QString::number(stat.firstSeenSeconds, 'f', 3);

    case LastSeenColumn:
        return QString::number(stat.lastSeenSeconds, 'f', 3);

    default:
        return {};
    }
}

// ============================
// HEADER DATA
// ============================

QVariant CanIdStatisticsModel::headerData(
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
                "CAN ID",
                "Format",
                "Frame Count",
                "Frames/sec",
                "Avg Period (ms)",
                "Last DLC",
                "First Seen (s)",
                "Last Seen (s)"
            };

        if (section >= 0 && section < headers.size())
            return headers.at(section);
    }

    if (orientation == Qt::Vertical)
        return section + 1;

    return {};
}

// ============================
// IDENTIFIER KEY
// ============================

quint64 CanIdStatisticsModel::makeKey(
    quint32 canId,
    bool extended)
{
    return (static_cast<quint64>(extended) << 32) |
           static_cast<quint64>(canId);
}

// ============================
// RECORD RECEIVED FRAME
// ============================

void CanIdStatisticsModel::recordFrame(
    quint32 canId,
    bool extended,
    int dlc)
{
    const quint64 key = makeKey(canId, extended);
    const double nowSeconds =
        m_uptimeClock.nsecsElapsed() / 1000000000.0;

    const auto existing = m_rowByKey.constFind(key);

    if (existing == m_rowByKey.cend())
    {
        CanIdStatistics stat;

        stat.canId = canId;
        stat.extended = extended;
        stat.frameCount = 1;
        stat.framesSinceLastUpdate = 1;
        stat.firstSeenSeconds = nowSeconds;
        stat.lastSeenSeconds = nowSeconds;
        stat.lastDlc = dlc;

        const int newRow = m_statistics.size();

        beginInsertRows(QModelIndex(), newRow, newRow);

        m_statistics.append(stat);
        m_rowByKey.insert(key, newRow);

        endInsertRows();
        return;
    }

    const int row = existing.value();
    CanIdStatistics &stat = m_statistics[row];

    const double periodMilliseconds =
        (nowSeconds - stat.lastSeenSeconds) * 1000.0;

    stat.totalPeriodMilliseconds += periodMilliseconds;
    stat.lastSeenSeconds = nowSeconds;
    stat.lastDlc = dlc;
    ++stat.frameCount;
    ++stat.framesSinceLastUpdate;

    emit dataChanged(
        index(row, 0),
        index(row, ColumnCount - 1));
}

// ============================
// UPDATE PER-ID FRAME RATES
// ============================

void CanIdStatisticsModel::updateRates()
{
    if (m_statistics.isEmpty())
        return;

    double elapsedSeconds =
        m_rateClock.nsecsElapsed() / 1000000000.0;

    m_rateClock.restart();

    if (elapsedSeconds <= 0.0)
        elapsedSeconds = 1.0;

    for (CanIdStatistics &stat : m_statistics)
    {
        stat.framesPerSecond =
            static_cast<double>(stat.framesSinceLastUpdate) /
            elapsedSeconds;

        stat.framesSinceLastUpdate = 0;
    }

    emit dataChanged(
        index(0, 0),
        index(m_statistics.size() - 1, ColumnCount - 1));
}
