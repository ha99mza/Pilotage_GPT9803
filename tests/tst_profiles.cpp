// Profils USB / RS-232 : paramètres de ligne, mémorisation, blocage pendant
// un essai, erreurs de port, modèle inattendu.
#include "Bench.h"

#include "ui/ConnectionController.h"

#include <QSignalSpy>

using namespace gpt;
using namespace gpt::testing;
using Phase = TestController::Phase;

class TstProfiles : public QObject
{
    Q_OBJECT
private slots:
    void lineSettings()
    {
        // USB : 115200 bauds quel que soit le débit demandé.
        const LineSettings usb = lineSettingsFor({ConnectionMode::Usb, QStringLiteral("/dev/ttyACM0"), 9600});
        QCOMPARE(usb.baudRate, 115200);
        for (qint32 baud : {9600, 19200, 38400, 57600, 115200}) {
            const LineSettings rs = lineSettingsFor({ConnectionMode::Rs232, QStringLiteral("/dev/ttyUSB0"), baud});
            QCOMPARE(rs.baudRate, baud);
            QCOMPARE(rs.dataBits, QSerialPort::Data8);
            QCOMPARE(rs.parity, QSerialPort::NoParity);
            QCOMPARE(rs.stopBits, QSerialPort::OneStop);
            QCOMPARE(rs.flow, QSerialPort::NoFlowControl);
        }
        QCOMPARE(usb.dataBits, QSerialPort::Data8);
        QCOMPARE(usb.flow, QSerialPort::NoFlowControl);
        QCOMPARE(rs232BaudRates(), (QList<qint32>{9600, 19200, 38400, 57600, 115200}));
    }

    void profilesStoredSeparatelyAndRestored()
    {
        QTemporaryDir dir;
        const QString ini = dir.filePath(QStringLiteral("s.ini"));
        {
            AppSettings s(ini);
            s.saveProfile({ConnectionMode::Usb, QStringLiteral("/dev/serial/by-id/usb-GW_Instek_GPT-9803-if00"), 115200});
            s.saveProfile({ConnectionMode::Rs232, QStringLiteral("/dev/ttyUSB0"), 38400});
            s.setActiveMode(ConnectionMode::Rs232);
        }
        AppSettings s(ini);
        QCOMPARE(s.activeMode(), ConnectionMode::Rs232);
        QCOMPARE(s.activeProfile().portName, QStringLiteral("/dev/ttyUSB0"));
        QCOMPARE(s.activeProfile().baudRate, 38400);
        QCOMPARE(s.profile(ConnectionMode::Usb).portName,
                 QStringLiteral("/dev/serial/by-id/usb-GW_Instek_GPT-9803-if00"));
        QCOMPARE(s.profile(ConnectionMode::Usb).baudRate, 115200);
    }

    void switchProfileClosesOldPortAndReidentifies()
    {
        Bench b;
        ConnectionController cc(b.link.get(), b.settings.get(), b.ctl.get());
        QVERIFY(cc.applyProfile(QStringLiteral("USB"), QStringLiteral("/dev/ttyACM0"), 0));
        QTRY_VERIFY(b.link->isIdentified());
        QPointer<sim::SimTransport> usbTransport = b.transport;
        QVERIFY(cc.applyProfile(QStringLiteral("RS232"), QStringLiteral("/dev/ttyUSB0"), 19200));
        // L'ancien port est fermé avant l'ouverture du nouveau.
        QVERIFY(!usbTransport || !usbTransport->isOpen());
        QTRY_VERIFY(b.link->isIdentified());
        QCOMPARE(b.link->profile().mode, ConnectionMode::Rs232);
        QCOMPARE(b.link->profile().baudRate, 19200);
        QCOMPARE(b.settings->activeMode(), ConnectionMode::Rs232);
        QCOMPARE(b.settings->profile(ConnectionMode::Usb).portName, QStringLiteral("/dev/ttyACM0"));
        QCOMPARE(b.device->commands().count(QStringLiteral("*IDN?")), 2);
        // Débit non pris en charge refusé.
        QVERIFY(!cc.applyProfile(QStringLiteral("RS232"), QStringLiteral("/dev/ttyUSB0"), 4800));
    }

    void testConnectionSendsOnlyIdn()
    {
        Bench b;
        ConnectionController cc(b.link.get(), b.settings.get(), b.ctl.get());
        QSignalSpy done(b.link.get(), &TesterLink::identifyFinished);
        QVERIFY(cc.testConnection(QStringLiteral("RS232"), QStringLiteral("/dev/ttyS0"), 9600));
        QTRY_COMPARE(done.size(), 1);
        QVERIFY(done.first().at(0).toBool());
        QCOMPARE(b.device->commands(), QStringList{QStringLiteral("*IDN?")});
        QCOMPARE(cc.model(), QStringLiteral("GPT-9803"));
        QCOMPARE(cc.serial(), QStringLiteral("SIM000123"));
        QCOMPARE(cc.firmware(), QStringLiteral("V1.02"));
    }

    void changeBlockedDuringTestAndUnknownState()
    {
        Bench b(quickConfig(TestMode::Manu, QStringLiteral("ACW:1000:20:PASS")));
        b.fastTiming(200, 150, 300);
        ConnectionController cc(b.link.get(), b.settings.get(), b.ctl.get());
        QVERIFY(b.connect());
        b.ctl->submitObjectId(QStringLiteral("LOCK"));
        QVERIFY(b.ctl->startFromOperator());
        QVERIFY(b.waitPhase(Phase::Running, 3000));
        QVERIFY(!cc.canChangeProfile());
        QVERIFY(!cc.applyProfile(QStringLiteral("RS232"), QStringLiteral("/dev/ttyUSB0"), 9600));
        QVERIFY(!cc.testConnection(QStringLiteral("USB"), QStringLiteral("/dev/ttyACM1"), 0));
        QCOMPARE(b.link->profile().portName, QStringLiteral("/dev/ttyACM0"));
        b.device->setMuted(true);
        QVERIFY(b.waitPhase(Phase::Unknown, 5000));
        QVERIFY(!cc.canChangeProfile());
        QVERIFY(cc.lockReason().contains(QLatin1String("inconnu")));
        b.device->setMuted(false);
        b.ctl->requestStop();
        QVERIFY(b.runToEnd(8000));
        QTRY_VERIFY(cc.canChangeProfile());
    }

    void portErrorsAreExplicit_data()
    {
        QTest::addColumn<int>("error");
        QTest::newRow("absent") << int(Transport::Error::NotFound);
        QTest::newRow("occupé") << int(Transport::Error::Busy);
        QTest::newRow("droits") << int(Transport::Error::PermissionDenied);
    }
    void portErrorsAreExplicit()
    {
        QFETCH(int, error);
        Bench b;
        b.nextOpenError = Transport::Error(error);
        QVERIFY(!b.connect());
        QCOMPARE(b.link->state(), TesterLink::State::Error);
        QVERIFY(!b.link->lastError().isEmpty());
    }

    void noResponseIsExplicit()
    {
        Bench b;
        b.device->setMuted(true);
        QVERIFY(!b.connect());
        QVERIFY(b.link->lastError().contains(QStringLiteral("ne répond pas")));
        QVERIFY(b.link->lastError().contains(QLatin1String("UTILITY")));
    }

    void unexpectedModel()
    {
        sim::SimConfig cfg;
        cfg.idn = "GW-INSTEK,GPT-9804,X1,V1.00";
        Bench b(cfg);
        QVERIFY(!b.connect());
        QVERIFY(b.link->lastError().contains(QStringLiteral("Modèle inattendu")));
        b.ctl->submitObjectId(QStringLiteral("X"));
        QVERIFY(!b.ctl->canStart());
    }

    void exampleConfigIsReadable()
    {
        QTemporaryDir dir;
        const QString ini = dir.filePath(QStringLiteral("example.ini"));
        QVERIFY(QFile::copy(QStringLiteral(GPT_EXAMPLE_INI), ini));
        QFile::setPermissions(ini, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        AppSettings s(ini);
        QCOMPARE(s.activeMode(), ConnectionMode::Usb);
        QCOMPARE(s.profile(ConnectionMode::Usb).portName, QStringLiteral("/dev/ttyACM0"));
        QCOMPARE(s.profile(ConnectionMode::Rs232).portName, QStringLiteral("/dev/ttyUSB0"));
        QCOMPARE(s.profile(ConnectionMode::Rs232).baudRate, 9600);
        const ProgramConfig p = s.program();
        QCOMPARE(p.mode, TestMode::Auto);
        QCOMPARE(p.programId, QStringLiteral("003"));
        QCOMPARE(p.expectedSteps, (QList<int>{1, 2}));
        QCOMPARE(s.objectIdPattern(), QStringLiteral("^[A-Za-z0-9._/-]{1,64}$"));
        QCOMPARE(s.cloud().authType, QStringLiteral("BEARER"));
        QCOMPARE(s.timing().sampleIntervalMs, 1000);
        QVERIFY(s.databasePath().endsWith(QLatin1String("gpt9803.sqlite")));
    }

    void lfOnlyTerminatorIsRejectedBySimulator()
    {
        // Contrôle du simulateur lui-même : une commande sans CR est ignorée,
        // ce qui garantit que les tests ci-dessus valident bien CR+LF.
        sim::SimDevice d;
        QList<QByteArray> out;
        connect(&d, &sim::SimDevice::output, this, [&](const QByteArray &x) { out << x; });
        d.feed("*IDN?\n");
        QTest::qWait(50);
        QVERIFY(out.isEmpty());
        QCOMPARE(d.badTerminatorCount(), 1);
        d.feed("*IDN?\r\n");
        QTRY_COMPARE(out.size(), 1);
    }
};

QTEST_GUILESS_MAIN(TstProfiles)
#include "tst_profiles.moc"
