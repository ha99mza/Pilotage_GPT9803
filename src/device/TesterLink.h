#pragma once

#include "core/Types.h"
#include "serial/ScpiChannel.h"
#include "serial/SerialTransport.h"

#include <QObject>
#include <QTimer>

#include <functional>
#include <memory>

namespace gpt {

// Gère le port du testeur : ouverture, identification *IDN?, santé de la
// liaison, réouverture après retrait d'un adaptateur USB. N'envoie jamais
// de commande de démarrage.
class TesterLink : public QObject
{
    Q_OBJECT
public:
    enum class State { Closed, Opening, Identifying, Ready, Error, Lost };
    Q_ENUM(State)

    using TransportFactory = std::function<std::unique_ptr<Transport>(const SerialProfile &)>;

    explicit TesterLink(QObject *parent = nullptr);
    ~TesterLink() override;

    void setTransportFactory(TransportFactory factory);
    void setExpectedModel(const QString &model) { m_expectedModel = model; }
    void setIdentifyTimeoutMs(int ms) { m_identifyTimeoutMs = ms; }
    void setLossThreshold(int consecutiveTimeouts) { m_lossThreshold = consecutiveTimeouts; }
    void setReconnectIntervalMs(int ms) { m_reconnectTimer.setInterval(ms); }

    ScpiChannel *channel() { return &m_channel; }

    // Ferme l'ancien port, ouvre le nouveau et vérifie l'identité.
    void connectProfile(const SerialProfile &profile);
    // Envoie uniquement *IDN? sur le port courant (l'ouvre si besoin).
    void identify();
    void closePort();

    State state() const { return m_state; }
    QString stateText() const;
    bool isIdentified() const { return m_state == State::Ready; }
    bool isLost() const { return m_state == State::Lost; }
    const IdnInfo &identity() const { return m_identity; }
    const SerialProfile &profile() const { return m_profile; }
    QString lastError() const { return m_lastError; }
    int consecutiveTimeouts() const { return m_consecutiveTimeouts; }

signals:
    void stateChanged();
    void identityChanged();
    void identifyFinished(bool ok, const QString &message);
    void linkLost();
    void linkRestored();
    void traffic(bool outgoing, const QByteArray &data);

private:
    void setState(State s, const QString &error = QString());
    bool openTransport();
    void onTimeout();
    void onResponse();
    void onTransportFatal(Transport::Error e, const QString &text);
    void tryReconnect();
    void sendIdn(bool recovering);

    ScpiChannel m_channel;
    std::unique_ptr<Transport> m_transport;
    TransportFactory m_factory;
    SerialProfile m_profile;
    IdnInfo m_identity;
    State m_state = State::Closed;
    QString m_lastError;
    QString m_expectedModel = QStringLiteral("GPT-9803");
    int m_identifyTimeoutMs = 1500;
    int m_lossThreshold = 3;
    int m_consecutiveTimeouts = 0;
    bool m_wasReadyBeforeLoss = false;
    QTimer m_reconnectTimer;
};

}  // namespace gpt
