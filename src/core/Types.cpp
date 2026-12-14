#include "core/Types.h"

#include <QStringList>

#include <algorithm>

namespace gpt {

QString codeOf(TestMode m) { return m == TestMode::Auto ? QStringLiteral("AUTO") : QStringLiteral("MANU"); }

TestMode testModeFromString(const QString &s)
{
    return s.trimmed().compare(QLatin1String("AUTO"), Qt::CaseInsensitive) == 0 ? TestMode::Auto : TestMode::Manu;
}

QString codeOf(ConnectionMode m) { return m == ConnectionMode::Rs232 ? QStringLiteral("RS232") : QStringLiteral("USB"); }

ConnectionMode connectionModeFromString(const QString &s)
{
    QString t = s.trimmed().toUpper();
    t.remove(QLatin1Char('-'));
    return t == QLatin1String("RS232") ? ConnectionMode::Rs232 : ConnectionMode::Usb;
}

QString codeOf(Judgement j)
{
    switch (j) {
    case Judgement::Pass: return QStringLiteral("PASS");
    case Judgement::Fail: return QStringLiteral("FAIL");
    case Judgement::InProgress: return QStringLiteral("IN_PROGRESS");
    case Judgement::Hold: return QStringLiteral("HOLD");
    case Judgement::Stopped: return QStringLiteral("STOPPED");
    case Judgement::Unknown: break;
    }
    return QStringLiteral("UNKNOWN");
}

QString codeOf(RunState s)
{
    switch (s) {
    case RunState::Running: return QStringLiteral("RUNNING");
    case RunState::Hold: return QStringLiteral("HOLD");
    case RunState::Idle: return QStringLiteral("IDLE");
    case RunState::Unknown: break;
    }
    return QStringLiteral("UNKNOWN");
}

namespace {
struct QualityName { SampleQuality q; const char *name; };
const QualityName kQualities[] = {
    {SampleQuality::Valid, "VALID"},       {SampleQuality::Unavailable, "UNAVAILABLE"},
    {SampleQuality::Final, "FINAL"},       {SampleQuality::Stale, "STALE"},
    {SampleQuality::Timeout, "TIMEOUT"},   {SampleQuality::Skipped, "SKIPPED"},
    {SampleQuality::Invalid, "INVALID"},   {SampleQuality::Disconnected, "DISCONNECTED"},
};

struct StatusName { ExecStatus s; const char *name; const char *fr; };
const StatusName kStatuses[] = {
    {ExecStatus::Starting, "STARTING", "Démarrage"},
    {ExecStatus::Running, "RUNNING", "En cours"},
    {ExecStatus::Stopping, "STOPPING", "Arrêt en cours"},
    {ExecStatus::Completed, "COMPLETED", "Terminé"},
    {ExecStatus::Stopped, "STOPPED", "Arrêté par l'opérateur"},
    {ExecStatus::Aborted, "ABORTED", "Interrompu (liaison perdue)"},
    {ExecStatus::Incomplete, "INCOMPLETE", "Incomplet"},
    {ExecStatus::Interrupted, "INTERRUPTED", "Interrompu (redémarrage)"},
    {ExecStatus::NotStarted, "NOT_STARTED", "Non démarré"},
};
}  // namespace

QString codeOf(SampleQuality q)
{
    for (const auto &e : kQualities)
        if (e.q == q) return QString::fromLatin1(e.name);
    return QStringLiteral("UNAVAILABLE");
}

SampleQuality sampleQualityFromString(const QString &s)
{
    for (const auto &e : kQualities)
        if (s == QLatin1String(e.name)) return e.q;
    return SampleQuality::Unavailable;
}

QString codeOf(ExecStatus s)
{
    for (const auto &e : kStatuses)
        if (e.s == s) return QString::fromLatin1(e.name);
    return QStringLiteral("INCOMPLETE");
}

ExecStatus execStatusFromString(const QString &s)
{
    for (const auto &e : kStatuses)
        if (s == QLatin1String(e.name)) return e.s;
    return ExecStatus::Incomplete;
}

QString frenchLabel(ExecStatus s)
{
    for (const auto &e : kStatuses)
        if (e.s == s) return QString::fromUtf8(e.fr);
    return QString();
}

QString codeOf(Verdict v)
{
    switch (v) {
    case Verdict::Pass: return QStringLiteral("PASS");
    case Verdict::Fail: return QStringLiteral("FAIL");
    case Verdict::None: break;
    }
    return QStringLiteral("NONE");
}

Verdict verdictFromString(const QString &s)
{
    if (s == QLatin1String("PASS")) return Verdict::Pass;
    if (s == QLatin1String("FAIL")) return Verdict::Fail;
    return Verdict::None;
}

QString codeOf(SyncState s)
{
    switch (s) {
    case SyncState::Pending: return QStringLiteral("PENDING");
    case SyncState::Sent: return QStringLiteral("SENT");
    case SyncState::Error: return QStringLiteral("ERROR");
    case SyncState::NotQueued: break;
    }
    return QStringLiteral("NOT_QUEUED");
}

SyncState syncStateFromString(const QString &s)
{
    if (s == QLatin1String("PENDING")) return SyncState::Pending;
    if (s == QLatin1String("SENT")) return SyncState::Sent;
    if (s == QLatin1String("ERROR")) return SyncState::Error;
    return SyncState::NotQueued;
}

QString frenchLabel(SyncState s)
{
    switch (s) {
    case SyncState::Pending: return QStringLiteral("En attente");
    case SyncState::Sent: return QStringLiteral("Envoyé");
    case SyncState::Error: return QStringLiteral("Erreur d'envoi");
    case SyncState::NotQueued: break;
    }
    return QStringLiteral("Non transmis");
}

QString isoUtc(const QDateTime &dt)
{
    if (!dt.isValid()) return QString();
    return dt.toUTC().toString(Qt::ISODateWithMs);
}

QVariant toVariant(const std::optional<double> &v) { return v ? QVariant(*v) : QVariant(); }

QString stepLabel(int step) { return step <= 0 ? QStringLiteral("MANU") : QStringLiteral("Étape %1").arg(step); }

QVariantMap toVariant(const StepResult &s)
{
    return QVariantMap{
        {QStringLiteral("step"), s.step},
        {QStringLiteral("stepLabel"), stepLabel(s.step)},
        {QStringLiteral("type"), s.type},
        {QStringLiteral("verdict"), codeOf(s.verdict)},
        {QStringLiteral("judgement"), codeOf(s.judgement)},
        {QStringLiteral("attributable"), s.attributable},
        {QStringLiteral("note"), s.note},
        {QStringLiteral("voltageV"), toVariant(s.voltageV)},
        {QStringLiteral("currentMilliA"), toVariant(s.currentMilliA)},
        {QStringLiteral("resistanceMOhm"), toVariant(s.resistanceMOhm)},
        {QStringLiteral("testTimeS"), toVariant(s.testTimeS)},
        {QStringLiteral("raw"), QString::fromLatin1(s.raw)},
    };
}

QVariantMap toVariant(const Sample &s)
{
    return QVariantMap{
        {QStringLiteral("seq"), s.seq},
        {QStringLiteral("t"), s.elapsedMs},
        {QStringLiteral("v"), toVariant(s.voltageV)},
        {QStringLiteral("step"), s.step ? QVariant(*s.step) : QVariant()},
        {QStringLiteral("quality"), codeOf(s.quality)},
    };
}

QString formatSteps(const QList<int> &steps)
{
    QStringList parts;
    for (int s : steps) parts << QString::number(s);
    return parts.join(QLatin1Char(','));
}

QList<int> parseSteps(const QString &text, bool *ok)
{
    QList<int> steps;
    bool good = true;
    const QStringList parts = text.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString &p : parts) {
        bool okNum = false;
        const int n = p.trimmed().toInt(&okNum);
        if (!okNum || n < 1 || n > 100) {
            good = false;
            continue;
        }
        if (!steps.contains(n)) steps << n;
    }
    std::sort(steps.begin(), steps.end());
    if (ok) *ok = good;
    return steps;
}

}  // namespace gpt
