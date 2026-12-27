#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QCoreApplication>
#include <QTimer>
#include <QDebug>

#include "CanBusManager.h"
#include "CruiseController.h"

#include "HardwareController.h"

#ifdef VEHICLE_ENABLE_RPI_HARDWARE
#include "SwitchHandler.h"
#include <QProcess>
#endif

#include <QUrl>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    QQmlApplicationEngine engine;

    CanBusManager canManager;
    CruiseController cc;

#ifdef VEHICLE_ENABLE_RPI_HARDWARE
    SwitchHandler swHandler;
    HardwareController hw;

    // GPIO shutdown switch is only available on the Raspberry Pi hardware build.
    QObject::connect(&swHandler, &SwitchHandler::shutdownRequested,
                     &app, []() {
                         qDebug() << "Executing system shutdown...";
                         std::system("sudo shutdown -h now");
                         QCoreApplication::quit();
                     });
#endif

    // Start the real CAN interface on Raspberry Pi, or initialise example
    // telemetry when running a desktop build.
    canManager.start();

    // -------------------------------
    // Expose backend to QML
    // -------------------------------
    engine.rootContext()->setContextProperty("CAN", &canManager);
    engine.rootContext()->setContextProperty("CC", &cc);

    // -------------------------------
    // Cruise Control Input Sync
    // -------------------------------
    const auto updateCC = [&cc, &canManager]() {
        cc.updateInputs(
            canManager.speed(),
            canManager.rpm(),
            canManager.throttle(),
            canManager.brake(),
            canManager.clutch()
        );
    };

    QObject::connect(&canManager, &CanBusManager::speedChanged, updateCC);
    QObject::connect(&canManager, &CanBusManager::rpmChanged, updateCC);
    QObject::connect(&canManager, &CanBusManager::throttleChanged, updateCC);
    QObject::connect(&canManager, &CanBusManager::brakeChanged, updateCC);
    QObject::connect(&canManager, &CanBusManager::clutchChanged, updateCC);

#ifdef VEHICLE_ENABLE_RPI_HARDWARE
    // The ready sound uses aplay, which is specific to the Raspberry Pi/Linux
    // deployment in this application. Desktop builds remain silent.
    const QString soundPath =
        QCoreApplication::applicationDirPath() + "/../sounds/ready.wav";

    QObject::connect(&cc, &CruiseController::readyTriggered, [&soundPath]() {
        QTimer::singleShot(1300, [&soundPath]() {
            QProcess::startDetached("aplay", {soundPath});
        });
    });

    // -------------------------------
    // Hardware integration
    // -------------------------------
    QObject::connect(&cc, &CruiseController::outputThrottleChanged, [&]() {
        hw.update(cc.isActive(), cc.outputThrottle());
    });

    QObject::connect(&cc, &CruiseController::activeChanged, [&]() {
        hw.update(cc.isActive(), cc.outputThrottle());
    });
#endif

    // Initial synchronisation after the backend objects are connected.
    updateCC();

    // -------------------------------
    // Load QML
    // -------------------------------
    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection);

#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    engine.loadFromModule("VehicleDashboardGUI", "Main");
#else
    engine.load(QUrl(QStringLiteral("qrc:/VehicleDashboardGUI/Main.qml")));
#endif

    if (engine.rootObjects().isEmpty())
        return -1;

#ifdef VEHICLE_ENABLE_RPI_HARDWARE
    hw.start();
    hw.update(false, 0);
#endif

    return app.exec();
}
