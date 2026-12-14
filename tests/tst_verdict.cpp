// Règles de verdict et de statut, indépendantes du port.
#include "test/VerdictEvaluator.h"

#include <QTest>

using namespace gpt;

static StepResult res(int step, Verdict v, bool attributable = true)
{
    StepResult r;
    r.step = step;
    r.verdict = v;
    r.attributable = attributable;
    r.judgement = v == Verdict::Pass ? Judgement::Pass : v == Verdict::Fail ? Judgement::Fail : Judgement::Unknown;
    return r;
}

class TstVerdict : public QObject
{
    Q_OBJECT
private slots:
    void manuPass()
    {
        const auto e = VerdictEvaluator::evaluate(TestMode::Manu, {}, {{0, res(0, Verdict::Pass)}},
                                                  EndReason::TesterFinished, true);
        QCOMPARE(e.verdict, Verdict::Pass);
        QCOMPARE(e.status, ExecStatus::Completed);
    }
    void manuFail()
    {
        const auto e = VerdictEvaluator::evaluate(TestMode::Manu, {}, {{0, res(0, Verdict::Fail)}},
                                                  EndReason::TesterFinished, true);
        QCOMPARE(e.verdict, Verdict::Fail);
    }
    void autoAllPass()
    {
        const auto e = VerdictEvaluator::evaluate(TestMode::Auto, {1, 2},
                                                  {{1, res(1, Verdict::Pass)}, {2, res(2, Verdict::Pass)}},
                                                  EndReason::TesterFinished, true);
        QCOMPARE(e.verdict, Verdict::Pass);
        QCOMPARE(e.status, ExecStatus::Completed);
    }
    void autoMissingStepIsNotPass()
    {
        const auto e = VerdictEvaluator::evaluate(TestMode::Auto, {1, 2}, {{1, res(1, Verdict::Pass)}},
                                                  EndReason::TesterFinished, true);
        QCOMPARE(e.verdict, Verdict::None);
        QCOMPARE(e.status, ExecStatus::Incomplete);
        QVERIFY(e.note.contains(QLatin1String("2")));
    }
    void autoFailOnAnyStep()
    {
        // Après un FAIL à l'étape 1, l'étape 2 n'est pas exécutée : essai terminé, FAIL.
        const auto e = VerdictEvaluator::evaluate(TestMode::Auto, {1, 2}, {{1, res(1, Verdict::Fail)}},
                                                  EndReason::TesterFinished, true);
        QCOMPARE(e.verdict, Verdict::Fail);
        QCOMPARE(e.status, ExecStatus::Completed);
    }
    void staleResultIgnored()
    {
        const auto e = VerdictEvaluator::evaluate(TestMode::Auto, {1}, {{1, res(1, Verdict::None, false)}},
                                                  EndReason::TesterFinished, true);
        QCOMPARE(e.verdict, Verdict::None);
    }
    void notObservedMeansNoVerdict()
    {
        const auto e = VerdictEvaluator::evaluate(TestMode::Manu, {}, {{0, res(0, Verdict::Pass)}},
                                                  EndReason::TesterFinished, false);
        QCOMPARE(e.verdict, Verdict::None);
        QCOMPARE(e.status, ExecStatus::NotStarted);
    }
    void stoppedKeepsConfirmedFail()
    {
        const auto e = VerdictEvaluator::evaluate(TestMode::Auto, {1, 2}, {{1, res(1, Verdict::Fail)}},
                                                  EndReason::OperatorStop, true);
        QCOMPARE(e.status, ExecStatus::Stopped);
        QCOMPARE(e.verdict, Verdict::Fail);
        const auto e2 = VerdictEvaluator::evaluate(TestMode::Auto, {1, 2}, {{1, res(1, Verdict::Pass)}},
                                                   EndReason::OperatorStop, true);
        QCOMPARE(e2.status, ExecStatus::Stopped);
        QCOMPARE(e2.verdict, Verdict::None);
    }
    void linkLostAborted()
    {
        const auto e = VerdictEvaluator::evaluate(TestMode::Manu, {}, {}, EndReason::LinkLostClosed, true);
        QCOMPARE(e.status, ExecStatus::Aborted);
        QCOMPARE(e.verdict, Verdict::None);
    }
    void attributability()
    {
        MeasReading after;
        after.valid = true;
        after.judgement = Judgement::Pass;
        after.raw = "ACW, PASS, 1.000kV";
        // Identique au résultat précédent, jamais vu en cours : non attribuable.
        QVERIFY(!VerdictEvaluator::isAttributable(after, "ACW, PASS, 1.000kV", Judgement::Pass, false, false));
        // Identique mais l'étape a été vue en cours pendant l'essai.
        QVERIFY(VerdictEvaluator::isAttributable(after, "ACW, PASS, 1.000kV", Judgement::Pass, true, false));
        // Différent du résultat précédent.
        QVERIFY(VerdictEvaluator::isAttributable(after, "ACW, FAIL, 1.000kV", Judgement::Fail, false, false));
        // Le testeur avait effacé les résultats (----).
        QVERIFY(VerdictEvaluator::isAttributable(after, "ACW, ----", Judgement::Unknown, false, false));
        // Banc : effacement au démarrage confirmé.
        QVERIFY(VerdictEvaluator::isAttributable(after, "ACW, PASS, 1.000kV", Judgement::Pass, false, true));
        after.judgement = Judgement::InProgress;
        QVERIFY(!VerdictEvaluator::isAttributable(after, {}, Judgement::Unknown, true, true));
    }
};

QTEST_GUILESS_MAIN(TstVerdict)
#include "tst_verdict.moc"
