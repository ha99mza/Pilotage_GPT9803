#include "test/TestController.h"

#include "device/TesterLink.h"
#include "protocol/GptProtocol.h"
#include "storage/Database.h"

#include <QLoggingCategory>
#include <QRegularExpression>
#include <QUuid>

Q_LOGGING_CATEGORY(lcTest, "gpt.test")

namespace gpt {

namespace {
const QString kTagControl = QStringLiteral("control");
const QString kTagSample = QStringLiteral("sample");
const QString kTagStatus = QStringLiteral("status");

ScpiChannel::Validator measValidator()
{
    return [](const QByteArray &l) { return protocol::parseMeas(l).valid; };
}
ScpiChannel::Validator stateValidator()
{
    return [](const QByteArray &l) { return protocol::looksLikeTestState(l); };
}
}  // namespace

TestController::TestController(TesterLink *link, Database *db, AppSettings *settings, QObject *parent)
    : QObject(parent), m_link(link), m_db(db), m_settings(settings)
{
    m_tickTimer.setSingleShot(true);
    m_tickTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_tickTimer, &QTimer::timeout, this, &TestController::tick);
    m_uiTimer.setInterval(250);
    connect(&m_uiTimer, &QTimer::timeout, this, &TestController::elapsedChanged);

    connect(m_link, &TesterLink::stateChanged, this, &TestController::canStartChanged);
    connect(m_link, &TesterLink::linkLost, this, &TestController::onLinkLost);
    connect(m_link, &TesterLink::linkRestored, this, &TestController::onLinkRestored);
    connect(m_link, &TesterLink::traffic, this, [this](bool out, const QByteArray &data) {
        if (isActive() && !m_rec.testId.isEmpty()) m_db->logTraffic(m_rec.testId, out, data);
    });
    connect(m_db, &Database::writableChanged, this, &TestController::canStartChanged);
    connect(m_db, &Database::syncChanged, this, &TestController::refreshSyncState);
    connect(m_settings, &AppSettings::programChanged, this, &TestController::programSummaryChanged);
}

// ------------------------------------------------------------------ Objet

void TestController::editObjectId(const QString &text)
{
    if (m_objectLocked) return;
    if (text == m_objectId && !m_objectReady) return;
    m_objectId = text;
    m_objectReady = false;
    m_objectMessage.clear();
    emit objectIdChanged();
    emit canStartChanged();
}

bool TestController::submitObjectId(const QString &text)
{
    if (m_objectLocked) return false;
    // L'ID reste une chaîne : les zéros initiaux sont conservés.
    const QString id = text.trimmed();
    m_objectId = id;
    m_objectReady = false;
    const QRegularExpression re(m_settings->objectIdPattern());
    if (id.isEmpty()) {
        m_objectMessage = tr("ID vide.");
    } else if (!re.isValid() || !re.match(id).hasMatch()) {
        m_objectMessage = tr("ID « %1 » non conforme.").arg(id);
    } else {
        m_objectReady = true;
        m_objectMessage = tr("ID prêt");
    }
    // Un nouvel objet efface l'affichage du résultat précédent.
    if (m_phase == Phase::Finished && m_objectReady) {
        m_hasResult = false;
        m_results.clear();
        m_livePoints.clear();
        m_lastVoltage.reset();
        m_currentStep.reset();
        m_missing = 0;
        m_resultNote.clear();
        m_rec = TestRecord{};
        m_syncState = SyncState::NotQueued;
        setPhase(Phase::Idle);
        emit resultChanged();
        emit liveChanged();
        emit syncStateChanged();
        emit elapsedChanged();
    }
    emit objectIdChanged();
    emit canStartChanged();
    return m_objectReady;
}

// --------------------------------------------------------------- Démarrage

bool TestController::isActive() const
{
    return m_phase != Phase::Idle && m_phase != Phase::Finished;
}

QString TestController::startBlockReason() const
{
    if (isActive()) return tr("Essai en cours.");
    if (!m_objectReady) return tr("Scanner ou saisir l'ID de l'objet, puis valider.");
    if (!m_link->isIdentified()) return tr("GPT-9803 non identifié : voir Réglages → Testeur.");
    if (!m_db->isWritable()) return tr("Écriture locale indisponible : essai impossible.");
    return QString();
}

bool TestController::requestStart(StartSource source)
{
    // Contrôle à jour de l'écriture locale avant toute action.
    m_db->checkWritable();
    const QString reason = startBlockReason();
    if (!reason.isEmpty()) {
        qCInfo(lcTest) << "démarrage refusé" << source << reason;
        emit startRejected(reason);
        return false;
    }
    m_startSource = source;
    m_prog = m_settings->program();
    m_timing = m_settings->timing();

    const IdnInfo &idn = m_link->identity();
    const SerialProfile &prof = m_link->profile();
    m_rec = TestRecord{};
    m_rec.testId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_rec.objectId = m_objectId;
    m_rec.testerModel = idn.model;
    m_rec.testerSerial = idn.serial;
    m_rec.testerFirmware = idn.firmware;
    m_rec.connectionMode = prof.mode;
    m_rec.portName = prof.portName;
    m_rec.baudRate = lineSettingsFor(prof).baudRate;
    m_rec.mode = m_prog.mode;
    m_rec.programId = m_prog.programId;
    m_rec.programSource = m_prog.programSource;
    m_rec.expectedSteps = m_prog.mode == TestMode::Auto ? m_prog.expectedSteps : QList<int>{};
    m_rec.startedAt = QDateTime::currentDateTimeUtc();
    m_rec.status = ExecStatus::Starting;

    // 1) Enregistrement local de l'essai...
    if (!m_db->insertTest(m_rec)) {
        const QString err = tr("Enregistrement local impossible : %1").arg(m_db->lastError());
        emit startRejected(err);
        emit canStartChanged();
        return false;
    }
    // 2) ... et verrouillage de l'ID, avant toute commande de démarrage.
    m_objectLocked = true;
    m_objectMessage = tr("ID verrouillé pendant l'essai");
    emit objectIdChanged();

    m_baseline.clear();
    m_observedSteps.clear();
    m_results.clear();
    m_runObserved = false;
    m_onSent = false;
    m_stopRequested = false;
    m_startConfirmAttempts = 0;
    m_stopMisses = 0;
    m_scanIndex = 0;
    m_staleScanCount = 0;
    m_tickIndex = 0;
    m_seq = 0;
    m_sampleInFlight = false;
    m_statusInFlight = false;
    m_lastVoltage.reset();
    m_lastVoltageKind.clear();
    m_lastQuality.clear();
    m_currentStep.reset();
    m_missing = 0;
    m_livePoints.clear();
    m_resultNote.clear();
    m_hasResult = false;
    m_finalElapsedMs = 0;
    m_clock.invalidate();
    m_syncState = SyncState::NotQueued;
    emit liveChanged();
    emit resultChanged();
    emit syncStateChanged();

    qCInfo(lcTest) << "essai" << m_rec.testId << "objet" << m_rec.objectId << "source" << source;
    setPhase(Phase::Starting);
    setComm(tr("Vérification de l'état du testeur…"));
    preflight();
    return true;
}

// Le testeur doit être au repos avant tout démarrage.
void TestController::preflight()
{
    ScpiChannel::Options o;
    o.priority = ScpiChannel::Priority::High;
    o.timeoutMs = m_timing.commandTimeoutMs;
    o.tag = kTagControl;
    o.validator = stateValidator();
    m_link->channel()->send(protocol::kTestQuery, o, this, [this](const ScpiChannel::Reply &r) {
        if (m_phase != Phase::Starting) return;
        if (m_stopRequested) {
            finalize(EndReason::OperatorStop);
            return;
        }
        if (!r.ok) {
            m_resultNote = tr("Le testeur ne répond pas : essai non démarré.");
            finalize(EndReason::StartFailed);
            return;
        }
        const RunState st = protocol::parseTestState(r.data);
        if (st != RunState::Idle) {
            m_resultNote = tr("Le testeur signale un essai déjà en cours (%1) : démarrage refusé.")
                               .arg(QString::fromLatin1(r.data));
            finalize(EndReason::StartFailed);
            return;
        }
        setComm(tr("Lecture des résultats antérieurs…"));
        readBaseline(0);
    });
}

// Lecture des résultats présents avant le démarrage, pour ne jamais les
// attribuer à l'essai courant.
void TestController::readBaseline(int index)
{
    const QList<int> steps = stepsToRead();
    if (index >= steps.size()) {
        sendStartCommand();
        return;
    }
    const int step = steps.at(index);
    ScpiChannel::Options o;
    o.priority = ScpiChannel::Priority::High;
    o.timeoutMs = m_timing.commandTimeoutMs;
    o.tag = kTagControl;
    o.validator = measValidator();
    m_link->channel()->send(protocol::measCommand(step), o, this, [this, index, step](const ScpiChannel::Reply &r) {
        if (m_phase != Phase::Starting) return;
        if (m_stopRequested) {
            finalize(EndReason::OperatorStop);
            return;
        }
        if (!r.ok) {
            m_resultNote = tr("Le testeur ne répond pas : essai non démarré.");
            finalize(EndReason::StartFailed);
            return;
        }
        m_baseline.insert(step, protocol::parseMeas(r.data));
        readBaseline(index + 1);
    });
}

void TestController::sendStartCommand()
{
    if (m_stopRequested) {
        finalize(EndReason::OperatorStop);
        return;
    }
    setComm(tr("Envoi de FUNC:TEST ON…"));
    ScpiChannel::Options o;
    o.expectsResponse = false;
    o.priority = ScpiChannel::Priority::High;
    o.tag = kTagControl;
    o.settleMs = 150;
    m_onSent = true;
    m_clock.start();
    m_db->updateRunState(m_rec.testId, ExecStatus::Starting, false);
    m_uiTimer.start();
    scheduleNextTick();
    m_link->channel()->send(protocol::kTestOn, o, this, [this](const ScpiChannel::Reply &r) {
        if (m_phase != Phase::Starting) return;
        if (!r.ok) {
            // Commande peut-être partie : l'état est inconnu, jamais de nouvel envoi.
            setPhase(Phase::Verifying);
            setComm(tr("Port indisponible après l'envoi : vérification de l'état…"));
            return;
        }
        confirmStart();
    });
}

void TestController::confirmStart()
{
    ScpiChannel::Options o;
    o.priority = ScpiChannel::Priority::High;
    o.timeoutMs = m_timing.commandTimeoutMs;
    o.tag = kTagControl;
    o.validator = stateValidator();
    m_link->channel()->send(protocol::kTestQuery, o, this, [this](const ScpiChannel::Reply &r) {
        if (m_phase != Phase::Starting) return;
        if (!r.ok) {
            // Délai dépassé au démarrage : on vérifie l'état avant toute autre action.
            setPhase(Phase::Verifying);
            setComm(tr("Pas de confirmation du démarrage : vérification de l'état du testeur…"));
            return;
        }
        const RunState st = protocol::parseTestState(r.data);
        if (st == RunState::Running || st == RunState::Hold) {
            markRunObserved();
            setPhase(st == RunState::Hold ? Phase::Hold : Phase::Running);
            setComm(tr("Communication OK"));
            return;
        }
        if (st == RunState::Idle && m_runObserved) {
            finalize(m_stopRequested ? EndReason::OperatorStop : EndReason::TesterFinished);
            return;
        }
        if (++m_startConfirmAttempts < 4) {
            QTimer::singleShot(300, this, [this] {
                if (m_phase == Phase::Starting) confirmStart();
            });
            return;
        }
        m_resultNote = tr("Le testeur n'a pas démarré : vérifier l'interlock, le mode distant et le programme "
                          "sélectionné sur le GPT-9803.");
        finalize(EndReason::StartFailed);
    });
}

// ------------------------------------------------------- Relevés périodiques

void TestController::scheduleNextTick()
{
    // Échéances calculées sur l'horloge monotone : pas de dérive cumulée.
    const qint64 due = static_cast<qint64>(m_tickIndex + 1) * m_timing.sampleIntervalMs;
    const qint64 delay = due - m_clock.elapsed();
    m_tickTimer.start(static_cast<int>(qMax<qint64>(0, delay)));
}

void TestController::tick()
{
    if (!isActive() || m_phase == Phase::Finalizing) return;
    ++m_tickIndex;
    scheduleNextTick();
    emit elapsedChanged();
    takeSample();
    if (m_phase == Phase::Running || m_phase == Phase::Hold || m_phase == Phase::Verifying
        || m_phase == Phase::Unknown || m_phase == Phase::StopRequested) {
        if (!m_statusInFlight) pollStatus();
    }
}

int TestController::scanStep() const
{
    if (m_prog.mode == TestMode::Manu) return 0;
    if (m_prog.autoLiveQuery == QLatin1String("MEAS")) return 0;
    if (m_prog.expectedSteps.isEmpty()) return 0;
    return m_prog.expectedSteps.at(qBound(0, m_scanIndex, static_cast<int>(m_prog.expectedSteps.size()) - 1));
}

void TestController::takeSample()
{
    Sample s;
    s.seq = ++m_seq;
    s.elapsedMs = m_clock.elapsed();
    s.timestampUtc = QDateTime::currentDateTimeUtc();

    // La requête précédente n'a pas abouti : pas d'empilement, point manquant.
    if (m_sampleInFlight) {
        s.quality = SampleQuality::Skipped;
        recordSample(s);
        return;
    }
    const int step = scanStep();
    ScpiChannel::Options o;
    o.priority = ScpiChannel::Priority::Low;
    o.timeoutMs = m_timing.sampleTimeoutMs;
    o.tag = kTagSample;
    o.validator = measValidator();
    m_sampleInFlight = true;
    m_link->channel()->send(protocol::measCommand(step), o, this, [this, s, step](const ScpiChannel::Reply &r) mutable {
        m_sampleInFlight = false;
        if (!isActive()) return;
        if (!r.ok) {
            s.quality = r.failure == ScpiChannel::Failure::Timeout   ? SampleQuality::Timeout
                        : r.failure == ScpiChannel::Failure::NotOpen ? SampleQuality::Disconnected
                                                                     : SampleQuality::Skipped;
            recordSample(s);
            return;
        }
        s.raw = r.data;
        handleLiveReading(s, protocol::parseMeas(r.data), step);
    });
}

void TestController::handleLiveReading(Sample s, const MeasReading &m, int queriedStep)
{
    if (!m.valid) {
        s.quality = SampleQuality::Invalid;
        recordSample(s);
        return;
    }
    int step = queriedStep;
    if (m_prog.mode == TestMode::Auto && step <= 0 && m.step) step = *m.step;
    if (m_prog.mode == TestMode::Auto && step > 0) s.step = step;
    s.currentMilliA = m.currentMilliA;
    s.resistanceMOhm = m.resistanceMOhm;

    switch (m.judgement) {
    case Judgement::InProgress:
        markRunObserved();
        m_observedSteps.insert(m_prog.mode == TestMode::Manu ? 0 : step);
        if (step > 0) m_currentStep = step;
        m_staleScanCount = 0;
        if (m.voltageV) {
            if (m_prog.voltageFieldIsMeasured) {
                s.voltageV = m.voltageV;
                s.quality = SampleQuality::Valid;
            } else {
                s.setpointV = m.voltageV;
                s.quality = SampleQuality::Unavailable;
            }
        } else {
            s.quality = SampleQuality::Unavailable;
        }
        if (m_phase == Phase::Hold || m_phase == Phase::Verifying) setPhase(Phase::Running);
        break;
    case Judgement::Hold:
        markRunObserved();
        s.quality = SampleQuality::Unavailable;
        if (step > 0) m_currentStep = step;
        if (m_phase == Phase::Running || m_phase == Phase::Verifying) setPhase(Phase::Hold);
        break;
    case Judgement::Pass:
    case Judgement::Fail: {
        const int key = m_prog.mode == TestMode::Manu ? 0 : step;
        const auto base = m_baseline.constFind(key);
        const bool stale = !m_observedSteps.contains(key) && base != m_baseline.cend() && isFinal(base->judgement)
                           && base->raw.trimmed() == m.raw.trimmed() && !m_prog.acceptIdenticalResults;
        if (stale) {
            // Résultat antérieur à l'essai : jamais présenté comme une mesure reçue.
            s.quality = SampleQuality::Stale;
            if (m_prog.mode == TestMode::Auto && m_prog.autoLiveQuery != QLatin1String("MEAS") && m_runObserved
                && ++m_staleScanCount >= 3 && m_scanIndex + 1 < m_prog.expectedSteps.size()) {
                ++m_scanIndex;
                m_staleScanCount = 0;
            }
        } else {
            s.quality = SampleQuality::Final;
            s.finalVoltageV = m.voltageV;
            if (key >= 0 && (base == m_baseline.cend() || base->raw.trimmed() != m.raw.trimmed())) {
                markRunObserved();
                m_observedSteps.insert(key);
            }
            if (m_prog.mode == TestMode::Auto && step > 0 && step == scanStep()
                && m_scanIndex + 1 < m_prog.expectedSteps.size()) {
                ++m_scanIndex;
                m_staleScanCount = 0;
            }
        }
        break;
    }
    case Judgement::Stopped:
    case Judgement::Unknown:
        s.quality = SampleQuality::Unavailable;
        break;
    }
    recordSample(s);
}

void TestController::recordSample(const Sample &s)
{
    QVariantMap pt = toVariant(s);
    m_livePoints.append(pt);
    m_lastQuality = codeOf(s.quality);
    switch (s.quality) {
    case SampleQuality::Valid:
        m_lastVoltage = s.voltageV;
        m_lastVoltageAt = s.elapsedMs;
        m_lastVoltageKind = tr("mesurée");
        break;
    case SampleQuality::Final:
        if (s.finalVoltageV) {
            m_lastVoltage = s.finalVoltageV;
            m_lastVoltageAt = s.elapsedMs;
            m_lastVoltageKind = tr("valeur finale");
        }
        break;
    case SampleQuality::Unavailable:
        if (s.setpointV && !m_lastVoltage) m_lastVoltageKind = tr("consigne %1 V").arg(*s.setpointV, 0, 'f', 0);
        break;
    case SampleQuality::Timeout:
    case SampleQuality::Skipped:
    case SampleQuality::Disconnected:
    case SampleQuality::Invalid:
    case SampleQuality::Stale:
        ++m_missing;
        break;
    }
    if (!m_db->insertSample(m_rec.testId, s)) setComm(tr("Échec d'écriture locale d'un relevé : %1").arg(m_db->lastError()));
    emit liveChanged();
}

void TestController::pollStatus()
{
    ScpiChannel::Options o;
    o.priority = ScpiChannel::Priority::Low;
    o.timeoutMs = m_timing.sampleTimeoutMs;
    o.tag = kTagStatus;
    o.validator = stateValidator();
    m_statusInFlight = true;
    m_link->channel()->send(protocol::kTestQuery, o, this, [this](const ScpiChannel::Reply &r) {
        m_statusInFlight = false;
        if (!r.ok || !isActive()) return;
        onRunState(protocol::parseTestState(r.data));
    });
}

void TestController::onRunState(RunState state)
{
    switch (m_phase) {
    case Phase::Running:
    case Phase::Hold:
    case Phase::Verifying:
    case Phase::Unknown:
        if (state == RunState::Running || state == RunState::Hold) {
            markRunObserved();
            const Phase target = state == RunState::Hold ? Phase::Hold : Phase::Running;
            if (m_phase == Phase::Unknown || m_phase == Phase::Verifying) setComm(tr("Communication rétablie"));
            if (m_stopRequested) {
                // Arrêt demandé pendant la perte de liaison : envoyé dès le retour.
                setPhase(Phase::StopRequested);
                sendStop();
            } else if (m_phase != target) {
                setPhase(target);
            }
        } else if (state == RunState::Idle) {
            if (m_phase == Phase::Unknown) setComm(tr("Communication rétablie : essai terminé côté testeur"));
            finalize(m_stopRequested ? EndReason::OperatorStop : EndReason::TesterFinished);
        }
        break;
    case Phase::StopRequested:
        if (state == RunState::Idle) {
            finalize(EndReason::OperatorStop);
        } else if (state == RunState::Running || state == RunState::Hold) {
            ++m_stopMisses;
            if (m_stopMisses == 3) sendStop();
            if (m_stopMisses >= 6) setComm(tr("Arrêt non confirmé par le testeur : utiliser le bouton STOP du GPT-9803."));
        }
        break;
    default:
        break;
    }
}

// ------------------------------------------------------------------- Arrêt

bool TestController::canStop() const
{
    return m_phase == Phase::Starting || m_phase == Phase::Verifying || m_phase == Phase::Running
           || m_phase == Phase::Hold || m_phase == Phase::Unknown
           || (m_phase == Phase::StopRequested);
}

void TestController::requestStop()
{
    if (!canStop()) return;
    const bool first = !m_stopRequested;
    m_stopRequested = true;
    // L'arrêt passe devant les relevés périodiques en attente.
    m_link->channel()->cancelQueued([](const QString &tag) { return tag == kTagSample || tag == kTagStatus; });
    qCInfo(lcTest) << "arrêt demandé" << m_rec.testId;

    if (m_phase == Phase::Starting && !m_onSent) {
        // Aucune commande de démarrage partie : la séquence s'arrêtera d'elle-même.
        setComm(tr("Arrêt demandé avant le démarrage."));
        emit phaseChanged();
        return;
    }
    if (m_phase == Phase::Unknown) {
        setComm(tr("Arrêt demandé, mais la liaison est perdue : utiliser le bouton STOP du GPT-9803."));
        sendStop();
        emit phaseChanged();
        return;
    }
    setPhase(Phase::StopRequested);
    if (first) setComm(tr("FUNC:TEST OFF envoyé, attente de confirmation…"));
    sendStop();
}

void TestController::sendStop()
{
    ScpiChannel::Options o;
    o.expectsResponse = false;
    o.priority = ScpiChannel::Priority::High;
    o.tag = kTagControl;
    o.settleMs = 100;
    m_link->channel()->send(protocol::kTestOff, o, this, [this](const ScpiChannel::Reply &) {
        if (m_phase != Phase::StopRequested) return;
        ScpiChannel::Options q;
        q.priority = ScpiChannel::Priority::High;
        q.timeoutMs = m_timing.commandTimeoutMs;
        q.tag = kTagControl;
        q.validator = stateValidator();
        m_link->channel()->send(protocol::kTestQuery, q, this, [this](const ScpiChannel::Reply &r) {
            if (r.ok) onRunState(protocol::parseTestState(r.data));
        });
    });
}

void TestController::onLinkLost()
{
    if (!isActive() || m_phase == Phase::Finalizing) return;
    setPhase(Phase::Unknown);
    setComm(m_link->lastError());
}

void TestController::onLinkRestored()
{
    emit canStartChanged();
    if (m_phase == Phase::Unknown && !m_statusInFlight) pollStatus();
}

void TestController::closeUnknownTest()
{
    if (m_phase != Phase::Unknown) return;
    m_resultNote = tr("Liaison perdue pendant l'essai ; essai clos par l'opérateur après arrêt physique du testeur.");
    finalize(EndReason::LinkLostClosed);
    // Nouvelle identification (*IDN? uniquement) avant tout nouvel essai.
    m_link->closePort();
    m_link->identify();
}

// ------------------------------------------------------------- Résultats

QList<int> TestController::stepsToRead() const
{
    if (m_prog.mode == TestMode::Manu) return {0};
    return m_prog.expectedSteps;
}

void TestController::finalize(EndReason reason)
{
    if (m_phase == Phase::Finalizing || m_phase == Phase::Finished || m_phase == Phase::Idle) return;
    m_endReason = reason;
    m_tickTimer.stop();
    m_uiTimer.stop();
    m_finalElapsedMs = m_clock.isValid() ? m_clock.elapsed() : 0;
    m_link->channel()->cancelQueued([](const QString &tag) { return tag == kTagSample || tag == kTagStatus; });
    setPhase(Phase::Finalizing);
    if (reason == EndReason::LinkLostClosed || reason == EndReason::StartFailed || !m_onSent) {
        completeFinalize();
        return;
    }
    setComm(tr("Lecture des résultats…"));
    QTimer::singleShot(200, this, [this] { readResult(0); });
}

void TestController::readResult(int index)
{
    const QList<int> steps = stepsToRead();
    if (index >= steps.size()) {
        completeFinalize();
        return;
    }
    const int step = steps.at(index);
    ScpiChannel::Options o;
    o.priority = ScpiChannel::Priority::Normal;
    o.timeoutMs = m_timing.commandTimeoutMs;
    o.tag = kTagControl;
    o.validator = measValidator();
    auto attempt = std::make_shared<int>(0);
    auto issue = std::make_shared<std::function<void()>>();
    *issue = [this, index, step, o, attempt, issue]() {
        m_link->channel()->send(protocol::measCommand(step), o, this, [this, index, step, attempt, issue](const ScpiChannel::Reply &r) {
            StepResult res;
            res.step = step;
            if (!r.ok) {
                if (++*attempt < 2 && r.failure == ScpiChannel::Failure::Timeout) {
                    (*issue)();
                    return;
                }
                res.note = tr("Résultat illisible (pas de réponse).");
                m_results.insert(step, res);
                *issue = nullptr;  // rompt le cycle de références
                readResult(index + 1);
                return;
            }
            const MeasReading m = protocol::parseMeas(r.data);
            res.raw = r.data;
            res.type = m.type;
            res.judgement = m.judgement;
            res.voltageV = m.voltageV;
            res.currentMilliA = m.currentMilliA;
            res.resistanceMOhm = m.resistanceMOhm;
            res.testTimeS = m.testTimeS;
            const auto base = m_baseline.constFind(step);
            const QByteArray baseRaw = base != m_baseline.cend() ? base->raw : QByteArray();
            const Judgement baseJ = base != m_baseline.cend() ? base->judgement : Judgement::Unknown;
            res.attributable = m_runObserved
                               && VerdictEvaluator::isAttributable(m, baseRaw, baseJ, m_observedSteps.contains(step),
                                                                   m_prog.acceptIdenticalResults);
            if (res.attributable) {
                res.verdict = m.judgement == Judgement::Pass ? Verdict::Pass : Verdict::Fail;
            } else if (isFinal(m.judgement)) {
                res.note = tr("Résultat identique à celui présent avant l'essai : non attribué.");
            } else {
                res.note = tr("Pas de résultat final pour cette étape (%1).").arg(m.judgementText);
            }
            m_results.insert(step, res);
            *issue = nullptr;
            readResult(index + 1);
        });
    };
    (*issue)();
}

void TestController::completeFinalize()
{
    const Evaluation ev =
        VerdictEvaluator::evaluate(m_prog.mode, m_prog.expectedSteps, m_results, m_endReason, m_runObserved);
    m_rec.finishedAt = QDateTime::currentDateTimeUtc();
    m_rec.status = ev.status;
    m_rec.verdict = ev.verdict;
    m_rec.runObserved = m_runObserved;
    QStringList notes;
    if (!m_resultNote.isEmpty()) notes << m_resultNote;
    if (!ev.note.isEmpty()) notes << ev.note;
    if (m_missing > 0) notes << tr("%1 relevé(s) manquant(s).").arg(m_missing);
    m_rec.note = notes.join(QLatin1Char(' '));

    if (!m_db->finalizeTest(m_rec, m_results.values())) {
        notes << tr("ÉCHEC de l'enregistrement local du résultat : %1").arg(m_db->lastError());
    }
    m_resultNote = notes.join(QLatin1Char('\n'));
    m_hasResult = true;

    // L'objet suivant doit être scanné ou revalidé.
    m_objectLocked = false;
    m_objectReady = false;
    m_objectMessage = tr("Scanner l'objet suivant (ou valider de nouveau pour un nouvel essai du même objet)");
    qCInfo(lcTest) << "essai terminé" << m_rec.testId << codeOf(m_rec.status) << codeOf(m_rec.verdict);

    setComm(m_link->isIdentified() ? tr("Communication OK") : m_link->stateText());
    setPhase(Phase::Finished);
    refreshSyncState();
    emit resultChanged();
    emit objectIdChanged();
    emit testFinished(m_rec.testId);
}

void TestController::refreshSyncState()
{
    if (m_rec.testId.isEmpty() || !m_hasResult) return;
    const auto rec = m_db->loadTest(m_rec.testId);
    const SyncState s = rec ? rec->syncState : SyncState::NotQueued;
    if (s != m_syncState) {
        m_syncState = s;
        emit syncStateChanged();
    }
}

// ------------------------------------------------------------- Divers

void TestController::markRunObserved()
{
    if (m_runObserved) return;
    m_runObserved = true;
    m_db->updateRunState(m_rec.testId, ExecStatus::Running, true);
}

void TestController::setPhase(Phase p)
{
    if (m_phase == p) return;
    qCInfo(lcTest) << "phase" << m_phase << "->" << p;
    m_phase = p;
    if (p == Phase::StopRequested) m_db->updateRunState(m_rec.testId, ExecStatus::Stopping, m_runObserved);
    emit phaseChanged();
    emit canStartChanged();
}

void TestController::setComm(const QString &text)
{
    if (m_commText == text) return;
    m_commText = text;
    emit commChanged();
}

QString TestController::phaseName() const
{
    switch (m_phase) {
    case Phase::Idle: return QStringLiteral("IDLE");
    case Phase::Starting: return QStringLiteral("STARTING");
    case Phase::Verifying: return QStringLiteral("VERIFYING");
    case Phase::Running: return QStringLiteral("RUNNING");
    case Phase::Hold: return QStringLiteral("HOLD");
    case Phase::StopRequested: return QStringLiteral("STOP_REQUESTED");
    case Phase::Finalizing: return QStringLiteral("FINALIZING");
    case Phase::Finished: return QStringLiteral("FINISHED");
    case Phase::Unknown: return QStringLiteral("UNKNOWN");
    }
    return QString();
}

QString TestController::phaseText() const
{
    switch (m_phase) {
    case Phase::Idle: return m_objectReady ? tr("ID prêt — appuyer sur Démarrer") : tr("En attente de l'ID de l'objet");
    case Phase::Starting: return m_stopRequested ? tr("Arrêt demandé") : tr("Démarrage…");
    case Phase::Verifying: return tr("Vérification de l'état du testeur…");
    case Phase::Running: return tr("Essai en cours");
    case Phase::Hold: return tr("Programme en HOLD : action de l'opérateur requise sur le testeur");
    case Phase::StopRequested: return tr("Arrêt demandé");
    case Phase::Finalizing: return tr("Lecture des résultats…");
    case Phase::Finished: return tr("Essai terminé");
    case Phase::Unknown:
        return tr("État du testeur inconnu : utiliser le bouton STOP physique du GPT-9803");
    }
    return QString();
}

qint64 TestController::elapsedMs() const
{
    if (isActive() && m_phase != Phase::Finalizing) return m_clock.isValid() ? m_clock.elapsed() : 0;
    return m_finalElapsedMs;
}

QVariant TestController::lastVoltage() const { return m_lastVoltage ? QVariant(*m_lastVoltage) : QVariant(); }

qint64 TestController::lastVoltageAgeMs() const
{
    if (!m_lastVoltage) return -1;
    return qMax<qint64>(0, elapsedMs() - m_lastVoltageAt);
}

QVariant TestController::currentStep() const { return m_currentStep ? QVariant(*m_currentStep) : QVariant(); }

QString TestController::verdict() const { return m_hasResult ? codeOf(m_rec.verdict) : QString(); }
QString TestController::execStatus() const { return m_hasResult ? codeOf(m_rec.status) : QString(); }
QString TestController::execStatusText() const { return m_hasResult ? frenchLabel(m_rec.status) : QString(); }

QVariantList TestController::stepResults() const
{
    QVariantList out;
    for (const StepResult &s : m_results) out << toVariant(s);
    return out;
}

QString TestController::programSummary() const
{
    const ProgramConfig p = m_settings->program();
    QString s = codeOf(p.mode);
    if (!p.programId.isEmpty()) s += QStringLiteral(" %1").arg(p.programId);
    if (p.mode == TestMode::Auto) s += tr(" · étapes %1").arg(formatSteps(p.expectedSteps));
    return s;
}

}  // namespace gpt
