// Envoi cloud : JSON, idempotence, nouvelles tentatives, reprise après coupure
// réseau, secret jamais journalisé. Serveur HTTP local factice.
#include "cloud/CloudClient.h"
#include "cloud/RecordSerializer.h"
#include "cloud/SyncManager.h"
#include "settings/AppSettings.h"
#include "storage/Database.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QUuid>

using namespace gpt;

class FakeServer : public QObject
{
    Q_OBJECT
public:
    struct Request {
        QMap<QByteArray, QByteArray> headers;
        QByteArray body;
    };
    QTcpServer server;
    QList<int> statuses;  // réponses successives ; la dernière est répétée
    QList<Request> requests;
    quint16 port = 0;

    bool listen(quint16 p = 0)
    {
        if (!server.listen(QHostAddress::LocalHost, p)) return false;
        port = server.serverPort();
        connect(&server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *s = server.nextPendingConnection()) {
                auto buf = std::make_shared<QByteArray>();
                connect(s, &QTcpSocket::readyRead, this, [this, s, buf] {
                    *buf += s->readAll();
                    const int hdrEnd = buf->indexOf("\r\n\r\n");
                    if (hdrEnd < 0) return;
                    Request r;
                    const QList<QByteArray> lines = buf->left(hdrEnd).split('\n');
                    for (int i = 1; i < lines.size(); ++i) {
                        const int c = lines[i].indexOf(':');
                        if (c > 0) r.headers.insert(lines[i].left(c).trimmed().toLower(), lines[i].mid(c + 1).trimmed());
                    }
                    const int len = r.headers.value("content-length").toInt();
                    if (buf->size() < hdrEnd + 4 + len) return;
                    r.body = buf->mid(hdrEnd + 4, len);
                    requests << r;
                    const int code = statuses.isEmpty() ? 201
                                     : statuses.size() > 1 ? statuses.takeFirst() : statuses.first();
                    const QByteArray body = "{}";
                    s->write("HTTP/1.1 " + QByteArray::number(code) + " X\r\nContent-Type: application/json\r\n"
                             "Content-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
                    s->disconnectFromHost();
                });
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            }
        });
        return true;
    }
};

struct SyncBench {
    QTemporaryDir dir;
    AppSettings settings{dir.filePath(QStringLiteral("s.ini"))};
    Database db;
    QNetworkAccessManager nam;
    std::unique_ptr<CloudClient> client;
    std::unique_ptr<SyncManager> sync;

    explicit SyncBench(quint16 port, const QString &secret = QString())
    {
        db.open(dir.filePath(QStringLiteral("x.sqlite")));
        CloudConfig c;
        c.enabled = true;
        c.url = QStringLiteral("http://127.0.0.1:%1/v1/tests").arg(port);
        c.allowInsecureHttp = true;  // serveur local de test uniquement
        c.timeoutMs = 2000;
        if (!secret.isEmpty()) {
            c.authType = QStringLiteral("BEARER");
            c.authSecret = secret;
        }
        settings.setCloud(c);
        client = std::make_unique<CloudClient>(&nam);
        sync = std::make_unique<SyncManager>(&db, client.get(), &settings);
        sync->setBackoff(100, 400);
        sync->setJitter(false);
    }

    QString addFinishedTest(const QString &objectId)
    {
        TestRecord r;
        r.testId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        r.objectId = objectId;
        r.testerModel = QStringLiteral("GPT-9803");
        r.testerSerial = QStringLiteral("SIM1");
        r.connectionMode = ConnectionMode::Rs232;
        r.mode = TestMode::Auto;
        r.programId = QStringLiteral("003");
        r.expectedSteps = {1, 2};
        r.startedAt = QDateTime::currentDateTimeUtc();
        db.insertTest(r);
        Sample a; a.seq = 1; a.elapsedMs = 1000; a.timestampUtc = QDateTime::currentDateTimeUtc();
        a.step = 1; a.voltageV = 980.0; a.quality = SampleQuality::Valid;
        Sample m; m.seq = 2; m.elapsedMs = 2000; m.timestampUtc = QDateTime::currentDateTimeUtc();
        m.step = 1; m.quality = SampleQuality::Unavailable; m.setpointV = 1000.0;
        db.insertSample(r.testId, a);
        db.insertSample(r.testId, m);
        r.finishedAt = QDateTime::currentDateTimeUtc();
        r.status = ExecStatus::Completed;
        r.verdict = Verdict::Pass;
        r.runObserved = true;
        StepResult s1; s1.step = 1; s1.type = QStringLiteral("ACW"); s1.verdict = Verdict::Pass; s1.attributable = true;
        StepResult s2; s2.step = 2; s2.type = QStringLiteral("IR"); s2.verdict = Verdict::Pass; s2.attributable = true;
        db.finalizeTest(r, {s1, s2});
        return r.testId;
    }
};

static QStringList g_log;
static void captureLog(QtMsgType, const QMessageLogContext &, const QString &msg) { g_log << msg; }

class TstSync : public QObject
{
    Q_OBJECT
private slots:
    void jsonMatchesContract()
    {
        SyncBench b(1);
        const QString id = b.addFinishedTest(QStringLiteral("00051487"));
        const QJsonObject o = RecordSerializer::toJson(*b.db.loadTest(id), b.db.loadSteps(id), b.db.loadSamples(id));
        QCOMPARE(o.value(QStringLiteral("schemaVersion")).toInt(), 1);
        QCOMPARE(o.value(QStringLiteral("testId")).toString(), id);
        QVERIFY(o.value(QStringLiteral("objectId")).isString());
        QCOMPARE(o.value(QStringLiteral("objectId")).toString(), QStringLiteral("00051487"));
        QCOMPARE(o.value(QStringLiteral("connectionMode")).toString(), QStringLiteral("RS232"));
        QCOMPARE(o.value(QStringLiteral("programId")).toString(), QStringLiteral("003"));
        QCOMPARE(o.value(QStringLiteral("status")).toString(), QStringLiteral("COMPLETED"));
        QCOMPARE(o.value(QStringLiteral("verdict")).toString(), QStringLiteral("PASS"));
        QVERIFY(o.value(QStringLiteral("startedAt")).toString().endsWith(QLatin1Char('Z')));
        const QJsonArray steps = o.value(QStringLiteral("steps")).toArray();
        QCOMPARE(steps.size(), 2);
        QCOMPARE(steps[1].toObject().value(QStringLiteral("type")).toString(), QStringLiteral("IR"));
        const QJsonArray samples = o.value(QStringLiteral("samples")).toArray();
        QCOMPARE(samples.size(), 2);
        QCOMPARE(samples[0].toObject().value(QStringLiteral("voltageV")).toDouble(), 980.0);
        QCOMPARE(samples[0].toObject().value(QStringLiteral("quality")).toString(), QStringLiteral("VALID"));
        QVERIFY(samples[1].toObject().value(QStringLiteral("voltageV")).isNull());
        QCOMPARE(samples[1].toObject().value(QStringLiteral("setpointV")).toDouble(), 1000.0);
        QCOMPARE(samples[1].toObject().value(QStringLiteral("quality")).toString(), QStringLiteral("UNAVAILABLE"));
    }

    void sentWithIdempotencyKey()
    {
        FakeServer srv;
        QVERIFY(srv.listen());
        SyncBench b(srv.port);
        const QString id = b.addFinishedTest(QStringLiteral("00051487"));
        b.sync->kick();
        QTRY_COMPARE(b.db.loadTest(id)->syncState, SyncState::Sent);
        QCOMPARE(srv.requests.size(), 1);
        QCOMPARE(srv.requests[0].headers.value("idempotency-key"), id.toUtf8());
        QCOMPARE(srv.requests[0].headers.value("content-type"), QByteArray("application/json"));
        const QJsonObject body = QJsonDocument::fromJson(srv.requests[0].body).object();
        QCOMPARE(body.value(QStringLiteral("objectId")).toString(), QStringLiteral("00051487"));
    }

    void transientErrorsRetriedWithBackoff()
    {
        FakeServer srv;
        srv.statuses = {503, 500, 201};
        QVERIFY(srv.listen());
        SyncBench b(srv.port);
        const QString id = b.addFinishedTest(QStringLiteral("R1"));
        b.sync->kick();
        QTRY_VERIFY_WITH_TIMEOUT(b.db.loadTest(id)->syncState == SyncState::Sent, 5000);
        QCOMPARE(srv.requests.size(), 3);
        // Même testId à chaque tentative : déduplication possible côté serveur.
        for (const auto &r : srv.requests) QCOMPARE(r.headers.value("idempotency-key"), id.toUtf8());
        QCOMPARE(b.sync->backoffMs(1), 100);
        QCOMPARE(b.sync->backoffMs(2), 200);
        QCOMPARE(b.sync->backoffMs(10), 400);  // plafonné
    }

    void networkOutageThenRecovery()
    {
        // Port réservé puis libéré : connexion refusée tant que le serveur est absent.
        quint16 port;
        {
            QTcpServer probe;
            QVERIFY(probe.listen(QHostAddress::LocalHost));
            port = probe.serverPort();
        }
        SyncBench b(port);
        const QString id1 = b.addFinishedTest(QStringLiteral("NET1"));
        const QString id2 = b.addFinishedTest(QStringLiteral("NET2"));
        b.sync->kick();
        QTRY_VERIFY(b.db.dueSyncItems(QDateTime::currentMSecsSinceEpoch() + 100000).size() == 2
                    && b.db.loadTest(id1)->syncState == SyncState::Pending && !b.sync->lastError().isEmpty());
        // Les données restent en local pendant la coupure.
        QCOMPARE(b.db.countSync(SyncState::Pending), 2);

        FakeServer srv;
        QVERIFY(srv.listen(port));
        QTRY_VERIFY_WITH_TIMEOUT(b.db.loadTest(id1)->syncState == SyncState::Sent
                                     && b.db.loadTest(id2)->syncState == SyncState::Sent, 8000);
        QCOMPARE(b.sync->state(), QStringLiteral("IDLE"));
    }

    void resumeAfterRestart()
    {
        QTemporaryDir keep;
        quint16 port;
        {
            QTcpServer probe;
            QVERIFY(probe.listen(QHostAddress::LocalHost));
            port = probe.serverPort();
        }
        QString id;
        QString dbPath;
        {
            SyncBench b(port);
            id = b.addFinishedTest(QStringLiteral("RESTART"));
            dbPath = b.db.path();
            b.db.close();  // fermeture : le journal WAL est intégré au fichier
            QVERIFY(QFile::copy(dbPath, keep.filePath(QStringLiteral("copy.sqlite"))));
        }
        // Nouvelle instance de l'application sur la même base.
        FakeServer srv;
        QVERIFY(srv.listen());
        QTemporaryDir dir;
        AppSettings settings(dir.filePath(QStringLiteral("s.ini")));
        CloudConfig c;
        c.enabled = true;
        c.url = QStringLiteral("http://127.0.0.1:%1/x").arg(srv.port);
        c.allowInsecureHttp = true;
        settings.setCloud(c);
        Database db;
        QVERIFY(db.open(keep.filePath(QStringLiteral("copy.sqlite"))));
        QNetworkAccessManager nam;
        CloudClient client(&nam);
        SyncManager sync(&db, &client, &settings);
        sync.kick();
        QTRY_COMPARE(db.loadTest(id)->syncState, SyncState::Sent);
    }

    void duplicateConflictCountsAsSent()
    {
        FakeServer srv;
        srv.statuses = {409};
        QVERIFY(srv.listen());
        SyncBench b(srv.port);
        const QString id = b.addFinishedTest(QStringLiteral("DUP"));
        b.sync->kick();
        QTRY_COMPARE(b.db.loadTest(id)->syncState, SyncState::Sent);
    }

    void rejectedThenManualRetry()
    {
        FakeServer srv;
        srv.statuses = {400, 201};
        QVERIFY(srv.listen());
        SyncBench b(srv.port);
        const QString id = b.addFinishedTest(QStringLiteral("BAD"));
        b.sync->kick();
        QTRY_COMPARE(b.db.loadTest(id)->syncState, SyncState::Error);
        QCOMPARE(b.sync->state(), QStringLiteral("ERROR"));
        QTest::qWait(300);
        QCOMPARE(srv.requests.size(), 1);  // pas de nouvelle tentative automatique
        b.sync->retry(id);
        QTRY_COMPARE(b.db.loadTest(id)->syncState, SyncState::Sent);
    }

    void secretNeverLogged()
    {
        FakeServer srv;
        QVERIFY(srv.listen());
        const QString secret = QStringLiteral("tr3s-s3cret-t0ken");
        g_log.clear();
        QLoggingCategory::setFilterRules(QStringLiteral("gpt.*=true"));
        auto prev = qInstallMessageHandler(captureLog);
        {
            SyncBench b(srv.port, secret);
            const QString id = b.addFinishedTest(QStringLiteral("SEC"));
            b.sync->kick();
            QTRY_COMPARE(b.db.loadTest(id)->syncState, SyncState::Sent);
        }
        qInstallMessageHandler(prev);
        QCOMPARE(srv.requests[0].headers.value("authorization"), ("Bearer " + secret).toUtf8());
        QVERIFY(!g_log.isEmpty());
        for (const QString &l : std::as_const(g_log)) QVERIFY2(!l.contains(secret), qPrintable(l));
    }

    void httpsRequiredByDefault()
    {
        QTemporaryDir dir;
        AppSettings s(dir.filePath(QStringLiteral("s.ini")));
        QVERIFY(!s.saveCloud(true, QStringLiteral("http://exemple.fr/api"), QStringLiteral("NONE"), QString(), QString(), false));
        QVERIFY(s.saveCloud(true, QStringLiteral("https://exemple.fr/api"), QStringLiteral("BEARER"), QString(),
                            QStringLiteral("abc"), false));
        QVERIFY(s.cloudHasSecret());
        QVERIFY(s.saveCloud(true, QStringLiteral("https://exemple.fr/api"), QStringLiteral("BEARER"), QString(), QString(), false));
        QCOMPARE(s.cloud().authSecret, QStringLiteral("abc"));  // secret vide = inchangé
    }

    void classification()
    {
        using O = CloudClient::Outcome;
        QCOMPARE(CloudClient::classify(200, QNetworkReply::NoError), O::Accepted);
        QCOMPARE(CloudClient::classify(202, QNetworkReply::NoError), O::Accepted);
        QCOMPARE(CloudClient::classify(409, QNetworkReply::NoError), O::Accepted);
        QCOMPARE(CloudClient::classify(429, QNetworkReply::NoError), O::Retry);
        QCOMPARE(CloudClient::classify(503, QNetworkReply::NoError), O::Retry);
        QCOMPARE(CloudClient::classify(0, QNetworkReply::HostNotFoundError), O::Retry);
        QCOMPARE(CloudClient::classify(401, QNetworkReply::NoError), O::Rejected);
        QCOMPARE(CloudClient::classify(422, QNetworkReply::NoError), O::Rejected);
    }
};

QTEST_GUILESS_MAIN(TstSync)
#include "tst_sync.moc"
