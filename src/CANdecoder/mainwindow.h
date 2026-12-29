
#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QSet>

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

private:

    Ui::MainWindow *ui;

    CanFrameModel *m_canFrameModel;

    CanBusManager *m_canBusManager;

    CanIdStatisticsModel *m_canIdStatisticsModel;

    QSortFilterProxyModel *m_canIdStatisticsProxy;

    QTimer *m_statisticsTimer;

    quint64 m_totalFrames = 0;

    quint64 m_framesSinceLastUpdate = 0;

    QSet<QString> m_uniqueCanIds;
};

#endif // MAINWINDOW_H
