// Canal requête/réponse : terminaison CR+LF, réassemblage, délais, priorités.
#include "serial/ScpiChannel.h"
#include "serial/Transport.h"

#include <QSignalSpy>
#include <QTest>

using namespace gpt;

class FakeTransport : public Transport
{
    Q_OBJECT
public:
    bool open() override { return m_open = true; }
    void close() override { m_open = false; }
    bool isOpen() const override { return m_open; }
    qint64 write(const QByteArray &d) override
    {
        writes << d;
        return d.size();
    }
    void clearInput() override { ++clears; }
    QString portName() const override { return QStringLiteral("fake"); }
    void inject(const QByteArray &d) { emit dataReceived(d); }

    QList<QByteArray> writes;
    int clears = 0;
    bool m_open = true;
};

class TstChannel : public QObject
{
    Q_OBJECT
    ScpiChannel::Options opt(int timeout = 300, ScpiChannel::Priority p = ScpiChannel::Priority::Normal,
                             const QString &tag = QString())
    {
        ScpiChannel::Options o;
        o.timeoutMs = timeout;
        o.priority = p;
        o.tag = tag;
        return o;
    }

private slots:
    void crlfTerminator()
    {
        FakeTransport t;
        ScpiChannel ch;
        ch.setTransport(&t);
        ch.send("*IDN?", opt(), nullptr, nullptr);
        QTRY_COMPARE(t.writes.size(), 1);
        QCOMPARE(t.writes.first(), QByteArray("*IDN?\x0D\x0A"));
        QVERIFY(t.writes.first().endsWith(QByteArray::fromHex("0d0a")));
    }

    void fragmentedResponse()
    {
        FakeTransport t;
        ScpiChannel ch;
        ch.setTransport(&t);
        QByteArray got;
        ch.send("MEAS?", opt(1000), nullptr, [&](const ScpiChannel::Reply &r) { got = r.data; });
        QTRY_COMPARE(t.writes.size(), 1);
        t.inject("ACW, PA");
        QTest::qWait(20);
        QVERIFY(got.isEmpty());
        t.inject("SS, 1.0");
        t.inject("00kV\r");
        t.inject("\n");
        QTRY_COMPARE(got, QByteArray("ACW, PASS, 1.000kV"));
    }

    void oneRequestInFlight()
    {
        FakeTransport t;
        ScpiChannel ch;
        ch.setTransport(&t);
        QList<QByteArray> answers;
        for (int i = 0; i < 3; ++i)
            ch.send("Q" + QByteArray::number(i), opt(1000), nullptr,
                    [&](const ScpiChannel::Reply &r) { answers << r.data; });
        QTRY_COMPARE(t.writes.size(), 1);
        QTest::qWait(50);
        QCOMPARE(t.writes.size(), 1);  // pas de deuxième envoi avant la réponse
        t.inject("A0\r\n");
        QTRY_COMPARE(t.writes.size(), 2);
        t.inject("A1\r\n");
        QTRY_COMPARE(t.writes.size(), 3);
        t.inject("A2\r\n");
        QTRY_COMPARE(answers.size(), 3);
        QCOMPARE(answers, (QList<QByteArray>{"A0", "A1", "A2"}));
    }

    void timeoutThenLateResponseDiscarded()
    {
        FakeTransport t;
        ScpiChannel ch;
        ch.setDrainMs(150);
        ch.setTransport(&t);
        QSignalSpy discarded(&ch, &ScpiChannel::lineDiscarded);
        ScpiChannel::Reply first, second;
        ch.send("MEAS?", opt(100), nullptr, [&](const ScpiChannel::Reply &r) { first = r; });
        ch.send("FUNC:TEST?", opt(1000), nullptr, [&](const ScpiChannel::Reply &r) { second = r; });
        QTRY_COMPARE(first.failure, ScpiChannel::Failure::Timeout);
        // La réponse tardive de MEAS? arrive pendant la purge : écartée.
        t.inject("ACW, PASS, 1.000kV\r\n");
        QTRY_COMPARE(t.writes.size(), 2);
        QCOMPARE(discarded.size(), 1);
        t.inject("TEST OFF\r\n");
        QTRY_VERIFY(second.ok);
        QCOMPARE(second.data, QByteArray("TEST OFF"));
    }

    void validatorSkipsStrayLine()
    {
        FakeTransport t;
        ScpiChannel ch;
        ch.setTransport(&t);
        ScpiChannel::Options o = opt(1000);
        o.validator = [](const QByteArray &l) { return l.startsWith("TEST"); };
        QByteArray got;
        ch.send("FUNC:TEST?", o, nullptr, [&](const ScpiChannel::Reply &r) { got = r.data; });
        QTRY_COMPARE(t.writes.size(), 1);
        t.inject("OK\r\nTEST ON\r\n");
        QTRY_COMPARE(got, QByteArray("TEST ON"));
    }

    void stopHasPriorityOverSamples()
    {
        FakeTransport t;
        ScpiChannel ch;
        ch.setTransport(&t);
        ch.send("MEAS?", opt(1000, ScpiChannel::Priority::Low, QStringLiteral("sample")), nullptr, nullptr);
        QTRY_COMPARE(t.writes.size(), 1);
        ch.send("MEAS?", opt(1000, ScpiChannel::Priority::Low, QStringLiteral("sample")), nullptr, nullptr);
        ch.send("FUNC:TEST?", opt(1000, ScpiChannel::Priority::Low, QStringLiteral("status")), nullptr, nullptr);
        ScpiChannel::Options stop = opt(1000, ScpiChannel::Priority::High);
        stop.expectsResponse = false;
        stop.settleMs = 10;
        ch.send("FUNC:TEST OFF", stop, nullptr, nullptr);
        t.inject("ACW, TEST, 0.5kV\r\n");
        QTRY_COMPARE(t.writes.size(), 2);
        QCOMPARE(t.writes.at(1), QByteArray("FUNC:TEST OFF\r\n"));
        // Les relevés en attente peuvent être annulés.
        QCOMPARE(ch.cancelQueued([](const QString &tag) { return tag == QLatin1String("sample") || tag == QLatin1String("status"); }), 2);
    }

    void notOpenFailsFast()
    {
        FakeTransport t;
        t.m_open = false;
        ScpiChannel ch;
        ch.setTransport(&t);
        ScpiChannel::Reply r;
        bool called = false;
        ch.send("*IDN?", opt(), nullptr, [&](const ScpiChannel::Reply &rr) { r = rr; called = true; });
        QTRY_VERIFY(called);
        QCOMPARE(r.failure, ScpiChannel::Failure::NotOpen);
        QVERIFY(t.writes.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TstChannel)
#include "tst_channel.moc"
