#pragma once

#include "core/Types.h"
#include "serial/Transport.h"

#include <QSerialPort>

namespace gpt {

struct SerialProfile {
    ConnectionMode mode = ConnectionMode::Usb;
    QString portName;   // /dev/ttyACM0, /dev/ttyUSB0, /dev/ttyS0 ou /dev/serial/by-id/...
    qint32 baudRate = 115200;

    bool operator==(const SerialProfile &o) const
    {
        return mode == o.mode && portName == o.portName && baudRate == o.baudRate;
    }
    bool operator!=(const SerialProfile &o) const { return !(*this == o); }
};

// Paramètres de ligne appliqués au port. Identiques pour les deux modes :
// 8 bits de données, sans parité, 1 bit d'arrêt, sans contrôle de flux.
struct LineSettings {
    qint32 baudRate;
    QSerialPort::DataBits dataBits = QSerialPort::Data8;
    QSerialPort::Parity parity = QSerialPort::NoParity;
    QSerialPort::StopBits stopBits = QSerialPort::OneStop;
    QSerialPort::FlowControl flow = QSerialPort::NoFlowControl;
};

constexpr qint32 kUsbBaudRate = 115200;
const QList<qint32> &rs232BaudRates();
LineSettings lineSettingsFor(const SerialProfile &p);

class SerialTransport : public Transport
{
    Q_OBJECT
public:
    explicit SerialTransport(const SerialProfile &profile, QObject *parent = nullptr);
    ~SerialTransport() override;

    bool open() override;
    void close() override;
    bool isOpen() const override;
    qint64 write(const QByteArray &data) override;
    void clearInput() override;
    QString portName() const override { return m_profile.portName; }

private:
    void onError(QSerialPort::SerialPortError e);
    void diagnoseOpenFailure(QSerialPort::SerialPortError e);

    SerialProfile m_profile;
    QSerialPort m_port;
};

}  // namespace gpt
