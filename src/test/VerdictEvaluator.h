#pragma once

#include "core/Types.h"

#include <QMap>

namespace gpt {

enum class EndReason {
    TesterFinished,   // FUNC:TEST? indique la fin de l'exécution
    OperatorStop,     // arrêt confirmé après FUNC:TEST OFF
    LinkLostClosed,   // liaison perdue, essai clos par l'opérateur
    StartFailed       // le testeur n'a pas démarré
};

struct Evaluation {
    ExecStatus status = ExecStatus::Incomplete;
    Verdict verdict = Verdict::None;
    QString note;
};

// Règles de verdict, indépendantes du port série :
//  - aucun verdict si l'exécution n'a pas été confirmée par le testeur ;
//  - seuls les résultats attribuables à l'essai courant sont pris en compte ;
//  - FAIL si une étape a un FAIL confirmé ;
//  - PASS si toutes les étapes attendues ont un PASS confirmé ;
//  - sinon aucun verdict.
// Le statut d'exécution est calculé séparément du verdict.
class VerdictEvaluator
{
public:
    static Evaluation evaluate(TestMode mode, const QList<int> &expectedSteps, const QMap<int, StepResult> &results,
                               EndReason reason, bool runObserved);

    // Résultat considéré comme appartenant à l'essai courant.
    static bool isAttributable(const MeasReading &after, const QByteArray &baselineRaw, Judgement baselineJudgement,
                               bool observedDuringRun, bool acceptIdenticalResults);
};

}  // namespace gpt
