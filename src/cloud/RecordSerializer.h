#pragma once

#include "core/Types.h"

#include <QJsonObject>

namespace gpt {

// Construit le dossier JSON d'un essai. Le format suit l'exemple du cahier
// des charges ; il sera ajusté au contrat de l'API lorsqu'il sera disponible.
class RecordSerializer
{
public:
    static constexpr int kSchemaVersion = 1;
    static QJsonObject toJson(const TestRecord &rec, const QList<StepResult> &steps, const QList<Sample> &samples);
};

}  // namespace gpt
