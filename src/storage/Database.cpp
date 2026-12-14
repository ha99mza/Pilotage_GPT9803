#include "storage/Database.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QSqlError>
#include <QSqlQuery>
#include <QStorageInfo>
#include <QUuid>
#include <QVariant>

Q_LOGGING_CATEGORY(lcDb, "gpt.db")

namespace gpt {

static constexpr int kSchemaVersion = 1;
static constexpr qint64 kMinFreeBytes = 20 * 1024 * 1024;

namespace {
QVariant opt(const std::optional<double> &v) { return v ? QVariant(*v) : QVariant(QMetaType(QMetaType::Double)); }
QVariant opt(const std::optional<int> &v) { return v ? QVariant(*v) : QVariant(QMetaType(QMetaType::Int)); }
std::optional<double> optD(const QVariant &v)
{
    if (v.isNull()) return std::nullopt;
    return v.toDouble();
}
std::optional<int> optI(const QVariant &v)
{
    if (v.isNull()) return std::nullopt;
    return v.toInt();
}
QDateTime fromIso(const QVariant &v)
{
    if (v.isNull()) return {};
    // Les dates sont stockées en ISO 8601 avec le suffixe « Z » : relues en UTC.
    return QDateTime::fromString(v.toString(), Qt::ISODateWithMs).toUTC();
}
QString nowIso() { return isoUtc(QDateTime::currentDateTimeUtc()); }
}  // namespace

Database::Database(QObject *parent)
    : QObject(parent), m_connName(QStringLiteral("gpt-db-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces)))
{
}

Database::~Database() { close(); }

bool Database::isOpen() const
{
    return QSqlDatabase::contains(m_connName) && QSqlDatabase::database(m_connName, false).isOpen();
}

bool Database::fail(const QString &what, const QString &error)
{
    m_lastError = QStringLiteral("%1 : %2").arg(what, error);
    qCWarning(lcDb) << m_lastError;
    return false;
}

bool Database::exec(const QString &sql)
{
    QSqlQuery q(QSqlDatabase::database(m_connName));
    if (!q.exec(sql)) return fail(sql.left(60), q.lastError().text());
    return true;
}

bool Database::open(const QString &path)
{
    close();
    m_path = path;
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connName);
    db.setDatabaseName(path);
    db.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=3000"));
    if (!db.open()) {
        fail(tr("Ouverture de la base"), db.lastError().text());
        setWritable(false);
        return false;
    }
    if (!exec(QStringLiteral("PRAGMA journal_mode=WAL")) || !exec(QStringLiteral("PRAGMA synchronous=FULL"))
        || !exec(QStringLiteral("PRAGMA foreign_keys=ON")) || !initSchema()) {
        setWritable(false);
        return false;
    }
    checkWritable();
    return true;
}

void Database::close()
{
    if (QSqlDatabase::contains(m_connName)) {
        {
            QSqlDatabase db = QSqlDatabase::database(m_connName, false);
            if (db.isOpen()) db.close();
        }
        QSqlDatabase::removeDatabase(m_connName);
    }
}

bool Database::initSchema()
{
    const QStringList ddl = {
        QStringLiteral("CREATE TABLE IF NOT EXISTS meta (key TEXT PRIMARY KEY, value TEXT)"),
        QStringLiteral(R"(CREATE TABLE IF NOT EXISTS tests (
            test_id TEXT PRIMARY KEY,
            object_id TEXT NOT NULL,
            tester_model TEXT, tester_serial TEXT, tester_firmware TEXT,
            connection_mode TEXT, port_name TEXT, baud_rate INTEGER,
            mode TEXT NOT NULL, program_id TEXT, program_source TEXT,
            expected_steps TEXT,
            started_at TEXT NOT NULL, finished_at TEXT,
            status TEXT NOT NULL, verdict TEXT NOT NULL DEFAULT 'NONE',
            run_observed INTEGER NOT NULL DEFAULT 0,
            note TEXT,
            updated_at TEXT))"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_tests_object ON tests(object_id, started_at)"),
        QStringLiteral(R"(CREATE TABLE IF NOT EXISTS samples (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            test_id TEXT NOT NULL REFERENCES tests(test_id),
            seq INTEGER NOT NULL, elapsed_ms INTEGER NOT NULL, timestamp TEXT NOT NULL,
            step INTEGER, voltage_v REAL, setpoint_v REAL, final_voltage_v REAL,
            current_ma REAL, resistance_mohm REAL,
            quality TEXT NOT NULL, raw BLOB))"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_samples_test ON samples(test_id, seq)"),
        QStringLiteral(R"(CREATE TABLE IF NOT EXISTS step_results (
            test_id TEXT NOT NULL REFERENCES tests(test_id),
            step INTEGER NOT NULL, type TEXT, verdict TEXT NOT NULL, judgement TEXT,
            attributable INTEGER NOT NULL, note TEXT,
            voltage_v REAL, current_ma REAL, resistance_mohm REAL, test_time_s REAL, raw BLOB,
            PRIMARY KEY (test_id, step)))"),
        QStringLiteral(R"(CREATE TABLE IF NOT EXISTS traffic (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            test_id TEXT, ts TEXT NOT NULL, direction TEXT NOT NULL, data BLOB))"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_traffic_test ON traffic(test_id)"),
        QStringLiteral(R"(CREATE TABLE IF NOT EXISTS sync_queue (
            test_id TEXT PRIMARY KEY REFERENCES tests(test_id),
            state TEXT NOT NULL, attempts INTEGER NOT NULL DEFAULT 0,
            next_attempt_ms INTEGER, last_error TEXT, last_http_status INTEGER,
            enqueued_at TEXT NOT NULL, sent_at TEXT))"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_sync_due ON sync_queue(state, next_attempt_ms)"),
    };
    for (const QString &s : ddl)
        if (!exec(s)) return false;
    QSqlQuery q(QSqlDatabase::database(m_connName));
    q.prepare(QStringLiteral("INSERT OR IGNORE INTO meta(key, value) VALUES ('schema_version', ?)"));
    q.addBindValue(kSchemaVersion);
    if (!q.exec()) return fail(QStringLiteral("meta"), q.lastError().text());
    return true;
}

void Database::setWritable(bool w)
{
    if (m_writable == w) return;
    m_writable = w;
    emit writableChanged(w);
}

bool Database::checkWritable()
{
    if (!isOpen()) {
        setWritable(false);
        return false;
    }
    const QStorageInfo storage(QFileInfo(m_path).absolutePath());
    if (storage.isValid() && storage.isReady() && (storage.isReadOnly() || storage.bytesAvailable() < kMinFreeBytes)) {
        m_lastError = tr("Espace disque insuffisant ou support en lecture seule.");
        setWritable(false);
        return false;
    }
    QSqlQuery q(QSqlDatabase::database(m_connName));
    q.prepare(QStringLiteral("INSERT OR REPLACE INTO meta(key, value) VALUES ('last_write_check', ?)"));
    q.addBindValue(nowIso());
    const bool ok = q.exec();
    if (!ok) fail(tr("Écriture locale"), q.lastError().text());
    setWritable(ok);
    return ok;
}

int Database::recoverInterrupted()
{
    QSqlDatabase db = QSqlDatabase::database(m_connName);
    if (!db.transaction()) return 0;
    QSqlQuery sel(db);
    sel.prepare(QStringLiteral("SELECT test_id FROM tests WHERE status IN ('STARTING','RUNNING','STOPPING')"));
    QStringList ids;
    if (sel.exec())
        while (sel.next()) ids << sel.value(0).toString();
    bool ok = true;
    for (const QString &id : ids) {
        QSqlQuery u(db);
        u.prepare(QStringLiteral("UPDATE tests SET status='INTERRUPTED', verdict='NONE', "
                                 "note=COALESCE(note || ' ', '') || ?, updated_at=? WHERE test_id=?"));
        u.addBindValue(tr("Application arrêtée pendant l'essai (coupure ou redémarrage) : relevés conservés."));
        u.addBindValue(nowIso());
        u.addBindValue(id);
        QSqlQuery s(db);
        s.prepare(QStringLiteral("INSERT OR IGNORE INTO sync_queue(test_id, state, attempts, next_attempt_ms, enqueued_at) "
                                 "VALUES (?, 'PENDING', 0, 0, ?)"));
        s.addBindValue(id);
        s.addBindValue(nowIso());
        ok = ok && u.exec() && s.exec();
    }
    if (!ok || !db.commit()) {
        db.rollback();
        return 0;
    }
    if (!ids.isEmpty()) {
        qCWarning(lcDb) << ids.size() << "essai(s) interrompu(s) détecté(s) au démarrage";
        emit testsChanged();
        emit syncChanged();
    }
    return static_cast<int>(ids.size());
}

bool Database::insertTest(const TestRecord &rec)
{
    QSqlQuery q(QSqlDatabase::database(m_connName));
    q.prepare(QStringLiteral(
        "INSERT INTO tests(test_id, object_id, tester_model, tester_serial, tester_firmware, connection_mode, "
        "port_name, baud_rate, mode, program_id, program_source, expected_steps, started_at, status, verdict, "
        "run_observed, note, updated_at) VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)"));
    q.addBindValue(rec.testId);
    q.addBindValue(rec.objectId);
    q.addBindValue(rec.testerModel);
    q.addBindValue(rec.testerSerial);
    q.addBindValue(rec.testerFirmware);
    q.addBindValue(codeOf(rec.connectionMode));
    q.addBindValue(rec.portName);
    q.addBindValue(rec.baudRate);
    q.addBindValue(codeOf(rec.mode));
    q.addBindValue(rec.programId);
    q.addBindValue(rec.programSource);
    q.addBindValue(formatSteps(rec.expectedSteps));
    q.addBindValue(isoUtc(rec.startedAt));
    q.addBindValue(codeOf(rec.status));
    q.addBindValue(codeOf(rec.verdict));
    q.addBindValue(rec.runObserved ? 1 : 0);
    q.addBindValue(rec.note);
    q.addBindValue(nowIso());
    if (!q.exec()) {
        setWritable(false);
        return fail(tr("Enregistrement de l'essai"), q.lastError().text());
    }
    emit testsChanged();
    return true;
}

bool Database::updateRunState(const QString &testId, ExecStatus status, bool runObserved)
{
    QSqlQuery q(QSqlDatabase::database(m_connName));
    q.prepare(QStringLiteral("UPDATE tests SET status=?, run_observed=?, updated_at=? WHERE test_id=?"));
    q.addBindValue(codeOf(status));
    q.addBindValue(runObserved ? 1 : 0);
    q.addBindValue(nowIso());
    q.addBindValue(testId);
    if (!q.exec()) return fail(tr("Mise à jour de l'essai"), q.lastError().text());
    return true;
}

bool Database::insertSample(const QString &testId, const Sample &s)
{
    QSqlQuery q(QSqlDatabase::database(m_connName));
    q.prepare(QStringLiteral(
        "INSERT INTO samples(test_id, seq, elapsed_ms, timestamp, step, voltage_v, setpoint_v, final_voltage_v, "
        "current_ma, resistance_mohm, quality, raw) VALUES (?,?,?,?,?,?,?,?,?,?,?,?)"));
    q.addBindValue(testId);
    q.addBindValue(s.seq);
    q.addBindValue(s.elapsedMs);
    q.addBindValue(isoUtc(s.timestampUtc));
    q.addBindValue(opt(s.step));
    q.addBindValue(opt(s.voltageV));
    q.addBindValue(opt(s.setpointV));
    q.addBindValue(opt(s.finalVoltageV));
    q.addBindValue(opt(s.currentMilliA));
    q.addBindValue(opt(s.resistanceMOhm));
    q.addBindValue(codeOf(s.quality));
    q.addBindValue(s.raw);
    if (!q.exec()) {
        setWritable(false);
        return fail(tr("Enregistrement d'un relevé"), q.lastError().text());
    }
    return true;
}

bool Database::logTraffic(const QString &testId, bool outgoing, const QByteArray &data)
{
    QSqlQuery q(QSqlDatabase::database(m_connName));
    q.prepare(QStringLiteral("INSERT INTO traffic(test_id, ts, direction, data) VALUES (?,?,?,?)"));
    q.addBindValue(testId.isEmpty() ? QVariant(QMetaType(QMetaType::QString)) : QVariant(testId));
    q.addBindValue(nowIso());
    q.addBindValue(outgoing ? QStringLiteral("TX") : QStringLiteral("RX"));
    q.addBindValue(data);
    return q.exec();
}

bool Database::finalizeTest(const TestRecord &rec, const QList<StepResult> &steps)
{
    QSqlDatabase db = QSqlDatabase::database(m_connName);
    if (!db.transaction()) return fail(tr("Transaction"), db.lastError().text());
    auto rollback = [&](const QString &what, const QSqlQuery &q) {
        const QString err = q.lastError().text();
        db.rollback();
        return fail(what, err);
    };

    QSqlQuery u(db);
    u.prepare(QStringLiteral("UPDATE tests SET finished_at=?, status=?, verdict=?, run_observed=?, note=?, updated_at=? "
                             "WHERE test_id=?"));
    u.addBindValue(isoUtc(rec.finishedAt));
    u.addBindValue(codeOf(rec.status));
    u.addBindValue(codeOf(rec.verdict));
    u.addBindValue(rec.runObserved ? 1 : 0);
    u.addBindValue(rec.note);
    u.addBindValue(nowIso());
    u.addBindValue(rec.testId);
    if (!u.exec() || u.numRowsAffected() != 1) return rollback(tr("Résultat final"), u);

    for (const StepResult &s : steps) {
        QSqlQuery q(db);
        q.prepare(QStringLiteral(
            "INSERT OR REPLACE INTO step_results(test_id, step, type, verdict, judgement, attributable, note, "
            "voltage_v, current_ma, resistance_mohm, test_time_s, raw) VALUES (?,?,?,?,?,?,?,?,?,?,?,?)"));
        q.addBindValue(rec.testId);
        q.addBindValue(s.step);
        q.addBindValue(s.type);
        q.addBindValue(codeOf(s.verdict));
        q.addBindValue(codeOf(s.judgement));
        q.addBindValue(s.attributable ? 1 : 0);
        q.addBindValue(s.note);
        q.addBindValue(opt(s.voltageV));
        q.addBindValue(opt(s.currentMilliA));
        q.addBindValue(opt(s.resistanceMOhm));
        q.addBindValue(opt(s.testTimeS));
        q.addBindValue(s.raw);
        if (!q.exec()) return rollback(tr("Résultat d'étape"), q);
    }

    QSqlQuery s(db);
    s.prepare(QStringLiteral("INSERT OR REPLACE INTO sync_queue(test_id, state, attempts, next_attempt_ms, enqueued_at) "
                             "VALUES (?, 'PENDING', 0, 0, ?)"));
    s.addBindValue(rec.testId);
    s.addBindValue(nowIso());
    if (!s.exec()) return rollback(tr("File d'envoi"), s);

    if (!db.commit()) {
        db.rollback();
        setWritable(false);
        return fail(tr("Validation de la transaction"), db.lastError().text());
    }
    emit testsChanged();
    emit syncChanged();
    return true;
}

std::optional<TestRecord> Database::loadTest(const QString &testId)
{
    QSqlQuery q(QSqlDatabase::database(m_connName));
    q.prepare(QStringLiteral(
        "SELECT t.test_id, object_id, tester_model, tester_serial, tester_firmware, connection_mode, port_name, "
        "baud_rate, mode, program_id, program_source, expected_steps, started_at, finished_at, status, verdict, "
        "run_observed, note, s.state FROM tests t LEFT JOIN sync_queue s ON s.test_id = t.test_id WHERE t.test_id=?"));
    q.addBindValue(testId);
    if (!q.exec() || !q.next()) return std::nullopt;
    TestRecord r;
    r.testId = q.value(0).toString();
    r.objectId = q.value(1).toString();
    r.testerModel = q.value(2).toString();
    r.testerSerial = q.value(3).toString();
    r.testerFirmware = q.value(4).toString();
    r.connectionMode = connectionModeFromString(q.value(5).toString());
    r.portName = q.value(6).toString();
    r.baudRate = q.value(7).toInt();
    r.mode = testModeFromString(q.value(8).toString());
    r.programId = q.value(9).toString();
    r.programSource = q.value(10).toString();
    r.expectedSteps = parseSteps(q.value(11).toString());
    r.startedAt = fromIso(q.value(12));
    r.finishedAt = fromIso(q.value(13));
    r.status = execStatusFromString(q.value(14).toString());
    r.verdict = verdictFromString(q.value(15).toString());
    r.runObserved = q.value(16).toInt() != 0;
    r.note = q.value(17).toString();
    r.syncState = syncStateFromString(q.value(18).toString());
    return r;
}

QList<StepResult> Database::loadSteps(const QString &testId)
{
    QList<StepResult> out;
    QSqlQuery q(QSqlDatabase::database(m_connName));
    q.prepare(QStringLiteral("SELECT step, type, verdict, judgement, attributable, note, voltage_v, current_ma, "
                             "resistance_mohm, test_time_s, raw FROM step_results WHERE test_id=? ORDER BY step"));
    q.addBindValue(testId);
    if (!q.exec()) return out;
    while (q.next()) {
        StepResult s;
        s.step = q.value(0).toInt();
        s.type = q.value(1).toString();
        s.verdict = verdictFromString(q.value(2).toString());
        const QString j = q.value(3).toString();
        s.judgement = j == QLatin1String("PASS") ? Judgement::Pass
                      : j == QLatin1String("FAIL") ? Judgement::Fail
                      : j == QLatin1String("HOLD") ? Judgement::Hold
                      : j == QLatin1String("STOPPED") ? Judgement::Stopped
                      : j == QLatin1String("IN_PROGRESS") ? Judgement::InProgress
                                                          : Judgement::Unknown;
        s.attributable = q.value(4).toInt() != 0;
        s.note = q.value(5).toString();
        s.voltageV = optD(q.value(6));
        s.currentMilliA = optD(q.value(7));
        s.resistanceMOhm = optD(q.value(8));
        s.testTimeS = optD(q.value(9));
        s.raw = q.value(10).toByteArray();
        out << s;
    }
    return out;
}

QList<Sample> Database::loadSamples(const QString &testId)
{
    QList<Sample> out;
    QSqlQuery q(QSqlDatabase::database(m_connName));
    q.setForwardOnly(true);
    q.prepare(QStringLiteral("SELECT seq, elapsed_ms, timestamp, step, voltage_v, setpoint_v, final_voltage_v, "
                             "current_ma, resistance_mohm, quality, raw FROM samples WHERE test_id=? ORDER BY seq"));
    q.addBindValue(testId);
    if (!q.exec()) return out;
    while (q.next()) {
        Sample s;
        s.seq = q.value(0).toInt();
        s.elapsedMs = q.value(1).toLongLong();
        s.timestampUtc = fromIso(q.value(2));
        s.step = optI(q.value(3));
        s.voltageV = optD(q.value(4));
        s.setpointV = optD(q.value(5));
        s.finalVoltageV = optD(q.value(6));
        s.currentMilliA = optD(q.value(7));
        s.resistanceMOhm = optD(q.value(8));
        s.quality = sampleQualityFromString(q.value(9).toString());
        s.raw = q.value(10).toByteArray();
        out << s;
    }
    return out;
}

QList<Database::TestSummary> Database::searchTests(const QString &objectFilter, int limit)
{
    QList<TestSummary> out;
    QSqlQuery q(QSqlDatabase::database(m_connName));
    const QString filter = objectFilter.trimmed();
    QString sql = QStringLiteral(
        "SELECT t.test_id, object_id, started_at, finished_at, status, verdict, mode, program_id, s.state, s.last_error "
        "FROM tests t LEFT JOIN sync_queue s ON s.test_id = t.test_id ");
    if (!filter.isEmpty()) sql += QStringLiteral("WHERE object_id LIKE ? ESCAPE '\\' ");
    sql += QStringLiteral("ORDER BY started_at DESC LIMIT ?");
    q.prepare(sql);
    if (!filter.isEmpty()) {
        QString esc = filter;
        esc.replace(QLatin1String("\\"), QLatin1String("\\\\"))
            .replace(QLatin1String("%"), QLatin1String("\\%"))
            .replace(QLatin1String("_"), QLatin1String("\\_"));
        q.addBindValue(QStringLiteral("%%1%").arg(esc));
    }
    q.addBindValue(limit);
    if (!q.exec()) {
        fail(tr("Recherche"), q.lastError().text());
        return out;
    }
    while (q.next()) {
        TestSummary s;
        s.testId = q.value(0).toString();
        s.objectId = q.value(1).toString();
        s.startedAt = fromIso(q.value(2));
        s.finishedAt = fromIso(q.value(3));
        s.status = execStatusFromString(q.value(4).toString());
        s.verdict = verdictFromString(q.value(5).toString());
        s.mode = testModeFromString(q.value(6).toString());
        s.programId = q.value(7).toString();
        s.syncState = syncStateFromString(q.value(8).toString());
        s.syncError = q.value(9).toString();
        out << s;
    }
    return out;
}

QList<Database::SyncItem> Database::dueSyncItems(qint64 nowMs, int limit)
{
    QList<SyncItem> out;
    QSqlQuery q(QSqlDatabase::database(m_connName));
    q.prepare(QStringLiteral("SELECT test_id, state, attempts, next_attempt_ms, last_error FROM sync_queue "
                             "WHERE state='PENDING' AND COALESCE(next_attempt_ms, 0) <= ? "
                             "ORDER BY next_attempt_ms, enqueued_at LIMIT ?"));
    q.addBindValue(nowMs);
    q.addBindValue(limit);
    if (!q.exec()) return out;
    while (q.next()) {
        SyncItem it;
        it.testId = q.value(0).toString();
        it.state = syncStateFromString(q.value(1).toString());
        it.attempts = q.value(2).toInt();
        it.nextAttemptMs = q.value(3).toLongLong();
        it.lastError = q.value(4).toString();
        out << it;
    }
    return out;
}

std::optional<qint64> Database::nextSyncDueMs()
{
    QSqlQuery q(QSqlDatabase::database(m_connName));
    if (!q.exec(QStringLiteral("SELECT MIN(COALESCE(next_attempt_ms, 0)) FROM sync_queue WHERE state='PENDING'"))
        || !q.next() || q.value(0).isNull())
        return std::nullopt;
    return q.value(0).toLongLong();
}

bool Database::markSyncSent(const QString &testId, int httpStatus)
{
    QSqlQuery q(QSqlDatabase::database(m_connName));
    q.prepare(QStringLiteral("UPDATE sync_queue SET state='SENT', attempts=attempts+1, last_error=NULL, "
                             "last_http_status=?, sent_at=? WHERE test_id=?"));
    q.addBindValue(httpStatus);
    q.addBindValue(nowIso());
    q.addBindValue(testId);
    const bool ok = q.exec();
    emit syncChanged();
    emit testsChanged();
    return ok;
}

bool Database::markSyncRetry(const QString &testId, int attempts, qint64 nextAttemptMs, const QString &error,
                             int httpStatus)
{
    QSqlQuery q(QSqlDatabase::database(m_connName));
    q.prepare(QStringLiteral("UPDATE sync_queue SET state='PENDING', attempts=?, next_attempt_ms=?, last_error=?, "
                             "last_http_status=? WHERE test_id=?"));
    q.addBindValue(attempts);
    q.addBindValue(nextAttemptMs);
    q.addBindValue(error);
    q.addBindValue(httpStatus);
    q.addBindValue(testId);
    const bool ok = q.exec();
    emit syncChanged();
    return ok;
}

bool Database::markSyncError(const QString &testId, int attempts, const QString &error, int httpStatus)
{
    QSqlQuery q(QSqlDatabase::database(m_connName));
    q.prepare(QStringLiteral("UPDATE sync_queue SET state='ERROR', attempts=?, next_attempt_ms=NULL, last_error=?, "
                             "last_http_status=? WHERE test_id=?"));
    q.addBindValue(attempts);
    q.addBindValue(error);
    q.addBindValue(httpStatus);
    q.addBindValue(testId);
    const bool ok = q.exec();
    emit syncChanged();
    emit testsChanged();
    return ok;
}

int Database::requeueErrors()
{
    QSqlQuery q(QSqlDatabase::database(m_connName));
    if (!q.exec(QStringLiteral("UPDATE sync_queue SET state='PENDING', next_attempt_ms=0 WHERE state='ERROR'"))) return 0;
    const int n = q.numRowsAffected();
    if (n > 0) {
        emit syncChanged();
        emit testsChanged();
    }
    return n;
}

bool Database::requeue(const QString &testId)
{
    QSqlQuery q(QSqlDatabase::database(m_connName));
    q.prepare(QStringLiteral("UPDATE sync_queue SET state='PENDING', next_attempt_ms=0 WHERE test_id=? AND state<>'SENT'"));
    q.addBindValue(testId);
    const bool ok = q.exec() && q.numRowsAffected() > 0;
    if (ok) {
        emit syncChanged();
        emit testsChanged();
    }
    return ok;
}

int Database::countSync(SyncState state)
{
    QSqlQuery q(QSqlDatabase::database(m_connName));
    q.prepare(QStringLiteral("SELECT COUNT(*) FROM sync_queue WHERE state=?"));
    q.addBindValue(codeOf(state));
    if (!q.exec() || !q.next()) return 0;
    return q.value(0).toInt();
}

}  // namespace gpt
