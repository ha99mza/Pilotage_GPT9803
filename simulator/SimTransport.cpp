#include "SimTransport.h"

#include "SimDevice.h"

namespace gpt::sim {

SimTransport::SimTransport(SimDevice *device, const QString &name, QObject *parent)
    : Transport(parent), m_device(device), m_name(name)
{
}

SimTransport::~SimTransport() { close(); }

bool SimTransport::open()
{
    if (m_openError != Error::None) {
        setError(m_openError, m_openErrorText);
        return false;
    }
    if (!m_device) {
        setError(Error::NotFound, QStringLiteral("Simulateur absent"));
        return false;
    }
    m_open = true;
    m_conn = connect(m_device, &SimDevice::output, this, [this](const QByteArray &b) {
        if (m_open) emit dataReceived(b);
    });
    return true;
}

void SimTransport::close()
{
    m_open = false;
    disconnect(m_conn);
}

qint64 SimTransport::write(const QByteArray &data)
{
    if (!m_open || !m_device) return -1;
    m_written += data;
    // Remise asynchrone, comme un vrai port.
    QMetaObject::invokeMethod(m_device, [dev = m_device, data] {
        if (dev) dev->feed(data);
    }, Qt::QueuedConnection);
    return data.size();
}

void SimTransport::unplug()
{
    if (!m_open) return;
    close();
    setError(Error::Removed, QStringLiteral("Le périphérique %1 a été déconnecté.").arg(m_name));
    emit fatalError(Error::Removed, lastErrorText());
}

}  // namespace gpt::sim
