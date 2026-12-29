
#ifndef CANBUSMANAGER_H
#define CANBUSMANAGER_H

#include <QObject>
#include <QStringList>
#include <QElapsedTimer>
#include <QCanBusFrame>

class QCanBusDevice;

class CanBusManager : public QObject
{
    Q_OBJECT

public:
    explicit CanBusManager(QObject *parent = nullptr);
    ~CanBusManager();

    // Find available Linux SocketCAN interfaces
    QStringList availableInterfaces(
        QString *errorMessage = nullptr) const;

    // Connect to a SocketCAN interface
    bool connectToInterface(
        const QString &interfaceName,
        QString *errorMessage = nullptr);

    // Disconnect from CAN
    void disconnectFromInterface();

    // Connection status
    bool isConnected() const;

    QString interfaceName() const;

signals:

    // Emitted whenever a CAN frame is received
    void frameReceived(
        const QCanBusFrame &frame,
        double timestampSeconds);

    // Connection status changed
    void connectionStateChanged(
        bool connected,
        const QString &message);

    // CAN communication error
    void errorOccurred(const QString &message);

private slots:

    void processReceivedFrames();

private:

    QCanBusDevice *m_device = nullptr;

    QString m_interfaceName;

    QElapsedTimer m_captureClock;
};

#endif // CANBUSMANAGER_H
