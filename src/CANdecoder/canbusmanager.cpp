
#include "canbusmanager.h"

#include <QCanBus>
#include <QCanBusDevice>
#include <QCanBusDeviceInfo>
#include <QDebug>

// ============================
// CONSTRUCTOR
// ============================

CanBusManager::CanBusManager(QObject *parent)
    : QObject(parent)
{
}

// ============================
// DESTRUCTOR
// ============================

CanBusManager::~CanBusManager()
{
    disconnectFromInterface();
}

// ============================
// AVAILABLE INTERFACES
// ============================

QStringList CanBusManager::availableInterfaces(
    QString *errorMessage) const
{
    QString error;

    QCanBus *bus = QCanBus::instance();

    if (!bus->plugins().contains(QStringLiteral("socketcan")))
    {
        error = QStringLiteral(
            "Qt SocketCAN plugin is not available.");

        if (errorMessage)
            *errorMessage = error;

        return {};
    }

    const QList<QCanBusDeviceInfo> devices =
        bus->availableDevices(
            QStringLiteral("socketcan"), &error);

    QStringList interfaces;

    for (const QCanBusDeviceInfo &device : devices)
    {
        interfaces.append(device.name());
    }

    if (errorMessage)
        *errorMessage = error;

    return interfaces;
}

// ============================
// CONNECT TO CAN INTERFACE
// ============================

bool CanBusManager::connectToInterface(
    const QString &interfaceName,
    QString *errorMessage)
{
    if (interfaceName.trimmed().isEmpty())
    {
        if (errorMessage)
            *errorMessage = "CAN interface name is empty.";

        return false;
    }

    if (m_device)
        disconnectFromInterface();

    QString error;

    QCanBus *bus = QCanBus::instance();

    if (!bus->plugins().contains(QStringLiteral("socketcan")))
    {
        error = QStringLiteral(
            "SocketCAN plugin is not installed or available.");

        if (errorMessage)
            *errorMessage = error;

        emit errorOccurred(error);

        return false;
    }

    QCanBusDevice *device = bus->createDevice(
        QStringLiteral("socketcan"),
        interfaceName.trimmed(),
        &error);

    if (!device)
    {
        if (errorMessage)
            *errorMessage = error;

        emit errorOccurred(error);

        return false;
    }

    m_device = device;
    m_interfaceName = interfaceName.trimmed();

    // Receive incoming CAN frames
    connect(
        m_device,
        &QCanBusDevice::framesReceived,
        this,
        &CanBusManager::processReceivedFrames
        );

    // Monitor connection state
    connect(
        m_device,
        &QCanBusDevice::stateChanged,
        this,
        [this, device](QCanBusDevice::CanBusDeviceState state)
        {
            if (m_device != device)
                return;

            if (state == QCanBusDevice::ConnectedState)
            {
                emit connectionStateChanged(
                    true,
                    QStringLiteral("Connected to %1")
                        .arg(m_interfaceName));
            }
            else if (state == QCanBusDevice::UnconnectedState)
            {
                emit connectionStateChanged(
                    false,
                    QStringLiteral("Disconnected"));
            }
        }
        );

    // Handle communication errors
    connect(
        m_device,
        &QCanBusDevice::errorOccurred,
        this,
        [this, device](QCanBusDevice::CanBusError error)
        {
            Q_UNUSED(error);

            if (m_device == device)
                emit errorOccurred(device->errorString());
        }
        );

    // Start capture timer
    m_captureClock.start();

    // Open CAN connection
    if (!m_device->connectDevice())
    {
        error = m_device->errorString();

        if (errorMessage)
            *errorMessage = error;

        emit errorOccurred(error);

        QCanBusDevice *failedDevice = m_device;

        m_device = nullptr;
        m_interfaceName.clear();

        failedDevice->deleteLater();

        return false;
    }

    return true;
}

// ============================
// DISCONNECT
// ============================

void CanBusManager::disconnectFromInterface()
{
    if (!m_device)
        return;

    QCanBusDevice *device = m_device;

    m_device = nullptr;
    m_interfaceName.clear();

    device->disconnectDevice();

    device->deleteLater();

    emit connectionStateChanged(
        false,
        QStringLiteral("Disconnected"));
}

// ============================
// CONNECTION STATUS
// ============================

bool CanBusManager::isConnected() const
{
    return m_device &&
           m_device->state() == QCanBusDevice::ConnectedState;
}

QString CanBusManager::interfaceName() const
{
    return m_interfaceName;
}

// ============================
// RECEIVE CAN FRAMES
// ============================

void CanBusManager::processReceivedFrames()
{
    if (!m_device)
        return;

    while (m_device && m_device->framesAvailable())
    {
        const QCanBusFrame frame = m_device->readFrame();

        const double timestamp =
            m_captureClock.nsecsElapsed() / 1000000000.0;

        emit frameReceived(frame, timestamp);
    }
}
