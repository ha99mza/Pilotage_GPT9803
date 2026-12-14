// Stockage SQLite : schéma, transactions, reprise après coupure, recherche.
#include "storage/Database.h"

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>
#include <QUuid>

using namespace gpt;

static TestRecord makeRecord(const QString &objectId)
{
    TestRecord r;
    r.testId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    r.objectId = objectId;
    r.testerModel = QStringLiteral("GPT-9803");
    r.testerSerial = QStringLiteral("SIM1");
    r.mode = TestMode::Auto;
    r.programId = QStringLiteral("003");
    r.expectedSteps = {1, 2};
    r.startedAt = QDateTime::currentDateTimeUtc();
    r.status = ExecStatus::Starting;
    return r;
}

class TstDatabase : public QObject
{
    Q_OBJECT
private slots:
    void schemaCreatedAutomatically()
    {
        QTemporaryDir dir;
        Database db;
        QVERIFY(db.open(dir.filePath(QStringLiteral("sub/dir/x.sqlite"))));
        QVERIFY(db.isWritable());
        QVERIFY(db.searchTests(QString()).isEmpty());
    }

    void fullLifecycle()
    {
        QTemporaryDir dir;
        Database db;
        QVERIFY(db.open(dir.filePath(QStringLiteral("x.sqlite"))));
        TestRecord r = makeRecord(QStringLiteral("00051487"));
        QVERIFY(db.insertTest(r));
        Sample s1;
        s1.seq = 1; s1.elapsedMs = 1000; s1.timestampUtc = QDateTime::currentDateTimeUtc();
        s1.step = 1; s1.voltageV = 980.0; s1.quality = SampleQuality::Valid; s1.raw = "STEP1, ACW, TEST, 0.980kV";
        Sample s2;
        s2.seq = 2; s2.elapsedMs = 2000; s2.timestampUtc = QDateTime::currentDateTimeUtc();
        s2.quality = SampleQuality::Timeout;
        QVERIFY(db.insertSample(r.testId, s1));
        QVERIFY(db.insertSample(r.testId, s2));
        QCOMPARE(db.countSync(SyncState::Pending), 0);

        r.status = ExecStatus::Completed;
        r.verdict = Verdict::Pass;
        r.finishedAt = QDateTime::currentDateTimeUtc();
        StepResult a; a.step = 1; a.verdict = Verdict::Pass; a.attributable = true; a.voltageV = 1000;
        StepResult b; b.step = 2; b.verdict = Verdict::Pass; b.attributable = true; b.resistanceMOhm = 2000;
        QVERIFY(db.finalizeTest(r, {a, b}));
        // Résultat final et mise en file dans la même transaction.
        QCOMPARE(db.countSync(SyncState::Pending), 1);

        const auto loaded = db.loadTest(r.testId);
        QVERIFY(loaded);
        QCOMPARE(loaded->objectId, QStringLiteral("00051487"));
        QCOMPARE(loaded->verdict, Verdict::Pass);
        QCOMPARE(loaded->expectedSteps, (QList<int>{1, 2}));
        QCOMPARE(loaded->syncState, SyncState::Pending);
        const auto samples = db.loadSamples(r.testId);
        QCOMPARE(samples.size(), 2);
        QCOMPARE(*samples[0].voltageV, 980.0);
        QVERIFY(!samples[1].voltageV);  // NULL conservé
        QCOMPARE(samples[1].quality, SampleQuality::Timeout);
        QCOMPARE(db.loadSteps(r.testId).size(), 2);
    }

    void finalizeFailsAtomically()
    {
        QTemporaryDir dir;
        Database db;
        QVERIFY(db.open(dir.filePath(QStringLiteral("x.sqlite"))));
        TestRecord unknown = makeRecord(QStringLiteral("X"));  // jamais inséré
        QVERIFY(!db.finalizeTest(unknown, {}));
        QCOMPARE(db.countSync(SyncState::Pending), 0);
    }

    void recoveryAfterPowerCut()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("x.sqlite"));
        TestRecord r = makeRecord(QStringLiteral("A1"));
        {
            Database db;
            QVERIFY(db.open(path));
            QVERIFY(db.insertTest(r));
            QVERIFY(db.updateRunState(r.testId, ExecStatus::Running, true));
            Sample s; s.seq = 1; s.elapsedMs = 1000; s.timestampUtc = QDateTime::currentDateTimeUtc();
            s.voltageV = 500; s.quality = SampleQuality::Valid;
            QVERIFY(db.insertSample(r.testId, s));
            // Pas de finalisation : coupure simulée.
        }
        Database db;
        QVERIFY(db.open(path));
        QCOMPARE(db.recoverInterrupted(), 1);
        const auto loaded = db.loadTest(r.testId);
        QCOMPARE(loaded->status, ExecStatus::Interrupted);
        QCOMPARE(loaded->verdict, Verdict::None);
        QCOMPARE(db.loadSamples(r.testId).size(), 1);       // relevés conservés
        QCOMPARE(db.countSync(SyncState::Pending), 1);      // envoi repris
        QCOMPARE(db.recoverInterrupted(), 0);               // idempotent
    }

    void searchByObject()
    {
        QTemporaryDir dir;
        Database db;
        QVERIFY(db.open(dir.filePath(QStringLiteral("x.sqlite"))));
        QVERIFY(db.insertTest(makeRecord(QStringLiteral("00051487"))));
        QVERIFY(db.insertTest(makeRecord(QStringLiteral("00051487"))));
        QVERIFY(db.insertTest(makeRecord(QStringLiteral("51487"))));
        QVERIFY(db.insertTest(makeRecord(QStringLiteral("AB_1"))));
        QVERIFY(db.insertTest(makeRecord(QStringLiteral("ABX1"))));
        QCOMPARE(db.searchTests(QStringLiteral("00051487")).size(), 2);
        QCOMPARE(db.searchTests(QStringLiteral("51487")).size(), 3);
        QCOMPARE(db.searchTests(QStringLiteral("AB_")).size(), 1);  // « _ » littéral
        QCOMPARE(db.searchTests(QString()).size(), 5);
    }

    void syncQueueTransitions()
    {
        QTemporaryDir dir;
        Database db;
        QVERIFY(db.open(dir.filePath(QStringLiteral("x.sqlite"))));
        TestRecord r = makeRecord(QStringLiteral("S"));
        QVERIFY(db.insertTest(r));
        r.finishedAt = QDateTime::currentDateTimeUtc();
        QVERIFY(db.finalizeTest(r, {}));
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        QCOMPARE(db.dueSyncItems(now).size(), 1);
        QVERIFY(db.markSyncRetry(r.testId, 1, now + 60000, QStringLiteral("HTTP 503"), 503));
        QCOMPARE(db.dueSyncItems(now).size(), 0);
        QCOMPARE(db.dueSyncItems(now + 61000).size(), 1);
        QVERIFY(db.markSyncError(r.testId, 2, QStringLiteral("HTTP 400"), 400));
        QCOMPARE(db.countSync(SyncState::Error), 1);
        QCOMPARE(db.requeueErrors(), 1);
        QVERIFY(db.markSyncSent(r.testId, 201));
        QCOMPARE(db.loadTest(r.testId)->syncState, SyncState::Sent);
        QVERIFY(!db.requeue(r.testId));  // un essai envoyé ne repart pas
    }
};

QTEST_GUILESS_MAIN(TstDatabase)
#include "tst_database.moc"
