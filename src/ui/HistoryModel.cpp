#include "ui/HistoryModel.h"

#include <QLocale>

namespace gpt {

static QString localTime(const QDateTime &dt)
{
    if (!dt.isValid()) return QString();
    return dt.toLocalTime().toString(QStringLiteral("dd/MM/yyyy HH:mm:ss"));
}

HistoryModel::HistoryModel(Database *db, QObject *parent) : QAbstractListModel(parent), m_db(db)
{
    m_reloadTimer.setSingleShot(true);
    m_reloadTimer.setInterval(300);
    connect(&m_reloadTimer, &QTimer::timeout, this, &HistoryModel::reload);
    connect(m_db, &Database::testsChanged, &m_reloadTimer, qOverload<>(&QTimer::start));
    connect(m_db, &Database::syncChanged, &m_reloadTimer, qOverload<>(&QTimer::start));
}

int HistoryModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_rows.size());
}

QVariant HistoryModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size()) return {};
    const Database::TestSummary &r = m_rows.at(index.row());
    switch (role) {
    case TestIdRole: return r.testId;
    case ObjectIdRole: return r.objectId;
    case StartedAtRole: return localTime(r.startedAt);
    case VerdictRole: return codeOf(r.verdict);
    case StatusRole: return codeOf(r.status);
    case StatusTextRole: return frenchLabel(r.status);
    case SyncStateRole: return codeOf(r.syncState);
    case SyncTextRole: return frenchLabel(r.syncState);
    case ProgramRole: return r.programId.isEmpty() ? codeOf(r.mode) : codeOf(r.mode) + QLatin1Char(' ') + r.programId;
    default: return {};
    }
}

QHash<int, QByteArray> HistoryModel::roleNames() const
{
    return {{TestIdRole, "testId"},       {ObjectIdRole, "objectId"},     {StartedAtRole, "startedAt"},
            {VerdictRole, "verdict"},     {StatusRole, "status"},         {StatusTextRole, "statusText"},
            {SyncStateRole, "syncState"}, {SyncTextRole, "syncText"},     {ProgramRole, "program"}};
}

void HistoryModel::search(const QString &objectFilter)
{
    if (m_filter != objectFilter) {
        m_filter = objectFilter;
        emit filterChanged();
    }
    reload();
}

void HistoryModel::reload()
{
    beginResetModel();
    m_rows = m_db->searchTests(m_filter);
    endResetModel();
    emit countChanged();
}

QVariantMap HistoryModel::detail(const QString &testId) const
{
    const auto rec = m_db->loadTest(testId);
    if (!rec) return {};
    QVariantList steps;
    for (const StepResult &s : m_db->loadSteps(testId)) steps << toVariant(s);
    QVariantList points;
    for (const Sample &s : m_db->loadSamples(testId)) points << toVariant(s);
    QString syncError;
    for (const auto &row : m_rows)
        if (row.testId == testId) syncError = row.syncError;
    return {
        {QStringLiteral("testId"), rec->testId},
        {QStringLiteral("objectId"), rec->objectId},
        {QStringLiteral("startedAt"), localTime(rec->startedAt)},
        {QStringLiteral("finishedAt"), localTime(rec->finishedAt)},
        {QStringLiteral("status"), codeOf(rec->status)},
        {QStringLiteral("statusText"), frenchLabel(rec->status)},
        {QStringLiteral("verdict"), codeOf(rec->verdict)},
        {QStringLiteral("mode"), codeOf(rec->mode)},
        {QStringLiteral("programId"), rec->programId},
        {QStringLiteral("connection"), codeOf(rec->connectionMode)},
        {QStringLiteral("tester"), QStringLiteral("%1 · S/N %2").arg(rec->testerModel, rec->testerSerial)},
        {QStringLiteral("note"), rec->note},
        {QStringLiteral("syncState"), codeOf(rec->syncState)},
        {QStringLiteral("syncText"), frenchLabel(rec->syncState)},
        {QStringLiteral("syncError"), syncError},
        {QStringLiteral("steps"), steps},
        {QStringLiteral("points"), points},
    };
}

}  // namespace gpt
