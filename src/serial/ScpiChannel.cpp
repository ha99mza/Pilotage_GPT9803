#include "serial/ScpiChannel.h"

#include "serial/Transport.h"

#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcScpi, "gpt.scpi")

namespace gpt {

static constexpr int kMaxBuffer = 8192;

ScpiChannel::ScpiChannel(QObject *parent) : QObject(parent)
{
    m_clock.start();
    m_timeoutTimer.setSingleShot(true);
    m_timeoutTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_timeoutTimer, &QTimer::timeout, this, &ScpiChannel::onTimeout);
    m_pumpTimer.setSingleShot(true);
    connect(&m_pumpTimer, &QTimer::timeout, this, &ScpiChannel::pump);
}

ScpiChannel::~ScpiChannel()
{
    disconnect(m_dataConn);
    disconnect(m_destroyedConn);
}

void ScpiChannel::setTransport(Transport *transport)
{
    if (m_transport == transport) return;
    disconnect(m_dataConn);
    disconnect(m_destroyedConn);
    m_transport = transport;
    m_buffer.clear();

    // Une requête en vol sur l'ancien port ne recevra jamais de réponse.
    if (m_inflight) {
        m_timeoutTimer.stop();
        Reply r;
        r.failure = Failure::NotOpen;
        finish(r);
    }
    if (m_transport) {
        m_dataConn = connect(m_transport, &Transport::dataReceived, this, &ScpiChannel::onData);
        m_destroyedConn = connect(m_transport, &QObject::destroyed, this, [this] { setTransport(nullptr); });
    }
    schedulePump(0);
}

quint64 ScpiChannel::send(const QByteArray &command, const Options &options, QObject *context, Callback callback)
{
    Pending p;
    p.id = m_nextId++;
    p.command = command;
    p.options = options;
    p.context = context;
    p.hasContext = context != nullptr;
    p.callback = std::move(callback);
    m_queues[static_cast<int>(options.priority)].push_back(std::move(p));
    schedulePump(0);
    return m_nextId - 1;
}

int ScpiChannel::cancelQueued(const std::function<bool(const QString &)> &predicate)
{
    std::vector<Pending> removed;
    for (auto &q : m_queues) {
        for (auto it = q.begin(); it != q.end();) {
            if (predicate(it->options.tag)) {
                removed.push_back(std::move(*it));
                it = q.erase(it);
            } else {
                ++it;
            }
        }
    }
    Reply r;
    r.failure = Failure::Cancelled;
    for (auto &p : removed) deliver(p, r);
    return static_cast<int>(removed.size());
}

void ScpiChannel::cancelAll() { cancelQueued([](const QString &) { return true; }); }

bool ScpiChannel::isIdle() const { return !m_inflight && queuedCount() == 0; }

bool ScpiChannel::hasPending(const QString &tag) const
{
    if (m_inflight && m_inflight->options.tag == tag) return true;
    for (const auto &q : m_queues)
        for (const auto &p : q)
            if (p.options.tag == tag) return true;
    return false;
}

int ScpiChannel::queuedCount() const
{
    int n = 0;
    for (const auto &q : m_queues) n += static_cast<int>(q.size());
    return n;
}

void ScpiChannel::schedulePump(int delayMs)
{
    if (m_inflight) return;
    if (delayMs <= 0 && !m_pumpTimer.isActive()) {
        m_pumpTimer.start(0);
    } else if (delayMs > 0) {
        const int remaining = m_pumpTimer.isActive() ? m_pumpTimer.remainingTime() : 0;
        m_pumpTimer.start(qMax(delayMs, remaining));
    }
}

void ScpiChannel::pump()
{
    if (m_inflight) return;

    // Période de purge après un dépassement de délai.
    const qint64 now = m_clock.elapsed();
    if (now < m_quietUntil) {
        m_pumpTimer.start(static_cast<int>(m_quietUntil - now));
        return;
    }

    std::deque<Pending> *queue = nullptr;
    for (int prio = 2; prio >= 0; --prio) {
        if (!m_queues[prio].empty()) {
            queue = &m_queues[prio];
            break;
        }
    }
    if (!queue) return;

    m_inflight = std::move(queue->front());
    queue->pop_front();

    if (!m_transport || !m_transport->isOpen()) {
        Reply r;
        r.failure = Failure::NotOpen;
        finish(r);
        return;
    }

    const QByteArray frame = m_inflight->command + m_terminator;
    m_buffer.clear();
    m_requestClock.start();
    emit traffic(true, m_inflight->command);
    if (m_transport->write(frame) != frame.size()) {
        qCWarning(lcScpi) << "écriture incomplète" << m_inflight->command;
        Reply r;
        r.failure = Failure::WriteError;
        finish(r);
        return;
    }

    if (m_inflight->options.expectsResponse) {
        m_timeoutTimer.start(m_inflight->options.timeoutMs);
    } else {
        // Commande sans réponse : on laisse au testeur le temps de la traiter.
        m_timeoutTimer.stop();
        QTimer::singleShot(m_inflight->options.settleMs, this, [this, id = m_inflight->id] {
            if (m_inflight && m_inflight->id == id && !m_inflight->options.expectsResponse) {
                Reply r;
                r.ok = true;
                r.latencyMs = m_requestClock.elapsed();
                finish(r);
            }
        });
    }
}

void ScpiChannel::onData(const QByteArray &data)
{
    m_buffer += data;
    if (m_buffer.size() > kMaxBuffer) {
        emit lineDiscarded(m_buffer.left(64), QStringLiteral("tampon saturé sans fin de ligne"));
        m_buffer.clear();
        return;
    }
    for (;;) {
        int idx = -1;
        for (int i = 0; i < m_buffer.size(); ++i) {
            if (m_buffer[i] == '\n' || m_buffer[i] == '\r') {
                idx = i;
                break;
            }
        }
        if (idx < 0) break;
        const QByteArray line = m_buffer.left(idx).trimmed();
        m_buffer.remove(0, idx + 1);
        if (!line.isEmpty()) handleLine(line);
    }
}

void ScpiChannel::handleLine(const QByteArray &line)
{
    emit traffic(false, line);
    if (m_clock.elapsed() < m_quietUntil) {
        emit lineDiscarded(line, QStringLiteral("réponse tardive après dépassement de délai"));
        return;
    }
    if (!m_inflight || !m_inflight->options.expectsResponse) {
        emit lineDiscarded(line, QStringLiteral("ligne non sollicitée"));
        return;
    }
    if (m_inflight->options.validator && !m_inflight->options.validator(line)) {
        emit lineDiscarded(line, QStringLiteral("réponse inattendue pour %1").arg(QString::fromLatin1(m_inflight->command)));
        return;
    }
    m_timeoutTimer.stop();
    Reply r;
    r.ok = true;
    r.data = line;
    r.latencyMs = m_requestClock.elapsed();
    emit responseReceived();
    finish(r);
}

void ScpiChannel::onTimeout()
{
    if (!m_inflight) return;
    const QByteArray cmd = m_inflight->command;
    qCInfo(lcScpi) << "délai dépassé" << cmd;
    m_quietUntil = m_clock.elapsed() + m_drainMs;
    m_buffer.clear();
    if (m_transport) m_transport->clearInput();
    Reply r;
    r.failure = Failure::Timeout;
    r.latencyMs = m_requestClock.elapsed();
    emit requestTimedOut(cmd);
    finish(r);
}

void ScpiChannel::finish(const Reply &reply)
{
    if (!m_inflight) return;
    Pending p = std::move(*m_inflight);
    m_inflight.reset();
    deliver(p, reply);
    if (reply.failure == Failure::NotOpen) failAllQueued(Failure::NotOpen);
    schedulePump(m_gapMs);
}

void ScpiChannel::deliver(Pending &p, const Reply &reply)
{
    if (p.hasContext && !p.context) return;
    if (p.callback) p.callback(reply);
}

void ScpiChannel::failAllQueued(Failure f)
{
    if (m_transport && m_transport->isOpen()) return;
    std::vector<Pending> all;
    for (auto &q : m_queues) {
        for (auto &p : q) all.push_back(std::move(p));
        q.clear();
    }
    Reply r;
    r.failure = f;
    for (auto &p : all) deliver(p, r);
}

}  // namespace gpt
