#include "serial/SerialTransport.h"

#include <QFileInfo>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcSerial, "gpt.serial")

namespace gpt {

const QList<qint32> &rs232BaudRates()
{
    static const QList<qint32> rates{9600, 19200, 38400, 57600, 115200};
    return rates;
}

LineSettings lineSettingsFor(const SerialProfile &p)
{
    LineSettings s;
    // En USB direct (port arrière, classe CDC), le débit est fixe.
    s.baudRate = p.mode == ConnectionMode::Usb ? kUsbBaudRate : p.baudRate;
    return s;
}

SerialTransport::SerialTransport(const SerialProfile &profile, QObject *parent)
    : Transport(parent), m_profile(profile)
{
    connect(&m_port, &QSerialPort::readyRead, this, [this] {
        const QByteArray data = m_port.readAll();
        if (!data.isEmpty()) emit dataReceived(data);
    });
    connect(&m_port, &QSerialPort::errorOccurred, this, &SerialTransport::onError);
}

SerialTransport::~SerialTransport() { close(); }

bool SerialTransport::open()
{
    if (m_port.isOpen()) return true;
    setError(Error::None, QString());

    const QString path = m_profile.portName.trimmed();
    if (path.isEmpty()) {
        setError(Error::NotFound, tr("Aucun port série sélectionné."));
        return false;
    }
#ifdef Q_OS_UNIX
    if (path.startsWith(QLatin1Char('/')) && !QFileInfo::exists(path)) {
        setError(Error::NotFound, tr("Port %1 absent : vérifier le câble et l'adaptateur.").arg(path));
        return false;
    }
#endif
    m_port.setPortName(path);
    const LineSettings ls = lineSettingsFor(m_profile);
    m_port.setBaudRate(ls.baudRate);
    m_port.setDataBits(ls.dataBits);
    m_port.setParity(ls.parity);
    m_port.setStopBits(ls.stopBits);
    m_port.setFlowControl(ls.flow);

    if (!m_port.open(QIODevice::ReadWrite)) {
        diagnoseOpenFailure(m_port.error());
        qCWarning(lcSerial) << "ouverture impossible" << path << m_port.errorString();
        return false;
    }
    // Sans contrôle de flux, DTR/RTS restent à un niveau stable.
    m_port.setDataTerminalReady(true);
    m_port.setRequestToSend(false);
    m_port.clear(QSerialPort::AllDirections);
    qCInfo(lcSerial) << "port ouvert" << path << ls.baudRate << "bauds 8N1";
    return true;
}

void SerialTransport::diagnoseOpenFailure(QSerialPort::SerialPortError e)
{
    const QString path = m_profile.portName;
    switch (e) {
    case QSerialPort::DeviceNotFoundError:
        setError(Error::NotFound, tr("Port %1 absent : vérifier le câble et l'adaptateur.").arg(path));
        return;
    case QSerialPort::PermissionError: {
        // Qt signale par PermissionError à la fois un verrou détenu par un autre
        // programme et un refus d'accès. On distingue les deux cas.
        const QFileInfo fi(path);
        if (fi.exists() && (!fi.isReadable() || !fi.isWritable())) {
            setError(Error::PermissionDenied,
                     tr("Accès refusé à %1 : ajouter l'utilisateur au groupe « dialout » puis se reconnecter.").arg(path));
        } else {
            setError(Error::Busy, tr("Port %1 occupé par un autre programme (minicom, ModemManager...).").arg(path));
        }
        return;
    }
    case QSerialPort::OpenError:
        setError(Error::Busy, tr("Port %1 déjà ouvert.").arg(path));
        return;
    default:
        setError(Error::OpenFailed, tr("Ouverture de %1 impossible : %2").arg(path, m_port.errorString()));
        return;
    }
}

void SerialTransport::close()
{
    if (m_port.isOpen()) {
        m_port.close();
        qCInfo(lcSerial) << "port fermé" << m_profile.portName;
    }
}

bool SerialTransport::isOpen() const { return m_port.isOpen(); }

qint64 SerialTransport::write(const QByteArray &data)
{
    if (!m_port.isOpen()) return -1;
    return m_port.write(data);
}

void SerialTransport::clearInput()
{
    if (m_port.isOpen()) {
        m_port.readAll();
        m_port.clear(QSerialPort::Input);
    }
}

void SerialTransport::onError(QSerialPort::SerialPortError e)
{
    if (e == QSerialPort::NoError || !m_port.isOpen()) return;
    if (e == QSerialPort::ResourceError) {
        setError(Error::Removed, tr("Le périphérique %1 a été déconnecté.").arg(m_profile.portName));
        qCWarning(lcSerial) << "port perdu" << m_profile.portName;
        m_port.close();
        emit fatalError(Error::Removed, lastErrorText());
    } else if (e == QSerialPort::ReadError || e == QSerialPort::WriteError) {
        setError(Error::IoError, tr("Erreur d'entrée/sortie sur %1 : %2").arg(m_profile.portName, m_port.errorString()));
        qCWarning(lcSerial) << lastErrorText();
        m_port.clearError();
    }
}

}  // namespace gpt
