#pragma once

#include "core/Types.h"

#include <QElapsedTimer>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVector>

#include <optional>

namespace gpt::sim {

struct SimStep {
    QString type = QStringLiteral("ACW");
    double voltageV = 1000.0;
    int durationMs = 3000;
    bool pass = true;
    bool holdAfter = false;  // AUTO : le programme passe en HOLD après l'étape
    double currentMilliA = 0.050;
    double resistanceMOhm = 2000.0;
};

struct SimConfig {
    QByteArray idn = QByteArrayLiteral("GW-INSTEK,GPT-9803,SIM000123,V1.02");
    TestMode mode = TestMode::Manu;
    QList<SimStep> steps{SimStep{}};
    int rampMs = 500;
    bool clearResultsOnStart = true;  // à confirmer sur le testeur réel
    bool requireCrLf = true;          // ignore les commandes sans CR+LF
    bool stepPrefixInMeas = true;     // AUTO : MEAS? renvoie « STEPn, ... »
    int responseDelayMs = 2;
    int fragmentBytes = 0;            // >0 : réponse émise par morceaux
};

// Format : « TYPE:TENSION_V:DUREE_S:PASS|FAIL[:HOLD] » séparés par des virgules.
// Exemple : « ACW:1000:3:PASS:HOLD,IR:500:2:PASS ».
QList<SimStep> parseStepSpec(const QString &spec, QString *error = nullptr);

// Modèle comportemental du GPT-9803 tel que le décrit le cahier des charges.
// Les formats de réponse sont des hypothèses à confronter au banc réel.
class SimDevice : public QObject
{
    Q_OBJECT
public:
    explicit SimDevice(const SimConfig &config = SimConfig(), QObject *parent = nullptr);

    void feed(const QByteArray &bytes);

    SimConfig &config() { return m_cfg; }
    void setMuted(bool muted) { m_muted = muted; }
    bool isMuted() const { return m_muted; }
    void setExtraDelayMs(int ms) { m_extraDelayMs = ms; }
    void setDropEveryN(int n) { m_dropEveryN = n; }
    void setFailStep(int index, bool fail);
    // Le testeur ignore FUNC:TEST ON (interlock ouvert, mode local...).
    void setIgnoreStart(bool ignore) { m_ignoreStart = ignore; }
    // Le testeur se tait pendant N ms après FUNC:TEST ON (délai au démarrage).
    void setMuteAfterStartMs(int ms) { m_muteAfterStartMs = ms; }
    void setStepCount(int n);

    bool isRunning() const { return m_state != State::Idle; }
    bool isHolding() const { return m_state == State::Hold; }
    int currentStepIndex() const { return m_stepIdx; }
    int startCommandCount() const { return m_startCount; }
    int stopCommandCount() const { return m_stopCount; }
    const QStringList &commands() const { return m_commands; }
    int badTerminatorCount() const { return m_badTerminators; }

    // Boutons physiques du testeur.
    void pressStart();
    void pressStop();

signals:
    void output(const QByteArray &bytes);
    void log(const QString &line);

private:
    enum class State { Idle, Running, Hold };

    void handleLine(const QByteArray &line);
    void respond(const QByteArray &text);
    void emitBytes(const QByteArray &bytes);
    void advance();
    void start();
    void startStep(int idx);
    QByteArray measFor(int idx) const;
    QByteArray liveText(int idx) const;
    QByteArray finalText(int idx, bool pass, double elapsedS) const;
    QByteArray blankText(int idx) const;

    SimConfig m_cfg;
    State m_state = State::Idle;
    int m_stepIdx = 0;
    QElapsedTimer m_stepClock;
    QTimer m_ticker;
    QVector<std::optional<QByteArray>> m_results;
    QByteArray m_buffer;
    QStringList m_commands;
    bool m_muted = false;
    int m_extraDelayMs = 0;
    int m_dropEveryN = 0;
    int m_responseCount = 0;
    int m_startCount = 0;
    int m_stopCount = 0;
    int m_badTerminators = 0;
    bool m_ignoreStart = false;
    int m_muteAfterStartMs = 0;
};

}  // namespace gpt::sim
