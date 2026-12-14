#pragma once

#include "serial/Transport.h"

#include <QPointer>

namespace gpt::sim {

class SimDevice;

// Transport en mémoire relié à un SimDevice : utilisé par les tests et par
// l'option --simulator de l'application (démonstration sans testeur).
class SimTransport : public Transport
{
    Q_OBJECT
public:
    SimTransport(SimDevice *device, const QString &name, QObject *parent = nullptr);
    ~SimTransport() override;

    bool open() override;
    void close() override;
    bool isOpen() const override { return m_open; }
    qint64 write(const QByteArray &data) override;
    void clearInput() override {}
    QString portName() const override { return m_name; }

    // Simule le retrait de l'adaptateur USB.
    void unplug();
    // Simule un port absent ou occupé à l'ouverture.
    void setOpenError(Error e, const QString &text)
    {
        m_openError = e;
        m_openErrorText = text;
    }
    QByteArray written() const { return m_written; }

private:
    QPointer<SimDevice> m_device;
    QString m_name;
    bool m_open = false;
    Error m_openError = Error::None;
    QString m_openErrorText;
    QByteArray m_written;
    QMetaObject::Connection m_conn;
};

}  // namespace gpt::sim
