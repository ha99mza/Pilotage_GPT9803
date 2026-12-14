#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QVariantMap>

#include <optional>

namespace gpt {

// Mode de programme sélectionné sur le GPT-9803.
enum class TestMode { Manu, Auto };
QString codeOf(TestMode m);
TestMode testModeFromString(const QString &s);

// Liaison physique entre le PC et le testeur.
enum class ConnectionMode { Usb, Rs232 };
QString codeOf(ConnectionMode m);
ConnectionMode connectionModeFromString(const QString &s);

// Jugement contenu dans une réponse MEAS? / MEAS<n>?.
enum class Judgement { Pass, Fail, InProgress, Hold, Stopped, Unknown };
QString codeOf(Judgement j);
inline bool isFinal(Judgement j) { return j == Judgement::Pass || j == Judgement::Fail; }

// État d'exécution renvoyé par FUNC:TEST?.
enum class RunState { Running, Hold, Idle, Unknown };
QString codeOf(RunState s);

// Qualité d'un relevé périodique.
enum class SampleQuality {
    Valid,        // tension mesurée pendant l'exécution
    Unavailable,  // réponse reçue mais sans tension mesurée exploitable
    Final,        // la réponse contient une valeur finale (verdict), pas une mesure en cours
    Stale,        // réponse identique au résultat antérieur au démarrage
    Timeout,      // pas de réponse dans le délai
    Skipped,      // relevé non envoyé : la requête précédente est encore en cours
    Invalid,      // réponse illisible
    Disconnected  // port fermé
};
QString codeOf(SampleQuality q);
SampleQuality sampleQualityFromString(const QString &s);

// Statut d'exécution de l'essai (distinct du verdict).
enum class ExecStatus { Starting, Running, Stopping, Completed, Stopped, Aborted, Incomplete, Interrupted, NotStarted };
QString codeOf(ExecStatus s);
ExecStatus execStatusFromString(const QString &s);
QString frenchLabel(ExecStatus s);

enum class Verdict { None, Pass, Fail };
QString codeOf(Verdict v);
Verdict verdictFromString(const QString &s);

enum class SyncState { NotQueued, Pending, Sent, Error };
QString codeOf(SyncState s);
SyncState syncStateFromString(const QString &s);
QString frenchLabel(SyncState s);

struct IdnInfo {
    QString manufacturer;
    QString model;
    QString serial;
    QString firmware;
    QByteArray raw;
};

// Une réponse MEAS décodée. Les valeurs absentes restent vides.
struct MeasReading {
    bool valid = false;
    std::optional<int> step;            // numéro d'étape si la réponse le contient
    QString type;                       // ACW, DCW, IR...
    Judgement judgement = Judgement::Unknown;
    QString judgementText;
    std::optional<double> voltageV;
    std::optional<double> currentMilliA;
    std::optional<double> resistanceMOhm;
    bool resistanceOverRange = false;
    std::optional<double> testTimeS;
    QByteArray raw;
};

struct Sample {
    int seq = 0;
    qint64 elapsedMs = 0;
    QDateTime timestampUtc;
    std::optional<int> step;
    std::optional<double> voltageV;       // tension mesurée uniquement
    std::optional<double> setpointV;      // consigne, si identifiée comme telle
    std::optional<double> finalVoltageV;  // valeur affichée avec un verdict final
    std::optional<double> currentMilliA;
    std::optional<double> resistanceMOhm;
    SampleQuality quality = SampleQuality::Unavailable;
    QByteArray raw;
};

struct StepResult {
    int step = 0;  // 0 = résultat du mode MANU
    QString type;
    Verdict verdict = Verdict::None;
    Judgement judgement = Judgement::Unknown;
    bool attributable = false;  // résultat prouvé comme appartenant à l'essai courant
    QString note;
    std::optional<double> voltageV;
    std::optional<double> currentMilliA;
    std::optional<double> resistanceMOhm;
    std::optional<double> testTimeS;
    QByteArray raw;
};

struct TestRecord {
    QString testId;
    QString objectId;
    QString testerModel;
    QString testerSerial;
    QString testerFirmware;
    ConnectionMode connectionMode = ConnectionMode::Usb;
    QString portName;
    int baudRate = 0;
    TestMode mode = TestMode::Manu;
    QString programId;
    QString programSource;
    QList<int> expectedSteps;
    QDateTime startedAt;
    QDateTime finishedAt;
    ExecStatus status = ExecStatus::Starting;
    Verdict verdict = Verdict::None;
    bool runObserved = false;
    QString note;
    SyncState syncState = SyncState::NotQueued;
};

QString isoUtc(const QDateTime &dt);
QVariant toVariant(const std::optional<double> &v);
QVariantMap toVariant(const StepResult &s);
QVariantMap toVariant(const Sample &s);
QString stepLabel(int step);
QString formatSteps(const QList<int> &steps);
QList<int> parseSteps(const QString &text, bool *ok = nullptr);

}  // namespace gpt
