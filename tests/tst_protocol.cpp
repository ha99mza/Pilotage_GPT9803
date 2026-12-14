// Décodage des réponses du GPT-9803.
#include "protocol/GptProtocol.h"

#include <QTest>

using namespace gpt;
using namespace gpt::protocol;

class TstProtocol : public QObject
{
    Q_OBJECT
private slots:
    void commands()
    {
        QCOMPARE(measCommand(0), QByteArray("MEAS?"));
        QCOMPARE(measCommand(1), QByteArray("MEAS1?"));
        QCOMPARE(measCommand(12), QByteArray("MEAS12?"));
        QCOMPARE(kTerminator, QByteArray("\x0D\x0A"));
    }

    void idn()
    {
        const auto i = parseIdn("GW-INSTEK,GPT-9803,GEQ123456,V1.10");
        QVERIFY(i);
        QCOMPARE(i->manufacturer, QStringLiteral("GW-INSTEK"));
        QCOMPARE(i->model, QStringLiteral("GPT-9803"));
        QCOMPARE(i->serial, QStringLiteral("GEQ123456"));
        QCOMPARE(i->firmware, QStringLiteral("V1.10"));
        QVERIFY(isExpectedModel(i->model));
        QVERIFY(isExpectedModel(QStringLiteral("GPT9803")));
        QVERIFY(!isExpectedModel(QStringLiteral("GPT-9804")));
        QVERIFY(!parseIdn("TEST ON"));
        QVERIFY(!parseIdn(""));
    }

    void testState_data()
    {
        QTest::addColumn<QByteArray>("line");
        QTest::addColumn<int>("state");
        QTest::newRow("on") << QByteArray("TEST ON") << int(RunState::Running);
        QTest::newRow("off") << QByteArray("TEST OFF") << int(RunState::Idle);
        QTest::newRow("hold") << QByteArray("TEST HOLD") << int(RunState::Hold);
        QTest::newRow("prompt") << QByteArray(">TEST ON") << int(RunState::Running);
        QTest::newRow("bare on") << QByteArray("ON") << int(RunState::Running);
        QTest::newRow("one") << QByteArray("1") << int(RunState::Running);
        QTest::newRow("zero") << QByteArray("0") << int(RunState::Idle);
        QTest::newRow("meas line") << QByteArray("ACW, PASS, 1.000kV, 0.050mA, T=003.0S") << int(RunState::Unknown);
        QTest::newRow("idn") << QByteArray("GW-INSTEK,GPT-9803,X,V1") << int(RunState::Unknown);
    }
    void testState()
    {
        QFETCH(QByteArray, line);
        QFETCH(int, state);
        QCOMPARE(int(parseTestState(line)), state);
    }

    void measAcwPass()
    {
        const MeasReading m = parseMeas("ACW, PASS, 1.000kV, 0.050mA, T=003.0S");
        QVERIFY(m.valid);
        QCOMPARE(m.type, QStringLiteral("ACW"));
        QCOMPARE(m.judgement, Judgement::Pass);
        QVERIFY(m.voltageV);
        QCOMPARE(*m.voltageV, 1000.0);
        QCOMPARE(*m.currentMilliA, 0.05);
        QCOMPARE(*m.testTimeS, 3.0);
        QVERIFY(!m.step);
    }

    void measIrWithOhmByte()
    {
        QByteArray line = "IR, FAIL, 0.500kV, 0.5M";
        line += char(0xEA);  // Ω en CP437
        line += ", T=001.0S";
        const MeasReading m = parseMeas(line);
        QVERIFY(m.valid);
        QCOMPARE(m.judgement, Judgement::Fail);
        QCOMPARE(*m.voltageV, 500.0);
        QCOMPARE(*m.resistanceMOhm, 0.5);
        QVERIFY(!m.currentMilliA);
    }

    void measOverRangeAndUnits()
    {
        const MeasReading m = parseMeas("IR, PASS, 500V, >9.99G ohm");
        QCOMPARE(*m.voltageV, 500.0);
        QCOMPARE(*m.resistanceMOhm, 9990.0);
        QVERIFY(m.resistanceOverRange);
        QCOMPARE(*parseMeas("DCW, TEST, 1.2kV, 12uA").currentMilliA, 0.012);
        QCOMPARE(*parseMeas("IR, TEST, 1000V, 150kOhm").resistanceMOhm, 0.15);
        QCOMPARE(*parseMeas("IR, TEST, 1000V, 2000M").resistanceMOhm, 2000.0);
    }

    void measLiveWithStep()
    {
        const MeasReading m = parseMeas("STEP2, ACW, TEST, 0.523kV, 0.012mA, T=001.2S");
        QVERIFY(m.valid);
        QCOMPARE(*m.step, 2);
        QCOMPARE(m.judgement, Judgement::InProgress);
        QCOMPARE(*m.voltageV, 523.0);
        QCOMPARE(*parseMeas("01, ACW, PASS, 1.000kV").step, 1);
    }

    void measBlankAndHold()
    {
        const MeasReading blank = parseMeas("ACW, ----, 0.000kV, 0.000mA, T=000.0S");
        QVERIFY(blank.valid);
        QCOMPARE(blank.judgement, Judgement::Unknown);  // pas « en cours »
        QCOMPARE(parseMeas("ACW, HOLD, 0.000kV").judgement, Judgement::Hold);
        QCOMPARE(parseMeas("ACW, STOP, 0.000kV").judgement, Judgement::Stopped);
        QCOMPARE(parseMeas("ACW, HIGH FAIL, 1.000kV, 5.1mA").judgement, Judgement::Fail);
    }

    void measGarbage()
    {
        QVERIFY(!parseMeas("").valid);
        QVERIFY(!parseMeas("TEST ON").valid);  // réponse FUNC:TEST? mal associée
        QVERIFY(!parseMeas("GW-INSTEK,GPT-9803,X,V1").valid);
    }
};

QTEST_GUILESS_MAIN(TstProtocol)
#include "tst_protocol.moc"
