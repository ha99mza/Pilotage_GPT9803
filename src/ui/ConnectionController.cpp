#include "ui/ConnectionController.h"

#include "device/TesterLink.h"
#include "serial/PortCatalog.h"
#include "settings/AppSettings.h"
#include "test/TestController.h"

namespace gpt {

ConnectionController::ConnectionController(TesterLink *link, AppSettings *settings, TestController *test,
                                           QObject *parent)
    : QObject(parent), m_link(link), m_settings(settings), m_test(test)
{
    connect(m_link, &TesterLink::stateChanged, this, &ConnectionController::linkChanged);
    connect(m_link, &TesterLink::identityChanged, this, &ConnectionController::linkChanged);
    connect(m_link, &TesterLink::stateChanged, this, &ConnectionController::lockChanged);
    connect(m_test, &TestController::phaseChanged, this, &ConnectionController::lockChanged);
    connect(m_settings, &AppSettings::profilesChanged, this, &ConnectionController::profileChanged);
    connect(m_link, &TesterLink::identifyFinished, this, [this](bool ok, const QString &msg) {
        setMessage(ok ? tr("Connexion OK : %1").arg(msg) : msg);
    });
}

QString ConnectionController::activeMode() const { return codeOf(m_settings->activeMode()); }
QString ConnectionController::activePort() const { return m_settings->activeProfile().portName; }
int ConnectionController::activeBaud() const { return lineSettingsFor(m_settings->activeProfile()).baudRate; }
int ConnectionController::usbBaudRate() const { return kUsbBaudRate; }

QVariantList ConnectionController::rs232BaudRates() const
{
    QVariantList out;
    for (qint32 b : gpt::rs232BaudRates()) out << b;
    return out;
}

bool ConnectionController::identified() const { return m_link->isIdentified(); }
bool ConnectionController::linkLost() const { return m_link->isLost(); }
bool ConnectionController::busy() const
{
    return m_link->state() == TesterLink::State::Opening || m_link->state() == TesterLink::State::Identifying;
}
QString ConnectionController::model() const { return m_link->identity().model; }
QString ConnectionController::serial() const { return m_link->identity().serial; }
QString ConnectionController::firmware() const { return m_link->identity().firmware; }
QString ConnectionController::statusText() const { return m_link->stateText(); }
QString ConnectionController::errorText() const { return m_link->lastError(); }

QString ConnectionController::lockReason() const
{
    if (m_test->testerStateUnknown()) return tr("État du testeur inconnu : changement de profil bloqué.");
    if (m_test->isActive()) return tr("Essai en cours : changement de profil bloqué.");
    return QString();
}

void ConnectionController::setMessage(const QString &m)
{
    m_message = m;
    emit messageChanged();
}

bool ConnectionController::checkUnlocked()
{
    const QString why = lockReason();
    if (why.isEmpty()) return true;
    setMessage(why);
    return false;
}

QVariantMap ConnectionController::storedProfile(const QString &mode) const
{
    const SerialProfile p = m_settings->profile(connectionModeFromString(mode));
    return {{QStringLiteral("mode"), codeOf(p.mode)},
            {QStringLiteral("port"), p.portName},
            {QStringLiteral("baud"), lineSettingsFor(p).baudRate}};
}

void ConnectionController::refreshPorts()
{
    m_ports.clear();
    for (const PortEntry &e : PortCatalog::scan()) {
        m_ports << QVariantMap{{QStringLiteral("path"), e.path},
                               {QStringLiteral("device"), e.device},
                               {QStringLiteral("description"), e.description},
                               {QStringLiteral("stable"), e.stable},
                               {QStringLiteral("usb"), e.usb}};
    }
    emit portsChanged();
}

bool ConnectionController::testConnection(const QString &mode, const QString &port, int baud)
{
    if (!checkUnlocked()) return false;
    SerialProfile p;
    p.mode = connectionModeFromString(mode);
    p.portName = port.trimmed();
    p.baudRate = p.mode == ConnectionMode::Usb ? kUsbBaudRate : baud;
    if (p.mode == ConnectionMode::Rs232 && !gpt::rs232BaudRates().contains(p.baudRate)) {
        setMessage(tr("Débit RS-232 non pris en charge."));
        return false;
    }
    setMessage(tr("Test en cours : envoi de *IDN? sur %1…").arg(p.portName));
    m_link->connectProfile(p);
    return true;
}

bool ConnectionController::applyProfile(const QString &mode, const QString &port, int baud)
{
    if (!checkUnlocked()) return false;
    SerialProfile p;
    p.mode = connectionModeFromString(mode);
    p.portName = port.trimmed();
    p.baudRate = p.mode == ConnectionMode::Usb ? kUsbBaudRate : baud;
    if (p.portName.isEmpty()) {
        setMessage(tr("Choisir ou saisir un port."));
        return false;
    }
    if (p.mode == ConnectionMode::Rs232 && !gpt::rs232BaudRates().contains(p.baudRate)) {
        setMessage(tr("Débit RS-232 non pris en charge."));
        return false;
    }
    m_settings->saveProfile(p);
    m_settings->setActiveMode(p.mode);
    setMessage(tr("Profil %1 enregistré. Vérification de l'identité…").arg(codeOf(p.mode)));
    // Fermeture de l'ancien port, ouverture du nouveau, *IDN?.
    m_link->connectProfile(p);
    return true;
}

void ConnectionController::restore()
{
    refreshPorts();
    m_link->connectProfile(m_settings->activeProfile());
}

}  // namespace gpt
