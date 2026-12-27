#include "HardwareController.h"

#include <QDebug>
#include <QDateTime>

#ifdef VEHICLE_ENABLE_RPI_HARDWARE
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/i2c-dev.h>
#include <gpiod.h>
#endif

// I2C addresses
#ifdef VEHICLE_ENABLE_RPI_HARDWARE
#define ADS1115_ADDR 0x48
#define MCP4728_ADDR 0x60

static gpiod_chip *chip = nullptr;
static gpiod_line *line17 = nullptr;
static gpiod_line *line21 = nullptr;
#endif

HardwareController::HardwareController(QObject *parent)
    : QObject(parent)
{
}

HardwareController::~HardwareController()
{
    if (timer)
        timer->stop();

#ifdef VEHICLE_ENABLE_RPI_HARDWARE
    if (i2c_fd >= 0)
        close(i2c_fd);

    if (line17)
        gpiod_line_release(line17);
    if (line21)
        gpiod_line_release(line21);
    if (chip)
        gpiod_chip_close(chip);
#endif
}

// ==========================
// START
// ==========================
void HardwareController::start()
{
#ifdef VEHICLE_ENABLE_RPI_HARDWARE
    i2c_fd = open("/dev/i2c-1", O_RDWR);
    if (i2c_fd < 0) {
        qDebug() << "Failed to open I2C bus";
        return;
    }

    setupGPIO();

    // Start periodic loop
    timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &HardwareController::loop);
    timer->start(50); // 20 Hz
#else
    qInfo() << "HardwareController: GPIO and I2C are disabled; running desktop simulation.";
#endif
}

// ==========================
// MAIN LOOP
// ==========================
void HardwareController::loop()
{
#ifdef VEHICLE_ENABLE_RPI_HARDWARE
    // ---- ADC monitoring (slow print) ----
    static qint64 lastPrint = 0;

    const float ch0 = readADC(0);
    const float ch1 = readADC(1);

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - lastPrint > 3000) {
        qDebug() << "ADC CH0:" << ch0 << "V | CH1:" << ch1 << "V";
        lastPrint = now;
    }
#endif
}

// ==========================
// EXTERNAL UPDATE (FROM CC)
// ==========================
void HardwareController::update(bool ccActive, float throttle)
{
#ifdef VEHICLE_ENABLE_RPI_HARDWARE
    // Clamp throttle
    if (throttle < 0)
        throttle = 0;
    if (throttle > 100)
        throttle = 100;

    // ---- SWITCH CONTROL ----
    setSwitches(ccActive);

    // ---- DAC CONTROL ----
    if (ccActive) {
        const float v1 = getVPA(throttle);
        const float v2 = getVPA2(throttle);

        setDACVoltage(0, v1);
        setDACVoltage(1, v2);
    }
#else
    // Deliberately do not access GPIO, I2C, ADC or DAC on desktop platforms.
    Q_UNUSED(ccActive);
    Q_UNUSED(throttle);
#endif
}

// ==========================
// ADC READ
// ==========================
float HardwareController::readADC(int channel)
{
#ifdef VEHICLE_ENABLE_RPI_HARDWARE
    if (ioctl(i2c_fd, I2C_SLAVE, ADS1115_ADDR) < 0) {
        qDebug() << "Failed to select ADS1115";
        return 0;
    }

    uint16_t config = 0x8000; // start conversion

    switch (channel) {
    case 0: config |= 0x4000; break;
    case 1: config |= 0x5000; break;
    default: return 0;
    }

    config |= 0x0083; // 128 SPS

    uint8_t buffer[3];
    buffer[0] = 0x01;
    buffer[1] = (config >> 8) & 0xFF;
    buffer[2] = config & 0xFF;

    write(i2c_fd, buffer, 3);
    usleep(10000);

    buffer[0] = 0x00;
    write(i2c_fd, buffer, 1);
    read(i2c_fd, buffer, 2);

    const int16_t raw = (buffer[0] << 8) | buffer[1];
    return raw * 4.096 / 32768.0;
#else
    Q_UNUSED(channel);
    return 0.0f;
#endif
}

// ==========================
// DAC WRITE
// ==========================
void HardwareController::setDACVoltage(int channel, float voltage)
{
#ifdef VEHICLE_ENABLE_RPI_HARDWARE
    if (ioctl(i2c_fd, I2C_SLAVE, MCP4728_ADDR) < 0) {
        qDebug() << "Failed to select MCP4728";
        return;
    }

    if (voltage < 0)
        voltage = 0;
    if (voltage > 5.0f)
        voltage = 5.0f;

    const uint16_t code = static_cast<uint16_t>((voltage / 5.0f) * 4095.0f);

    uint8_t buf[3];

    // Command: write to channel
    buf[0] = 0x40 | (channel << 1);

    // MCP4728 data format
    buf[1] = (code >> 8) & 0x0F;
    buf[2] = code & 0xFF;

    if (write(i2c_fd, buf, 3) != 3)
        qDebug() << "DAC write failed";
#else
    Q_UNUSED(channel);
    Q_UNUSED(voltage);
#endif
}

// ==========================
// GPIO
// ==========================
void HardwareController::setupGPIO()
{
#ifdef VEHICLE_ENABLE_RPI_HARDWARE
    chip = gpiod_chip_open_by_name("gpiochip0");
    if (!chip) {
        qWarning() << "Failed to open gpiochip0";
        return;
    }

    line17 = gpiod_chip_get_line(chip, 17);
    line21 = gpiod_chip_get_line(chip, 21);

    if (!line17 || !line21) {
        qWarning() << "Failed to acquire GPIO lines 17 and/or 21";
        return;
    }

    if (gpiod_line_request_output(line17, "cc", 0) < 0)
        qWarning() << "Failed to request GPIO17 as output";
    if (gpiod_line_request_output(line21, "cc", 0) < 0)
        qWarning() << "Failed to request GPIO21 as output";
#endif
}

void HardwareController::setSwitches(bool enabled)
{
#ifdef VEHICLE_ENABLE_RPI_HARDWARE
    if (line17)
        gpiod_line_set_value(line17, enabled ? 1 : 0);
    if (line21)
        gpiod_line_set_value(line21, enabled ? 1 : 0);
#else
    Q_UNUSED(enabled);
#endif
}

// ==========================
// THROTTLE MAPS
// ==========================
float HardwareController::getVPA(float throttle)
{
    return 0.8f + (throttle * (3.6f - 0.8f) / 100.0f);
}

float HardwareController::getVPA2(float throttle)
{
    return 1.6f + (throttle * (4.6f - 1.6f) / 100.0f);
}
