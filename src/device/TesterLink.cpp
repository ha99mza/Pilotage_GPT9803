#include "device/TesterLink.h"

#include "protocol/GptProtocol.h"

#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcLink, "gpt.link")

namespace gpt {

TesterLink::TesterLink(QObject *parent) : QObject(parent)
{
    m_factory = [](const SerialProfile &p) { return std::make_unique<SerialTransport>(p); };
    connect(&m_channel, &ScpiChannel::requestTimedOut, this, &TesterLink::onTimeout);
    connect(&m_channel, &ScpiChannel::responseReceived, this, &TesterLink::onResponse);
    connect(&m_channel, &ScpiChannel::traffic, this, &TesterLink::traffic);
    m_reconnectTimer.setInterval(2000);
    connect(&m_reconnectTimer, &QTimer::timeout, this, &TesterLink::tryReconnect);
}

TesterLink::~TesterLink()
{
    m_channel.setTransport(nullptr);
}

void TesterLink::setTransportFactory(TransportFactory factory) { m_factory = std::move(factory); }

QString TesterLink::stateText() const
{
    switch (m_state) {
    case State::Closed: return tr("Port fermé");
    case State::Opening: return tr("Ouverture du port…");
    case State::Identifying: return tr("Identification…");
    case State::Ready: return tr("%1 connecté").arg(m_identity.model);
    case State::Error: return m_lastError;
    case State::Lost: return tr("Liaison perdue");
    }
    return QString();
}

void TesterLink::setState(State s, const QString &error)
{
    if (!error.isEmpty()) m_lastError = error;
    if (s == State::Ready) m_lastError.clear();
    if (m_state == s) {
        emit stateChanged();
        return;
    }
    const State old = m_state;
    m_state = s;
    qCInfo(lcLink) << "état" << old << "->" << s << m_lastError;
    emit stateChanged();
    if (s == State::Lost && old != State::Lost) emit linkLost();
}

void TesterLink::closePort()
{
    m_reconnectTimer.stop();
    m_channel.setTransport(nullptr);
    if (m_transport) m_transport->close();
    m_transport.reset();
    m_consecutiveTimeouts = 0;
    setState(State::Closed);
}

bool TesterLink::openTransport()
{
    if (m_transport && m_transport->isOpen()) return true;
    m_channel.setTransport(nullptr);
    m_transport = m_factory(m_profile);
    connect(m_transport.get(), &Transport::fatalError, this, &TesterLink::onTransportFatal);
    if (!m_transport->open()) {
        const QString err = m_transport->lastErrorText();
        m_transport.reset();
        setState(State::Error, err);
        emit identifyFinished(false, err);
        return false;
    }
    m_channel.setTransport(m_transport.get());
    return true;
}

void TesterLink::connectProfile(const SerialProfile &profile)
{
    // L'ancien port est fermé avant d'ouvrir le nouveau.
    closePort();
    m_profile = profile;
    m_identity = IdnInfo{};
    emit identityChanged();
    identify();
}

void TesterLink::identify()
{
    m_reconnectTimer.stop();
    m_wasReadyBeforeLoss = false;
    setState(State::Opening);
    if (!openTransport()) return;
    setState(State::Identifying);
    sendIdn(false);
}

void TesterLink::sendIdn(bool recovering)
{
    ScpiChannel::Options opt;
    opt.priority = ScpiChannel::Priority::High;
    opt.timeoutMs = m_identifyTimeoutMs;
    opt.tag = QStringLiteral("idn");
    opt.validator = [](const QByteArray &l) { return protocol::parseIdn(l).has_value(); };
    m_channel.send(protocol::kIdn, opt, this, [this, recovering](const ScpiChannel::Reply &r) {
        if (recovering) {
            const auto idn = r.ok ? protocol::parseIdn(r.data) : std::nullopt;
            if (idn && protocol::isExpectedModel(idn->model, m_expectedModel)
                && (m_identity.serial.isEmpty() || idn->serial == m_identity.serial)) {
                m_identity = *idn;
                m_consecutiveTimeouts = 0;
                m_wasReadyBeforeLoss = false;
                setState(State::Ready);
                emit linkRestored();
            } else if (m_state == State::Lost) {
                // Pas de réponse ou autre appareil : on reste « perdu » et on réessaie.
                m_reconnectTimer.start();
            }
            return;
        }
        if (!r.ok) {
            QString msg;
            if (r.failure == ScpiChannel::Failure::Timeout) {
                msg = tr("Le testeur ne répond pas sur %1. Vérifier le câble, le débit (%2 bauds) et le réglage "
                         "UTILITY → INTER sur le GPT-9803.")
                          .arg(m_profile.portName)
                          .arg(lineSettingsFor(m_profile).baudRate);
            } else {
                msg = tr("Port %1 indisponible.").arg(m_profile.portName);
            }
            setState(State::Error, msg);
            emit identifyFinished(false, msg);
            return;
        }
        const auto idn = protocol::parseIdn(r.data);
        if (!idn) {
            const QString msg = tr("Réponse *IDN? illisible : %1").arg(QString::fromLatin1(r.data));
            setState(State::Error, msg);
            emit identifyFinished(false, msg);
            return;
        }
        if (!protocol::isExpectedModel(idn->model, m_expectedModel)) {
            m_identity = *idn;
            emit identityChanged();
            const QString msg = tr("Modèle inattendu : %1 (attendu %2).").arg(idn->model, m_expectedModel);
            setState(State::Error, msg);
            emit identifyFinished(false, msg);
            return;
        }
        m_identity = *idn;
        emit identityChanged();
        m_consecutiveTimeouts = 0;
        setState(State::Ready);
        emit identifyFinished(true, tr("%1 · S/N %2 · firmware %3").arg(idn->model, idn->serial, idn->firmware));
    });
}

void TesterLink::onTimeout()
{
    ++m_consecutiveTimeouts;
    if (m_state == State::Ready && m_consecutiveTimeouts >= m_lossThreshold) {
        m_wasReadyBeforeLoss = true;
        setState(State::Lost, tr("Le testeur ne répond plus (%1 délais dépassés).").arg(m_consecutiveTimeouts));
        m_reconnectTimer.start();
    }
}

void TesterLink::onResponse()
{
    m_consecutiveTimeouts = 0;
    if (m_state == State::Lost && m_transport && m_transport->isOpen()) {
        m_wasReadyBeforeLoss = false;
        setState(State::Ready);
        emit linkRestored();
    }
}

void TesterLink::onTransportFatal(Transport::Error, const QString &text)
{
    m_channel.setTransport(nullptr);
    if (m_transport) {
        m_transport->deleteLater();
        (void)m_transport.release();
    }
    if (m_state == State::Ready || m_state == State::Lost) m_wasReadyBeforeLoss = true;
    setState(State::Lost, text);
    m_reconnectTimer.start();
}

void TesterLink::tryReconnect()
{
    if (m_state != State::Lost) {
        m_reconnectTimer.stop();
        return;
    }
    if (m_transport && m_transport->isOpen()) {
        // Port toujours ouvert mais testeur muet : sonde *IDN? périodique.
        if (!m_channel.hasPending(QStringLiteral("idn"))) sendIdn(true);
        return;
    }
    m_transport = m_factory(m_profile);
    connect(m_transport.get(), &Transport::fatalError, this, &TesterLink::onTransportFatal);
    if (!m_transport->open()) {
        m_transport.reset();
        return;  // nouvel essai au prochain intervalle
    }
    m_reconnectTimer.stop();
    m_channel.setTransport(m_transport.get());
    qCInfo(lcLink) << "port rouvert, vérification de l'identité";
    // Seule une identification est envoyée : jamais de relance d'essai.
    sendIdn(true);
}

}  // namespace gpt
