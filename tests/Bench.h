#pragma once

// Banc de test logiciel : simulateur GPT-9803 + liaison + base + contrôleur,
// le tout en mémoire, sans port série.

#include "SimDevice.h"
#include "SimTransport.h"
#include "device/TesterLink.h"
#include "settings/AppSettings.h"
#include "storage/Database.h"
#include "test/TestController.h"

#include <QPointer>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

namespace gpt::testing {

struct Bench {
    QTemporaryDir dir;
    std::unique_ptr<sim::SimDevice> device;
    std::unique_ptr<AppSettings> settings;
    std::unique_ptr<Database> db;
    std::unique_ptr<TesterLink> link;
    std::unique_ptr<TestController> ctl;
    QPointer<sim::SimTransport> transport;  // dernier transport créé
    int transportsCreated = 0;
    Transport::Error nextOpenError = Transport::Error::None;

    explicit Bench(const sim::SimConfig &cfg = sim::SimConfig(), TestMode mode = TestMode::Manu,
                   const QList<int> &steps = {1})
    {
        device = std::make_unique<sim::SimDevice>(cfg);
        settings = std::make_unique<AppSettings>(dir.filePath(QStringLiteral("settings.ini")));
        ProgramConfig p;
        p.mode = mode;
        p.programId = mode == TestMode::Auto ? QStringLiteral("003") : QString();
        p.expectedSteps = steps;
        settings->setProgram(p);
        db = std::make_unique<Database>();
        db->open(dir.filePath(QStringLiteral("test.sqlite")));
        link = std::make_unique<TesterLink>();
        link->setIdentifyTimeoutMs(400);
        link->setReconnectIntervalMs(200);
        link->setTransportFactory([this](const SerialProfile &p) {
            auto t = std::make_unique<sim::SimTransport>(device.get(), p.portName);
            if (nextOpenError != Transport::Error::None) t->setOpenError(nextOpenError, QStringLiteral("erreur simulée"));
            transport = t.get();
            ++transportsCreated;
            return t;
        });
        ctl = std::make_unique<TestController>(link.get(), db.get(), settings.get());
    }

    ~Bench()
    {
        ctl.reset();
        link.reset();
        db.reset();
    }

    // Intervalles raccourcis pour accélérer les tests.
    void fastTiming(int sampleMs = 200, int sampleTimeoutMs = 150, int cmdTimeoutMs = 300)
    {
        QSettings s(settings->filePath(), QSettings::IniFormat);
        s.setValue(QStringLiteral("timing/sampleIntervalMs"), sampleMs);
        s.setValue(QStringLiteral("timing/sampleTimeoutMs"), sampleTimeoutMs);
        s.setValue(QStringLiteral("timing/commandTimeoutMs"), cmdTimeoutMs);
        s.sync();
        settings = std::make_unique<AppSettings>(dir.filePath(QStringLiteral("settings.ini")));
        ctl = std::make_unique<TestController>(link.get(), db.get(), settings.get());
    }

    bool connect(ConnectionMode mode = ConnectionMode::Usb, const QString &port = QStringLiteral("/dev/ttyACM0"),
                 int baud = 115200)
    {
        SerialProfile p{mode, port, baud};
        link->connectProfile(p);
        return QTest::qWaitFor([this] { return link->state() != TesterLink::State::Opening
                                               && link->state() != TesterLink::State::Identifying; }, 3000)
               && link->isIdentified();
    }

    bool waitPhase(TestController::Phase ph, int ms = 10000)
    {
        return QTest::qWaitFor([this, ph] { return ctl->phase() == ph; }, ms);
    }

    bool runToEnd(int ms = 15000) { return waitPhase(TestController::Phase::Finished, ms); }
};

inline sim::SimConfig quickConfig(TestMode mode, const QString &spec)
{
    sim::SimConfig c;
    c.mode = mode;
    c.steps = sim::parseStepSpec(spec);
    c.rampMs = 200;
    return c;
}

}  // namespace gpt::testing
