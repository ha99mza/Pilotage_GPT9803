#include "cloud/RecordSerializer.h"

#include <QJsonArray>

namespace gpt {

namespace {
QJsonValue num(const std::optional<double> &v) { return v ? QJsonValue(*v) : QJsonValue(QJsonValue::Null); }
QJsonValue str(const QString &s) { return s.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(s); }
// Horodatage à la seconde ou à la milliseconde, toujours en UTC avec « Z ».
QJsonValue ts(const QDateTime &dt) { return dt.isValid() ? QJsonValue(isoUtc(dt)) : QJsonValue(QJsonValue::Null); }
}  // namespace

QJsonObject RecordSerializer::toJson(const TestRecord &rec, const QList<StepResult> &steps, const QList<Sample> &samples)
{
    QJsonObject o;
    o.insert(QStringLiteral("schemaVersion"), kSchemaVersion);
    o.insert(QStringLiteral("testId"), rec.testId);
    o.insert(QStringLiteral("objectId"), rec.objectId);  // chaîne : zéros initiaux conservés
    o.insert(QStringLiteral("testerModel"), str(rec.testerModel));
    o.insert(QStringLiteral("testerSerial"), str(rec.testerSerial));
    o.insert(QStringLiteral("testerFirmware"), str(rec.testerFirmware));
    o.insert(QStringLiteral("connectionMode"), codeOf(rec.connectionMode));
    o.insert(QStringLiteral("mode"), codeOf(rec.mode));
    o.insert(QStringLiteral("programId"), str(rec.programId));
    o.insert(QStringLiteral("programSource"), str(rec.programSource));
    QJsonArray expected;
    for (int s : rec.expectedSteps) expected.append(s);
    o.insert(QStringLiteral("expectedSteps"), expected);
    o.insert(QStringLiteral("startedAt"), ts(rec.startedAt));
    o.insert(QStringLiteral("finishedAt"), ts(rec.finishedAt));
    o.insert(QStringLiteral("status"), codeOf(rec.status));
    o.insert(QStringLiteral("verdict"), rec.verdict == Verdict::None ? QJsonValue(QJsonValue::Null)
                                                                    : QJsonValue(codeOf(rec.verdict)));
    o.insert(QStringLiteral("runConfirmed"), rec.runObserved);
    o.insert(QStringLiteral("note"), str(rec.note));

    QJsonArray stepArr;
    for (const StepResult &s : steps) {
        QJsonObject so;
        // En MANU, le résultat unique n'a pas de numéro d'étape.
        so.insert(QStringLiteral("step"), s.step > 0 ? QJsonValue(s.step) : QJsonValue(QJsonValue::Null));
        so.insert(QStringLiteral("type"), str(s.type));
        so.insert(QStringLiteral("verdict"), s.verdict == Verdict::None ? QJsonValue(QJsonValue::Null)
                                                                       : QJsonValue(codeOf(s.verdict)));
        so.insert(QStringLiteral("attributable"), s.attributable);
        so.insert(QStringLiteral("finalVoltageV"), num(s.voltageV));
        so.insert(QStringLiteral("currentMilliA"), num(s.currentMilliA));
        so.insert(QStringLiteral("resistanceMOhm"), num(s.resistanceMOhm));
        so.insert(QStringLiteral("testTimeS"), num(s.testTimeS));
        so.insert(QStringLiteral("raw"), str(QString::fromLatin1(s.raw)));
        stepArr.append(so);
    }
    o.insert(QStringLiteral("steps"), stepArr);

    QJsonArray sampleArr;
    for (const Sample &s : samples) {
        QJsonObject so;
        so.insert(QStringLiteral("elapsedMs"), static_cast<qint64>(s.elapsedMs));
        so.insert(QStringLiteral("timestamp"), ts(s.timestampUtc));
        so.insert(QStringLiteral("step"), s.step ? QJsonValue(*s.step) : QJsonValue(QJsonValue::Null));
        so.insert(QStringLiteral("voltageV"), num(s.voltageV));
        if (s.setpointV) so.insert(QStringLiteral("setpointV"), *s.setpointV);
        if (s.finalVoltageV) so.insert(QStringLiteral("finalVoltageV"), *s.finalVoltageV);
        if (s.currentMilliA) so.insert(QStringLiteral("currentMilliA"), *s.currentMilliA);
        if (s.resistanceMOhm) so.insert(QStringLiteral("resistanceMOhm"), *s.resistanceMOhm);
        so.insert(QStringLiteral("quality"), codeOf(s.quality));
        sampleArr.append(so);
    }
    o.insert(QStringLiteral("samples"), sampleArr);
    return o;
}

}  // namespace gpt
