#pragma once

#include "core/Types.h"
#include "settings/AppSettings.h"
#include "test/VerdictEvaluator.h"

#include <QElapsedTimer>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariant>

namespace gpt {

class Database;
class TesterLink;

// Déroulement d'un essai : identification de l'objet, démarrage, relevés
// périodiques, arrêt, lecture des résultats, verdict et enregistrement.
class TestController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString objectId READ objectId NOTIFY objectIdChanged)
    Q_PROPERTY(bool objectIdReady READ objectIdReady NOTIFY objectIdChanged)
    Q_PROPERTY(bool objectIdLocked READ objectIdLocked NOTIFY objectIdChanged)
    Q_PROPERTY(QString objectIdMessage READ objectIdMessage NOTIFY objectIdChanged)
    Q_PROPERTY(bool canStart READ canStart NOTIFY canStartChanged)
    Q_PROPERTY(QString startBlockReason READ startBlockReason NOTIFY canStartChanged)
    Q_PROPERTY(bool canStop READ canStop NOTIFY phaseChanged)
    Q_PROPERTY(bool canCloseUnknown READ canCloseUnknown NOTIFY phaseChanged)
    Q_PROPERTY(QString phase READ phaseName NOTIFY phaseChanged)
    Q_PROPERTY(QString phaseText READ phaseText NOTIFY phaseChanged)
    Q_PROPERTY(bool active READ isActive NOTIFY phaseChanged)
    Q_PROPERTY(bool testerStateUnknown READ testerStateUnknown NOTIFY phaseChanged)
    Q_PROPERTY(bool stopRequested READ stopRequested NOTIFY phaseChanged)
    Q_PROPERTY(qint64 elapsedMs READ elapsedMs NOTIFY elapsedChanged)
    Q_PROPERTY(QVariant lastVoltage READ lastVoltage NOTIFY liveChanged)
    Q_PROPERTY(QString lastVoltageKind READ lastVoltageKind NOTIFY liveChanged)
    Q_PROPERTY(qint64 lastVoltageAgeMs READ lastVoltageAgeMs NOTIFY elapsedChanged)
    Q_PROPERTY(QString lastQuality READ lastQuality NOTIFY liveChanged)
    Q_PROPERTY(QVariant currentStep READ currentStep NOTIFY liveChanged)
    Q_PROPERTY(int missingSamples READ missingSamples NOTIFY liveChanged)
    Q_PROPERTY(QVariantList livePoints READ livePoints NOTIFY liveChanged)
    Q_PROPERTY(QString commText READ commText NOTIFY commChanged)
    Q_PROPERTY(QString testId READ testId NOTIFY resultChanged)
    Q_PROPERTY(QString verdict READ verdict NOTIFY resultChanged)
    Q_PROPERTY(QString execStatus READ execStatus NOTIFY resultChanged)
    Q_PROPERTY(QString execStatusText READ execStatusText NOTIFY resultChanged)
    Q_PROPERTY(QString resultNote READ resultNote NOTIFY resultChanged)
    Q_PROPERTY(QVariantList stepResults READ stepResults NOTIFY resultChanged)
    Q_PROPERTY(QString syncState READ syncState NOTIFY syncStateChanged)
    Q_PROPERTY(QString syncText READ syncText NOTIFY syncStateChanged)
    Q_PROPERTY(QString programSummary READ programSummary NOTIFY programSummaryChanged)

public:
    enum class Phase { Idle, Starting, Verifying, Running, Hold, StopRequested, Finalizing, Finished, Unknown };
    Q_ENUM(Phase)

    // Origine d'une demande de démarrage. RelayContact est réservé à la
    // future détection de fermeture d'un relais : il passe par le même contrôle.
    enum class StartSource { OperatorButton, RelayContact };
    Q_ENUM(StartSource)

    TestController(TesterLink *link, Database *db, AppSettings *settings, QObject *parent = nullptr);

    // --- Identification de l'objet ---
    // Appelé à chaque frappe (clavier ou scanner) : l'ID n'est plus validé.
    Q_INVOKABLE void editObjectId(const QString &text);
    // Appelé sur Entrée (fin de scan) ou bouton « Valider ».
    Q_INVOKABLE bool submitObjectId(const QString &text);

    // --- Démarrage / arrêt ---
    Q_INVOKABLE bool startFromOperator() { return requestStart(StartSource::OperatorButton); }
    // Point d'entrée unique de tout démarrage.
    bool requestStart(StartSource source);
    QString startBlockReason() const;
    Q_INVOKABLE void requestStop();
    // Liaison perdue : l'opérateur a utilisé le bouton STOP physique et clôt l'essai.
    Q_INVOKABLE void closeUnknownTest();

    // --- Accesseurs ---
    QString objectId() const { return m_objectId; }
    bool objectIdReady() const { return m_objectReady; }
    bool objectIdLocked() const { return m_objectLocked; }
    QString objectIdMessage() const { return m_objectMessage; }
    bool canStart() const { return startBlockReason().isEmpty(); }
    bool canStop() const;
    bool canCloseUnknown() const { return m_phase == Phase::Unknown; }
    Phase phase() const { return m_phase; }
    QString phaseName() const;
    QString phaseText() const;
    bool isActive() const;
    bool testerStateUnknown() const { return m_phase == Phase::Unknown; }
    bool stopRequested() const { return m_stopRequested && isActive(); }
    qint64 elapsedMs() const;
    QVariant lastVoltage() const;
    QString lastVoltageKind() const { return m_lastVoltageKind; }
    qint64 lastVoltageAgeMs() const;
    QString lastQuality() const { return m_lastQuality; }
    QVariant currentStep() const;
    int missingSamples() const { return m_missing; }
    QVariantList livePoints() const { return m_livePoints; }
    QString commText() const { return m_commText; }
    QString testId() const { return m_rec.testId; }
    QString verdict() const;
    QString execStatus() const;
    QString execStatusText() const;
    QString resultNote() const { return m_resultNote; }
    QVariantList stepResults() const;
    QString syncState() const { return codeOf(m_syncState); }
    QString syncText() const { return frenchLabel(m_syncState); }
    QString programSummary() const;
    const TestRecord &record() const { return m_rec; }

signals:
    void objectIdChanged();
    void canStartChanged();
    void phaseChanged();
    void elapsedChanged();
    void liveChanged();
    void commChanged();
    void resultChanged();
    void syncStateChanged();
    void programSummaryChanged();
    void testFinished(const QString &testId);
    void startRejected(const QString &reason);

private:
    void setPhase(Phase p);
    void setComm(const QString &text);
    void markRunObserved();

    void preflight();
    void readBaseline(int index);
    void sendStartCommand();
    void confirmStart();
    void scheduleNextTick();
    void tick();
    void takeSample();
    void handleLiveReading(Sample s, const MeasReading &m, int queriedStep);
    void recordSample(const Sample &s);
    void pollStatus();
    void onRunState(RunState state);
    void sendStop();
    void onLinkLost();
    void onLinkRestored();

    void finalize(EndReason reason);
    void readResult(int index);
    void completeFinalize();
    void refreshSyncState();

    QList<int> stepsToRead() const;
    int scanStep() const;

    TesterLink *m_link;
    Database *m_db;
    AppSettings *m_settings;

    QString m_objectId;
    bool m_objectReady = false;
    bool m_objectLocked = false;
    QString m_objectMessage;

    Phase m_phase = Phase::Idle;
    StartSource m_startSource = StartSource::OperatorButton;
    TestRecord m_rec;
    ProgramConfig m_prog;
    TimingConfig m_timing;
    EndReason m_endReason = EndReason::TesterFinished;

    QMap<int, MeasReading> m_baseline;
    QSet<int> m_observedSteps;
    QMap<int, StepResult> m_results;
    bool m_runObserved = false;
    bool m_onSent = false;
    bool m_stopRequested = false;
    int m_startConfirmAttempts = 0;
    int m_stopMisses = 0;
    int m_scanIndex = 0;
    int m_staleScanCount = 0;

    QElapsedTimer m_clock;
    qint64 m_finalElapsedMs = 0;
    QTimer m_tickTimer;
    QTimer m_uiTimer;
    int m_tickIndex = 0;
    int m_seq = 0;
    bool m_sampleInFlight = false;
    bool m_statusInFlight = false;

    std::optional<double> m_lastVoltage;
    qint64 m_lastVoltageAt = 0;
    QString m_lastVoltageKind;
    QString m_lastQuality;
    std::optional<int> m_currentStep;
    int m_missing = 0;
    QVariantList m_livePoints;

    QString m_commText;
    QString m_resultNote;
    bool m_hasResult = false;
    SyncState m_syncState = SyncState::NotQueued;
};

}  // namespace gpt
