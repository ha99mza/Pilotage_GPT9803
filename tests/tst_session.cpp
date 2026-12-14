// Parcours complets avec le simulateur : scan/saisie, démarrage, arrêt,
// verdicts MANU/AUTO, HOLD, relevés manquants, perte de liaison, coupure.
#include "Bench.h"

#include "protocol/GptProtocol.h"

#include <QRegularExpression>
#include <QUuid>
#include <QSignalSpy>

using namespace gpt;
using namespace gpt::testing;
using Phase = TestController::Phase;

class TstSession : public QObject
{
    Q_OBJECT

    static int countCommand(const sim::SimDevice &d, const QString &c) { return static_cast<int>(d.commands().count(c)); }

private slots:
    // ------------------------------------------------------- Identification
    void scanWithEnterValidatesWithoutStarting()
    {
        Bench b;
        QVERIFY(b.connect());
        // Le lecteur tape les caractères un à un, puis Entrée.
        QString typed;
        for (QChar c : QStringLiteral("00051487")) {
            typed += c;
            b.ctl->editObjectId(typed);
            QVERIFY(!b.ctl->objectIdReady());
        }
        QVERIFY(b.ctl->submitObjectId(typed));
        QVERIFY(b.ctl->objectIdReady());
        QCOMPARE(b.ctl->objectId(), QStringLiteral("00051487"));  // zéros initiaux conservés
        QVERIFY(b.ctl->canStart());
        QTest::qWait(300);
        QCOMPARE(b.ctl->phase(), Phase::Idle);       // Entrée ne démarre pas
        QCOMPARE(b.device->startCommandCount(), 0);
        // Une nouvelle frappe invalide l'ID.
        b.ctl->editObjectId(QStringLiteral("000514870"));
        QVERIFY(!b.ctl->objectIdReady());
        QVERIFY(!b.ctl->canStart());
    }

    void invalidIdsRejected()
    {
        Bench b;
        QVERIFY(!b.ctl->submitObjectId(QStringLiteral("   ")));
        QVERIFY(!b.ctl->submitObjectId(QStringLiteral("abc def")));
        QVERIFY(b.ctl->submitObjectId(QStringLiteral("  A-12/3  ")));
        QCOMPARE(b.ctl->objectId(), QStringLiteral("A-12/3"));
    }

    void startConditions()
    {
        Bench b;
        QSignalSpy rejected(b.ctl.get(), &TestController::startRejected);
        b.ctl->submitObjectId(QStringLiteral("42"));
        QVERIFY(!b.ctl->canStart());                    // testeur non identifié
        QVERIFY(!b.ctl->startFromOperator());
        QVERIFY(b.connect());
        QVERIFY(b.ctl->canStart());
        b.db->close();                                   // stockage indisponible
        QVERIFY(!b.ctl->startFromOperator());
        QVERIFY(rejected.size() >= 2);
        QCOMPARE(b.device->startCommandCount(), 0);
    }

    void relaySourceUsesSameChecks()
    {
        Bench b;
        QVERIFY(b.connect());
        QVERIFY(!b.ctl->requestStart(TestController::StartSource::RelayContact));  // pas d'ID
        b.ctl->submitObjectId(QStringLiteral("R1"));
        b.fastTiming();
        b.ctl->submitObjectId(QStringLiteral("R1"));
        QVERIFY(b.ctl->requestStart(TestController::StartSource::RelayContact));
        QVERIFY(b.runToEnd());
    }

    // ------------------------------------------------------------- MANU
    void manuPass()
    {
        Bench b(quickConfig(TestMode::Manu, QStringLiteral("ACW:1000:1.5:PASS")));
        b.fastTiming();
        QVERIFY(b.connect());
        b.ctl->submitObjectId(QStringLiteral("00051487"));
        QVERIFY(b.ctl->startFromOperator());
        QVERIFY(b.ctl->objectIdLocked());
        // Essai enregistré avant l'envoi de FUNC:TEST ON.
        const QString id = b.ctl->testId();
        QVERIFY(QUuid::fromString(id).isNull() == false);
        QVERIFY(b.db->loadTest(id).has_value());
        QVERIFY(b.waitPhase(Phase::Running, 3000));
        QVERIFY(b.runToEnd());

        QCOMPARE(b.ctl->verdict(), QStringLiteral("PASS"));
        QCOMPARE(b.ctl->execStatus(), QStringLiteral("COMPLETED"));
        QCOMPARE(b.device->startCommandCount(), 1);
        QVERIFY(!b.ctl->objectIdLocked());
        // Ordre : vérification d'état, lecture préalable, démarrage.
        const QStringList cmds = b.device->commands();
        const int on = static_cast<int>(cmds.indexOf(QStringLiteral("FUNC:TEST ON")));
        QVERIFY(on > 0);
        QVERIFY(cmds.indexOf(QStringLiteral("FUNC:TEST?")) < on);
        QVERIFY(cmds.indexOf(QStringLiteral("MEAS?")) < on);
        QCOMPARE(b.device->badTerminatorCount(), 0);  // CR+LF partout

        const auto rec = b.db->loadTest(id);
        QCOMPARE(rec->verdict, Verdict::Pass);
        QCOMPARE(rec->objectId, QStringLiteral("00051487"));
        QCOMPARE(rec->syncState, SyncState::Pending);
        const auto samples = b.db->loadSamples(id);
        QVERIFY(samples.size() >= 4);
        int valid = 0;
        for (const Sample &s : samples) {
            if (s.quality == SampleQuality::Valid) {
                ++valid;
                QVERIFY(s.voltageV && *s.voltageV > 0 && *s.voltageV <= 1000.0);
                QVERIFY(!s.raw.isEmpty());
            }
            QVERIFY(s.timestampUtc.isValid());
            QCOMPARE(s.timestampUtc.timeSpec(), Qt::UTC);
        }
        QVERIFY(valid >= 3);
        // Horloge monotone : temps écoulés croissants, ~1 intervalle d'écart.
        for (int i = 1; i < samples.size(); ++i) QVERIFY(samples[i].elapsedMs > samples[i - 1].elapsedMs);
        const auto steps = b.db->loadSteps(id);
        QCOMPARE(steps.size(), 1);
        QCOMPARE(steps[0].step, 0);
        QCOMPARE(*steps[0].voltageV, 1000.0);
    }

    void manuFail()
    {
        Bench b(quickConfig(TestMode::Manu, QStringLiteral("ACW:1000:2:FAIL")));
        b.fastTiming();
        QVERIFY(b.connect());
        b.ctl->submitObjectId(QStringLiteral("F1"));
        QVERIFY(b.ctl->startFromOperator());
        QVERIFY(b.runToEnd());
        QCOMPARE(b.ctl->verdict(), QStringLiteral("FAIL"));
        QCOMPARE(b.ctl->execStatus(), QStringLiteral("COMPLETED"));
    }

    void sameObjectTwiceGetsTwoTestIds()
    {
        Bench b(quickConfig(TestMode::Manu, QStringLiteral("ACW:1000:0.6:PASS")));
        b.fastTiming();
        QVERIFY(b.connect());
        b.ctl->submitObjectId(QStringLiteral("SAME"));
        QVERIFY(b.ctl->startFromOperator());
        QVERIFY(b.runToEnd());
        const QString first = b.ctl->testId();
        QVERIFY(!b.ctl->canStart());  // revalidation exigée
        b.ctl->submitObjectId(QStringLiteral("SAME"));
        QVERIFY(b.ctl->startFromOperator());
        QVERIFY(b.runToEnd());
        QVERIFY(b.ctl->testId() != first);
        QCOMPARE(b.db->searchTests(QStringLiteral("SAME")).size(), 2);
        // Le 2e essai a un résultat identique au 1er, mais il a été vu en cours :
        // il reste attribuable.
        QCOMPARE(b.ctl->verdict(), QStringLiteral("PASS"));
    }

    // ------------------------------------------------------------- AUTO
    void autoPassStepScan()
    {
        Bench b(quickConfig(TestMode::Auto, QStringLiteral("ACW:1000:1.2:PASS,IR:500:1.2:PASS")), TestMode::Auto, {1, 2});
        b.fastTiming();
        QVERIFY(b.connect());
        b.ctl->submitObjectId(QStringLiteral("A-001"));
        QVERIFY(b.ctl->startFromOperator());
        QVERIFY(b.runToEnd());
        QCOMPARE(b.ctl->verdict(), QStringLiteral("PASS"));
        QCOMPARE(b.ctl->execStatus(), QStringLiteral("COMPLETED"));
        const auto steps = b.db->loadSteps(b.ctl->testId());
        QCOMPARE(steps.size(), 2);
        QCOMPARE(steps[1].type, QStringLiteral("IR"));
        QCOMPARE(*steps[1].resistanceMOhm, 2000.0);
        // Les relevés portent le numéro d'étape.
        QSet<int> seen;
        for (const Sample &s : b.db->loadSamples(b.ctl->testId()))
            if (s.step && s.quality == SampleQuality::Valid) seen.insert(*s.step);
        QVERIFY(seen.contains(1));
        QVERIFY(seen.contains(2));
        const auto rec = b.db->loadTest(b.ctl->testId());
        QCOMPARE(rec->programId, QStringLiteral("003"));
        QCOMPARE(rec->expectedSteps, (QList<int>{1, 2}));
    }

    void autoFailStep2()
    {
        Bench b(quickConfig(TestMode::Auto, QStringLiteral("ACW:1000:1:PASS,ACW:1500:2:FAIL")), TestMode::Auto, {1, 2});
        b.fastTiming();
        QVERIFY(b.connect());
        b.ctl->submitObjectId(QStringLiteral("A-002"));
        QVERIFY(b.ctl->startFromOperator());
        QVERIFY(b.runToEnd());
        QCOMPARE(b.ctl->verdict(), QStringLiteral("FAIL"));
        const auto steps = b.db->loadSteps(b.ctl->testId());
        QCOMPARE(steps[0].verdict, Verdict::Pass);
        QCOMPARE(steps[1].verdict, Verdict::Fail);
    }

    void autoMeasModeReadsStepPrefix()
    {
        Bench b(quickConfig(TestMode::Auto, QStringLiteral("ACW:1000:1:PASS,DCW:1200:1:PASS")), TestMode::Auto, {1, 2});
        ProgramConfig p = b.settings->program();
        p.autoLiveQuery = QStringLiteral("MEAS");
        b.settings->setProgram(p);
        b.fastTiming();
        QVERIFY(b.connect());
        b.ctl->submitObjectId(QStringLiteral("A-003"));
        QVERIFY(b.ctl->startFromOperator());
        QVERIFY(b.runToEnd());
        QCOMPARE(b.ctl->verdict(), QStringLiteral("PASS"));
        QSet<int> seen;
        for (const Sample &s : b.db->loadSamples(b.ctl->testId()))
            if (s.step) seen.insert(*s.step);
        QVERIFY(seen.contains(2));
    }

    void autoHoldWaitsForOperator()
    {
        Bench b(quickConfig(TestMode::Auto, QStringLiteral("ACW:1000:0.8:PASS:HOLD,IR:500:0.8:PASS")), TestMode::Auto,
                {1, 2});
        b.fastTiming();
        QVERIFY(b.connect());
        b.ctl->submitObjectId(QStringLiteral("H1"));
        QVERIFY(b.ctl->startFromOperator());
        QVERIFY(b.waitPhase(Phase::Hold, 5000));
        QVERIFY(b.ctl->phaseText().contains(QLatin1String("HOLD")));
        QTest::qWait(800);
        QCOMPARE(b.ctl->phase(), Phase::Hold);           // pas d'avance automatique
        QCOMPARE(b.device->startCommandCount(), 1);      // l'application n'a rien relancé
        b.device->pressStart();                          // action de l'opérateur sur le testeur
        QVERIFY(b.runToEnd());
        QCOMPARE(b.ctl->verdict(), QStringLiteral("PASS"));
    }

    // ------------------------------------------------------------- Arrêt
    void operatorStop()
    {
        Bench b(quickConfig(TestMode::Manu, QStringLiteral("ACW:1000:20:PASS")));
        b.fastTiming();
        QVERIFY(b.connect());
        b.ctl->submitObjectId(QStringLiteral("STOP1"));
        QVERIFY(b.ctl->startFromOperator());
        QVERIFY(b.waitPhase(Phase::Running, 3000));
        QTest::qWait(500);
        b.ctl->requestStop();
        QVERIFY(b.ctl->stopRequested());
        QCOMPARE(b.ctl->phaseText(), QStringLiteral("Arrêt demandé"));
        QVERIFY(b.runToEnd(5000));
        QCOMPARE(b.ctl->execStatus(), QStringLiteral("STOPPED"));
        QCOMPARE(b.ctl->verdict(), QStringLiteral("NONE"));
        QVERIFY(b.device->stopCommandCount() >= 1);
        QVERIFY(!b.device->isRunning());
    }

    void stopBeforeStartCommandSendsNothing()
    {
        Bench b(quickConfig(TestMode::Manu, QStringLiteral("ACW:1000:5:PASS")));
        b.fastTiming();
        QVERIFY(b.connect());
        b.device->setExtraDelayMs(100);  // pré-vérification lente
        b.ctl->submitObjectId(QStringLiteral("S0"));
        QVERIFY(b.ctl->startFromOperator());
        b.ctl->requestStop();
        QVERIFY(b.runToEnd(5000));
        QCOMPARE(b.device->startCommandCount(), 0);
        QCOMPARE(b.ctl->execStatus(), QStringLiteral("STOPPED"));
    }

    // --------------------------------------------------- Relevés manquants
    void missingSamplesWhenTesterSlow()
    {
        Bench b(quickConfig(TestMode::Manu, QStringLiteral("ACW:1000:4:PASS")));
        b.fastTiming(200, 150, 400);
        QVERIFY(b.connect());
        b.ctl->submitObjectId(QStringLiteral("SLOW"));
        QVERIFY(b.ctl->startFromOperator());
        QVERIFY(b.waitPhase(Phase::Running, 3000));
        QTest::qWait(400);
        b.device->setExtraDelayMs(260);   // au-delà du délai de relevé
        QTest::qWait(1200);
        b.device->setExtraDelayMs(0);
        QVERIFY(b.runToEnd());
        const auto samples = b.db->loadSamples(b.ctl->testId());
        int missing = 0;
        for (const Sample &s : samples) {
            if (s.quality == SampleQuality::Timeout || s.quality == SampleQuality::Skipped) {
                ++missing;
                QVERIFY(!s.voltageV);  // jamais de valeur réutilisée
            }
        }
        QVERIFY(missing >= 2);
        QVERIFY(b.ctl->missingSamples() >= 2);
        // Pas d'accumulation : au plus une requête MEAS? par intervalle.
        const int measCount = countCommand(*b.device, QStringLiteral("MEAS?"));
        QVERIFY2(measCount <= samples.size() + 2, qPrintable(QStringLiteral("%1 MEAS? pour %2 points").arg(measCount).arg(samples.size())));
        QCOMPARE(b.ctl->verdict(), QStringLiteral("PASS"));
    }

    // --------------------------------------------------- Perte de liaison
    void linkLossShowsUnknownAndNeverRestarts()
    {
        Bench b(quickConfig(TestMode::Manu, QStringLiteral("ACW:1000:4:PASS")));
        b.fastTiming(200, 150, 300);
        b.link->setLossThreshold(3);
        QVERIFY(b.connect());
        b.ctl->submitObjectId(QStringLiteral("LOSS"));
        QVERIFY(b.ctl->startFromOperator());
        QVERIFY(b.waitPhase(Phase::Running, 3000));
        b.device->setMuted(true);
        QVERIFY(b.waitPhase(Phase::Unknown, 5000));
        QVERIFY(b.ctl->testerStateUnknown());
        QVERIFY(b.ctl->phaseText().contains(QLatin1String("STOP physique")));
        b.ctl->requestStop();   // demandé pendant la perte : sera envoyé au retour
        QVERIFY(b.ctl->stopRequested());
        b.device->setMuted(false);
        QVERIFY(b.runToEnd(8000));
        QCOMPARE(b.device->startCommandCount(), 1);  // jamais relancé
        QCOMPARE(b.ctl->execStatus(), QStringLiteral("STOPPED"));
    }

    void linkLossRecoversAndCompletes()
    {
        Bench b(quickConfig(TestMode::Manu, QStringLiteral("ACW:1000:3:PASS")));
        b.fastTiming(200, 150, 300);
        QVERIFY(b.connect());
        b.ctl->submitObjectId(QStringLiteral("LOSS2"));
        QVERIFY(b.ctl->startFromOperator());
        QVERIFY(b.waitPhase(Phase::Running, 3000));
        b.device->setMuted(true);
        QVERIFY(b.waitPhase(Phase::Unknown, 5000));
        b.device->setMuted(false);
        QVERIFY(b.runToEnd(8000));
        QCOMPARE(b.device->startCommandCount(), 1);
        QCOMPARE(b.ctl->verdict(), QStringLiteral("PASS"));
    }

    void unpluggedAdapterThenOperatorCloses()
    {
        Bench b(quickConfig(TestMode::Manu, QStringLiteral("ACW:1000:20:PASS")));
        b.fastTiming();
        QVERIFY(b.connect());
        b.ctl->submitObjectId(QStringLiteral("USB-OUT"));
        QVERIFY(b.ctl->startFromOperator());
        QVERIFY(b.waitPhase(Phase::Running, 3000));
        b.nextOpenError = Transport::Error::NotFound;   // l'adaptateur ne revient pas
        b.transport->unplug();
        QVERIFY(b.waitPhase(Phase::Unknown, 3000));
        QVERIFY(b.ctl->canCloseUnknown());
        b.device->pressStop();                          // STOP physique
        b.ctl->closeUnknownTest();
        QCOMPARE(b.ctl->phase(), Phase::Finished);
        QCOMPARE(b.ctl->execStatus(), QStringLiteral("ABORTED"));
        QCOMPARE(b.ctl->verdict(), QStringLiteral("NONE"));
        QCOMPARE(b.device->startCommandCount(), 1);
        const auto samples = b.db->loadSamples(b.ctl->testId());
        QVERIFY(!samples.isEmpty());
    }

    void startTimeoutVerifiesStateBeforeAnything()
    {
        Bench b(quickConfig(TestMode::Manu, QStringLiteral("ACW:1000:3:PASS")));
        b.fastTiming(200, 150, 300);
        QVERIFY(b.connect());
        b.device->setMuteAfterStartMs(900);   // pas de réponse juste après le démarrage
        b.ctl->submitObjectId(QStringLiteral("TO"));
        QVERIFY(b.ctl->startFromOperator());
        QVERIFY(QTest::qWaitFor([&] { return b.ctl->phase() == Phase::Verifying || b.ctl->phase() == Phase::Unknown; }, 3000));
        QVERIFY(b.runToEnd(8000));
        QCOMPARE(b.device->startCommandCount(), 1);
        QCOMPARE(b.ctl->verdict(), QStringLiteral("PASS"));
    }

    // ------------------------------------------- Résultats d'un autre essai
    void startIgnoredGivesNoVerdictFromOldResult()
    {
        auto cfg = quickConfig(TestMode::Manu, QStringLiteral("ACW:1000:0.6:PASS"));
        cfg.clearResultsOnStart = false;
        Bench b(cfg);
        b.fastTiming();
        QVERIFY(b.connect());
        b.device->pressStart();                          // essai précédent, hors application
        QVERIFY(QTest::qWaitFor([&] { return !b.device->isRunning(); }, 3000));
        b.device->setIgnoreStart(true);                  // le testeur ne démarre pas
        b.ctl->submitObjectId(QStringLiteral("OLD"));
        QVERIFY(b.ctl->startFromOperator());
        QVERIFY(b.runToEnd(8000));
        QCOMPARE(b.ctl->execStatus(), QStringLiteral("NOT_STARTED"));
        QCOMPARE(b.ctl->verdict(), QStringLiteral("NONE"));  // l'ancien PASS n'est pas repris
    }

    void testerBusyRefusesStart()
    {
        Bench b(quickConfig(TestMode::Manu, QStringLiteral("ACW:1000:5:PASS")));
        b.fastTiming();
        QVERIFY(b.connect());
        b.device->pressStart();                          // essai lancé à la main sur le testeur
        b.ctl->submitObjectId(QStringLiteral("BUSY"));
        QVERIFY(b.ctl->startFromOperator());
        QVERIFY(b.runToEnd(5000));
        QCOMPARE(b.device->startCommandCount(), 0);
        QCOMPARE(b.ctl->execStatus(), QStringLiteral("NOT_STARTED"));
    }

    // ------------------------------------------------ Coupure de courant
    void powerCutKeepsSamplesAndMarksInterrupted()
    {
        auto b = std::make_unique<Bench>(quickConfig(TestMode::Manu, QStringLiteral("ACW:1000:20:PASS")));
        b->fastTiming();
        QVERIFY(b->connect());
        b->ctl->submitObjectId(QStringLiteral("CUT"));
        QVERIFY(b->ctl->startFromOperator());
        QVERIFY(b->waitPhase(Phase::Running, 3000));
        QTest::qWait(800);
        const QString id = b->ctl->testId();
        const QString dbPath = b->db->path();
        // Arrêt brutal : aucun code de finalisation n'est exécuté.
        b->ctl.reset();
        b->db->close();

        Database db;
        QVERIFY(db.open(dbPath));
        QCOMPARE(db.recoverInterrupted(), 1);
        QCOMPARE(db.loadTest(id)->status, ExecStatus::Interrupted);
        QVERIFY(db.loadSamples(id).size() >= 2);
        QCOMPARE(db.countSync(SyncState::Pending), 1);
        db.close();
        b.reset();
    }
};

QTEST_GUILESS_MAIN(TstSession)
#include "tst_session.moc"
