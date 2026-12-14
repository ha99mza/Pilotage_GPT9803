#include "SimDevice.h"

#include <QtMath>

namespace gpt::sim {

static QByteArray fmtKv(double v) { return QByteArray::number(v / 1000.0, 'f', 3) + "kV"; }
static QByteArray fmtTime(double s)
{
    QByteArray t = QByteArray::number(s, 'f', 1);
    while (t.size() < 5) t.prepend('0');
    return "T=" + t + "S";
}
// Symbole ohm codé sur un octet (0xEA en CP437), comme le ferait un afficheur.
static const QByteArray kOhm = QByteArray(1, static_cast<char>(0xEA));

QList<SimStep> parseStepSpec(const QString &spec, QString *error)
{
    QList<SimStep> out;
    const QStringList items = spec.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString &item : items) {
        const QStringList f = item.trimmed().split(QLatin1Char(':'));
        if (f.size() < 4) {
            if (error) *error = QStringLiteral("étape invalide : %1").arg(item);
            return {};
        }
        SimStep s;
        s.type = f.at(0).trimmed().toUpper();
        s.voltageV = f.at(1).toDouble();
        s.durationMs = static_cast<int>(f.at(2).toDouble() * 1000.0);
        s.pass = f.at(3).trimmed().compare(QLatin1String("FAIL"), Qt::CaseInsensitive) != 0;
        s.holdAfter = f.size() > 4 && f.at(4).trimmed().compare(QLatin1String("HOLD"), Qt::CaseInsensitive) == 0;
        out << s;
    }
    if (out.isEmpty() && error) *error = QStringLiteral("aucune étape");
    return out;
}

SimDevice::SimDevice(const SimConfig &config, QObject *parent) : QObject(parent), m_cfg(config)
{
    m_results.resize(m_cfg.steps.size());
    m_ticker.setInterval(20);
    connect(&m_ticker, &QTimer::timeout, this, &SimDevice::advance);
}

void SimDevice::setFailStep(int index, bool fail)
{
    if (index >= 0 && index < m_cfg.steps.size()) m_cfg.steps[index].pass = !fail;
}

void SimDevice::setStepCount(int n)
{
    while (m_cfg.steps.size() < n) m_cfg.steps << SimStep{};
    while (m_cfg.steps.size() > n && n > 0) m_cfg.steps.removeLast();
    m_results.resize(m_cfg.steps.size());
}

void SimDevice::feed(const QByteArray &bytes)
{
    m_buffer += bytes;
    for (;;) {
        const int lf = m_buffer.indexOf('\n');
        if (lf < 0) break;
        QByteArray line = m_buffer.left(lf);
        m_buffer.remove(0, lf + 1);
        const bool crlf = line.endsWith('\r');
        if (crlf) line.chop(1);
        if (!crlf && m_cfg.requireCrLf) {
            ++m_badTerminators;
            emit log(QStringLiteral("commande ignorée (terminaison LF sans CR) : %1").arg(QString::fromLatin1(line)));
            continue;
        }
        line = line.trimmed();
        if (!line.isEmpty()) handleLine(line);
    }
}

void SimDevice::handleLine(const QByteArray &line)
{
    m_commands << QString::fromLatin1(line);
    emit log(QStringLiteral("<< %1").arg(QString::fromLatin1(line)));
    const QByteArray cmd = line.toUpper().simplified();

    if (cmd == "*IDN?") {
        respond(m_cfg.idn);
    } else if (cmd == "FUNC:TEST ON") {
        ++m_startCount;
        if (m_ignoreStart) return;
        if (m_muteAfterStartMs > 0) {
            m_muted = true;
            QTimer::singleShot(m_muteAfterStartMs, this, [this] { m_muted = false; });
        }
        if (m_state == State::Idle) start();
        else if (m_state == State::Hold) startStep(m_stepIdx + 1);
    } else if (cmd == "FUNC:TEST OFF") {
        ++m_stopCount;
        pressStop();
    } else if (cmd == "FUNC:TEST?") {
        respond(m_state == State::Running ? "TEST ON" : m_state == State::Hold ? "TEST HOLD" : "TEST OFF");
    } else if (cmd == "MEAS?") {
        if (m_cfg.mode == TestMode::Manu) {
            respond(measFor(0));
        } else {
            const QByteArray body = measFor(m_stepIdx);
            respond(m_cfg.stepPrefixInMeas ? "STEP" + QByteArray::number(m_stepIdx + 1) + ", " + body : body);
        }
    } else if (cmd.startsWith("MEAS") && cmd.endsWith('?')) {
        bool ok = false;
        const int n = cmd.mid(4, cmd.size() - 5).toInt(&ok);
        if (ok && n >= 1 && n <= m_cfg.steps.size()) respond(measFor(n - 1));
        // Étape inexistante : pas de réponse.
    } else {
        emit log(QStringLiteral("commande inconnue ignorée"));
    }
}

void SimDevice::respond(const QByteArray &text)
{
    if (m_muted) return;
    ++m_responseCount;
    if (m_dropEveryN > 0 && m_responseCount % m_dropEveryN == 0) {
        emit log(QStringLiteral("réponse volontairement perdue"));
        return;
    }
    const QByteArray frame = text + "\r\n";
    QTimer::singleShot(m_cfg.responseDelayMs + m_extraDelayMs, this, [this, frame] {
        if (m_muted) return;
        emitBytes(frame);
    });
}

void SimDevice::emitBytes(const QByteArray &bytes)
{
    emit log(QStringLiteral(">> %1").arg(QString::fromLatin1(bytes.trimmed())));
    if (m_cfg.fragmentBytes <= 0) {
        emit output(bytes);
        return;
    }
    for (int i = 0; i < bytes.size(); i += m_cfg.fragmentBytes) {
        const QByteArray part = bytes.mid(i, m_cfg.fragmentBytes);
        QTimer::singleShot(i / m_cfg.fragmentBytes, this, [this, part] { emit output(part); });
    }
}

void SimDevice::start()
{
    if (m_cfg.clearResultsOnStart)
        for (auto &r : m_results) r.reset();
    startStep(0);
}

void SimDevice::startStep(int idx)
{
    if (m_cfg.mode == TestMode::Manu) idx = 0;
    if (idx >= m_cfg.steps.size()) {
        m_state = State::Idle;
        m_ticker.stop();
        return;
    }
    m_stepIdx = idx;
    m_results[idx].reset();
    m_state = State::Running;
    m_stepClock.start();
    m_ticker.start();
    emit log(QStringLiteral("étape %1 démarrée").arg(idx + 1));
}

void SimDevice::pressStart()
{
    if (m_state == State::Idle) start();
    else if (m_state == State::Hold) startStep(m_stepIdx + 1);
}

void SimDevice::pressStop()
{
    if (m_state == State::Running) {
        const SimStep &s = m_cfg.steps.at(m_stepIdx);
        m_results[m_stepIdx] = s.type.toLatin1() + ", STOP, " + fmtKv(0) + ", 0.000mA, "
                               + fmtTime(m_stepClock.elapsed() / 1000.0);
    }
    m_state = State::Idle;
    m_ticker.stop();
}

void SimDevice::advance()
{
    if (m_state != State::Running) return;
    const SimStep &s = m_cfg.steps.at(m_stepIdx);
    const qint64 t = m_stepClock.elapsed();
    const qint64 failAt = s.durationMs / 2;
    if (!s.pass && t >= failAt) {
        m_results[m_stepIdx] = finalText(m_stepIdx, false, t / 1000.0);
        // Après un FAIL, le programme s'arrête.
        m_state = State::Idle;
        m_ticker.stop();
        emit log(QStringLiteral("étape %1 : FAIL").arg(m_stepIdx + 1));
        return;
    }
    if (t >= s.durationMs) {
        m_results[m_stepIdx] = finalText(m_stepIdx, true, s.durationMs / 1000.0);
        emit log(QStringLiteral("étape %1 : PASS").arg(m_stepIdx + 1));
        const bool last = m_cfg.mode == TestMode::Manu || m_stepIdx + 1 >= m_cfg.steps.size();
        if (last) {
            m_state = State::Idle;
            m_ticker.stop();
        } else if (s.holdAfter) {
            m_state = State::Hold;
            m_ticker.stop();
            emit log(QStringLiteral("HOLD : attente de l'opérateur"));
        } else {
            startStep(m_stepIdx + 1);
        }
    }
}

QByteArray SimDevice::measFor(int idx) const
{
    if (idx < 0 || idx >= m_cfg.steps.size()) return blankText(0);
    if (m_state == State::Running && idx == m_stepIdx) return liveText(idx);
    if (m_state == State::Hold && idx == m_stepIdx + 1) {
        const SimStep &s = m_cfg.steps.at(idx);
        return s.type.toLatin1() + ", HOLD, " + fmtKv(0) + ", 0.000mA, " + fmtTime(0);
    }
    if (m_results.at(idx)) return *m_results.at(idx);
    return blankText(idx);
}

QByteArray SimDevice::liveText(int idx) const
{
    const SimStep &s = m_cfg.steps.at(idx);
    const double t = m_stepClock.elapsed();
    const double v = m_cfg.rampMs > 0 ? s.voltageV * qMin(1.0, t / m_cfg.rampMs) : s.voltageV;
    QByteArray third;
    if (s.type == QLatin1String("IR")) third = QByteArray::number(s.resistanceMOhm, 'f', 0) + "M" + kOhm;
    else third = QByteArray::number(s.currentMilliA * qMin(1.0, t / qMax(1, m_cfg.rampMs)), 'f', 3) + "mA";
    return s.type.toLatin1() + ", TEST, " + fmtKv(v) + ", " + third + ", " + fmtTime(t / 1000.0);
}

QByteArray SimDevice::finalText(int idx, bool pass, double elapsedS) const
{
    const SimStep &s = m_cfg.steps.at(idx);
    QByteArray third;
    if (s.type == QLatin1String("IR"))
        third = pass ? QByteArray::number(s.resistanceMOhm, 'f', 0) + "M" + kOhm : QByteArray("0.5M") + kOhm;
    else
        third = pass ? QByteArray::number(s.currentMilliA, 'f', 3) + "mA" : QByteArray("5.100mA");
    return s.type.toLatin1() + (pass ? ", PASS, " : ", FAIL, ") + fmtKv(s.voltageV) + ", " + third + ", "
           + fmtTime(elapsedS);
}

QByteArray SimDevice::blankText(int idx) const
{
    const QByteArray type = idx < m_cfg.steps.size() ? m_cfg.steps.at(idx).type.toLatin1() : QByteArray("ACW");
    return type + ", ----, " + fmtKv(0) + ", 0.000mA, " + fmtTime(0);
}

}  // namespace gpt::sim
