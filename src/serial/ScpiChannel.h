#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <array>
#include <deque>
#include <functional>
#include <optional>

namespace gpt {

class Transport;

// Canal requête/réponse ASCII au-dessus d'un Transport.
//  - une seule requête en vol à la fois, réponses associées à leur requête ;
//  - réponses fragmentées réassemblées jusqu'à CR ou LF ;
//  - délais d'attente bornés ; après un dépassement, les lignes arrivant
//    pendant une courte période de purge sont écartées (réponse tardive) ;
//  - trois niveaux de priorité : l'arrêt passe devant les relevés périodiques.
class ScpiChannel : public QObject
{
    Q_OBJECT
public:
    enum class Priority { Low = 0, Normal = 1, High = 2 };
    enum class Failure { None, Timeout, NotOpen, Cancelled, WriteError };

    struct Reply {
        bool ok = false;
        QByteArray data;
        Failure failure = Failure::None;
        qint64 latencyMs = 0;
    };
    using Callback = std::function<void(const Reply &)>;
    using Validator = std::function<bool(const QByteArray &)>;

    struct Options {
        bool expectsResponse = true;
        int timeoutMs = 1000;
        Priority priority = Priority::Normal;
        QString tag;
        // Ligne rejetée par le validateur : considérée comme parasite, on
        // continue d'attendre la bonne réponse jusqu'au délai.
        Validator validator;
        // Commande sans réponse : délai de garde avant la commande suivante.
        int settleMs = 60;
    };

    explicit ScpiChannel(QObject *parent = nullptr);
    ~ScpiChannel() override;

    void setTransport(Transport *transport);
    Transport *transport() const { return m_transport; }

    quint64 send(const QByteArray &command, const Options &options, QObject *context, Callback callback);

    // Retire les requêtes en file (pas celle en vol) dont l'étiquette correspond.
    int cancelQueued(const std::function<bool(const QString &tag)> &predicate);
    void cancelAll();

    bool isIdle() const;
    bool hasPending(const QString &tag) const;
    int queuedCount() const;

    void setDrainMs(int ms) { m_drainMs = ms; }
    void setInterCommandGapMs(int ms) { m_gapMs = ms; }
    void setTerminator(const QByteArray &t) { m_terminator = t; }

signals:
    void traffic(bool outgoing, const QByteArray &data);
    void lineDiscarded(const QByteArray &line, const QString &reason);
    void requestTimedOut(const QByteArray &command);
    void responseReceived();

private:
    struct Pending {
        quint64 id = 0;
        QByteArray command;
        Options options;
        QPointer<QObject> context;
        bool hasContext = false;
        Callback callback;
    };

    void schedulePump(int delayMs);
    void pump();
    void onData(const QByteArray &data);
    void handleLine(const QByteArray &line);
    void onTimeout();
    void finish(const Reply &reply);
    void deliver(Pending &p, const Reply &reply);
    void failAllQueued(Failure f);

    QPointer<Transport> m_transport;
    std::array<std::deque<Pending>, 3> m_queues;
    std::optional<Pending> m_inflight;
    QTimer m_timeoutTimer;
    QTimer m_pumpTimer;
    QElapsedTimer m_clock;
    QElapsedTimer m_requestClock;
    QByteArray m_buffer;
    QByteArray m_terminator = QByteArrayLiteral("\r\n");
    qint64 m_quietUntil = 0;
    quint64 m_nextId = 1;
    int m_drainMs = 250;
    int m_gapMs = 20;
    QMetaObject::Connection m_dataConn;
    QMetaObject::Connection m_destroyedConn;
};

}  // namespace gpt
