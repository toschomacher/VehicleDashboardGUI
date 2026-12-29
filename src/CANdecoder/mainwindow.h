
#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QSet>
#include <QHash>
#include <QVector>
#include "dbcparser.h"

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class CanFrameModel;
class CanBusManager;
class CanIdStatisticsModel;
class QSortFilterProxyModel;
class QTimer;
class QCanBusFrame;
class QLabel;
class QTableWidget;

struct DecodedSignalRuntimeEntry
{
    quint32 canId = 0;
    bool extended = false;
    QString messageName;
    DbcSignal signal;
};

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:

    void refreshCanInterfaces();

    void toggleCanConnection();

    void applyCanFilter();

    void handleCanFrame(
        const QCanBusFrame &frame,
        double timestampSeconds);

    void updateStatistics();

    void handleCanError(const QString &message);

    void updateFrameInspector();
    void loadDbcFile();
    void populateDbcMessages();
    void showDbcSignals(int messageRow);
    void populateDecodedSignals();
    void decodeIncomingFrame(const QCanBusFrame &frame,
                             double timestampSeconds);

private:

    Ui::MainWindow *ui;

    CanFrameModel *m_canFrameModel;

    CanBusManager *m_canBusManager;

    CanIdStatisticsModel *m_canIdStatisticsModel;

    QSortFilterProxyModel *m_canIdStatisticsProxy;

    QTimer *m_statisticsTimer;

    // Selected CAN frame inspector widgets
    QLabel *m_inspectorFrameNumberValue = nullptr;
    QLabel *m_inspectorTimestampValue = nullptr;
    QLabel *m_inspectorCanIdValue = nullptr;
    QLabel *m_inspectorFormatValue = nullptr;
    QLabel *m_inspectorFrameTypeValue = nullptr;
    QLabel *m_inspectorDlcValue = nullptr;
    QLabel *m_inspectorPayloadHexValue = nullptr;
    QTableWidget *m_inspectorBytesTable = nullptr;

    DbcParser m_dbcParser;
    QLabel *m_dbcFileLabel = nullptr;
    QTableWidget *m_dbcMessagesTable = nullptr;
    QTableWidget *m_dbcSignalsTable = nullptr;

    QLabel *m_decodedSignalsStatusLabel = nullptr;
    QTableWidget *m_decodedSignalsTable = nullptr;
    QVector<DecodedSignalRuntimeEntry> m_decodedSignalEntries;
    QHash<quint64, QVector<int>> m_decodedSignalRowsByMessage;

    quint64 m_totalFrames = 0;

    quint64 m_framesSinceLastUpdate = 0;

    QSet<QString> m_uniqueCanIds;
};

#endif // MAINWINDOW_H
