#pragma once

#include "core/Types.h"

#include <QObject>
#include <QSqlDatabase>

#include <optional>

namespace gpt {

// Stockage local SQLite. Le schéma est créé automatiquement.
// Mode WAL + synchronous=FULL : une transaction validée survit à une coupure.
class Database : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool writable READ isWritable NOTIFY writableChanged)
    Q_PROPERTY(QString path READ path CONSTANT)
    Q_PROPERTY(QString lastError READ lastError NOTIFY writableChanged)
public:
    struct TestSummary {
        QString testId;
        QString objectId;
        QDateTime startedAt;
        QDateTime finishedAt;
        ExecStatus status = ExecStatus::Incomplete;
        Verdict verdict = Verdict::None;
        SyncState syncState = SyncState::NotQueued;
        TestMode mode = TestMode::Manu;
        QString programId;
        QString syncError;
    };

    struct SyncItem {
        QString testId;
        SyncState state = SyncState::Pending;
        int attempts = 0;
        qint64 nextAttemptMs = 0;
        QString lastError;
    };

    explicit Database(QObject *parent = nullptr);
    ~Database() override;

    bool open(const QString &path);
    void close();
    bool isOpen() const;
    QString path() const { return m_path; }
    QString lastError() const { return m_lastError; }

    // Vérifie que l'écriture locale est possible (espace disque et écriture réelle).
    bool checkWritable();
    bool isWritable() const { return m_writable; }

    // Au démarrage : les essais restés actifs sont marqués INTERRUPTED,
    // leurs relevés sont conservés et ils rejoignent la file d'envoi.
    int recoverInterrupted();

    bool insertTest(const TestRecord &rec);
    bool updateRunState(const QString &testId, ExecStatus status, bool runObserved);
    bool insertSample(const QString &testId, const Sample &s);
    bool logTraffic(const QString &testId, bool outgoing, const QByteArray &data);
    // Résultat final + mise en file d'envoi dans une même transaction.
    bool finalizeTest(const TestRecord &rec, const QList<StepResult> &steps);

    std::optional<TestRecord> loadTest(const QString &testId);
    QList<StepResult> loadSteps(const QString &testId);
    QList<Sample> loadSamples(const QString &testId);
    QList<TestSummary> searchTests(const QString &objectFilter, int limit = 200);

    QList<SyncItem> dueSyncItems(qint64 nowMs, int limit = 10);
    std::optional<qint64> nextSyncDueMs();
    bool markSyncSent(const QString &testId, int httpStatus);
    bool markSyncRetry(const QString &testId, int attempts, qint64 nextAttemptMs, const QString &error, int httpStatus);
    bool markSyncError(const QString &testId, int attempts, const QString &error, int httpStatus);
    int requeueErrors();
    bool requeue(const QString &testId);
    int countSync(SyncState state);

signals:
    void testsChanged();
    void syncChanged();
    void writableChanged(bool writable);

private:
    bool exec(const QString &sql);
    bool initSchema();
    bool fail(const QString &what, const QString &error);
    bool setSyncState(const QString &testId, SyncState state);
    void setWritable(bool w);

    QString m_connName;
    QString m_path;
    QString m_lastError;
    bool m_writable = false;
};

}  // namespace gpt
