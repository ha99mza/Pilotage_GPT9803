#include "test/VerdictEvaluator.h"

#include <QCoreApplication>

namespace gpt {

static QString trv(const char *s) { return QCoreApplication::translate("VerdictEvaluator", s); }

bool VerdictEvaluator::isAttributable(const MeasReading &after, const QByteArray &baselineRaw,
                                      Judgement baselineJudgement, bool observedDuringRun, bool acceptIdenticalResults)
{
    if (!after.valid || !isFinal(after.judgement)) return false;
    if (observedDuringRun) return true;              // étape vue en cours pendant cet essai
    if (baselineRaw.isEmpty()) return true;          // aucun résultat antérieur
    if (!isFinal(baselineJudgement)) return true;    // le testeur avait effacé le résultat
    if (after.raw.trimmed() != baselineRaw.trimmed()) return true;  // résultat nouveau
    // Identique au résultat lu avant le démarrage : impossible de prouver qu'il
    // vient de cet essai, sauf si le banc a confirmé que le testeur efface ses
    // résultats au lancement.
    return acceptIdenticalResults;
}

Evaluation VerdictEvaluator::evaluate(TestMode mode, const QList<int> &expectedStepsIn,
                                      const QMap<int, StepResult> &results, EndReason reason, bool runObserved)
{
    Evaluation ev;
    const QList<int> expected = mode == TestMode::Manu ? QList<int>{0} : expectedStepsIn;

    if (reason == EndReason::StartFailed) {
        ev.status = ExecStatus::NotStarted;
        ev.note = trv("Le testeur n'a pas confirmé le démarrage.");
        return ev;
    }

    if (!runObserved) {
        ev.status = reason == EndReason::OperatorStop ? ExecStatus::Stopped
                    : reason == EndReason::LinkLostClosed ? ExecStatus::Aborted
                                                          : ExecStatus::NotStarted;
        ev.note = trv("Exécution non confirmée par le testeur : aucun résultat n'est attribué à cet essai.");
        return ev;
    }

    bool anyFail = false;
    bool allPass = !expected.isEmpty();
    int finals = 0;
    for (auto it = results.cbegin(); it != results.cend(); ++it) {
        const StepResult &r = it.value();
        if (!r.attributable) continue;
        if (r.verdict == Verdict::Fail) anyFail = true;
    }
    for (int step : expected) {
        const auto it = results.constFind(step);
        const bool attributable = it != results.cend() && it->attributable;
        if (attributable && it->verdict != Verdict::None) ++finals;
        if (!attributable || it->verdict != Verdict::Pass) allPass = false;
    }

    if (anyFail) ev.verdict = Verdict::Fail;
    else if (allPass) ev.verdict = Verdict::Pass;

    switch (reason) {
    case EndReason::OperatorStop:
        ev.status = ExecStatus::Stopped;
        break;
    case EndReason::LinkLostClosed:
        ev.status = ExecStatus::Aborted;
        break;
    case EndReason::TesterFinished:
        // Après un FAIL, le GPT-9803 n'exécute pas les étapes suivantes :
        // l'essai est terminé même si elles n'ont pas de résultat.
        ev.status = (finals == expected.size() || anyFail) ? ExecStatus::Completed : ExecStatus::Incomplete;
        break;
    case EndReason::StartFailed:
        break;
    }

    if (ev.verdict == Verdict::None) {
        QStringList missing;
        for (int step : expected) {
            const auto it = results.constFind(step);
            if (it == results.cend() || !it->attributable || it->verdict == Verdict::None)
                missing << (step == 0 ? QStringLiteral("MANU") : QString::number(step));
        }
        if (!missing.isEmpty())
            ev.note = trv("Aucun résultat confirmé pour l'étape : %1").arg(missing.join(QStringLiteral(", ")));
    }
    return ev;
}

}  // namespace gpt
