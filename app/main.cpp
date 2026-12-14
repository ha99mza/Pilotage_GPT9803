// Pilotage du testeur électrique GW Instek GPT-9803 — poste Linux tactile 1024 × 600.

#include "SimDevice.h"
#include "SimTransport.h"
#include "cloud/CloudClient.h"
#include "cloud/SyncManager.h"
#include "device/TesterLink.h"
#include "settings/AppSettings.h"
#include "storage/Database.h"
#include "test/TestController.h"
#include "ui/ConnectionController.h"
#include "ui/HistoryModel.h"
#include "wifi/WifiManager.h"

#include <QCommandLineParser>
#include <QDir>
#include <QImage>
#include <QFont>

#include <functional>
#include <vector>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>

using namespace gpt;

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("Gpt9803Pilot"));
    QCoreApplication::setApplicationName(QStringLiteral("gpt9803-pilot"));
    QCoreApplication::setApplicationVersion(QStringLiteral(PROJECT_VERSION_STRING));
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    QCommandLineParser p;
    p.setApplicationDescription(QStringLiteral("Pilotage du testeur GW Instek GPT-9803"));
    p.addHelpOption();
    p.addVersionOption();
    QCommandLineOption configOpt(QStringLiteral("config"), QStringLiteral("Fichier de réglages INI."),
                                 QStringLiteral("fichier"));
    QCommandLineOption dbOpt(QStringLiteral("db"), QStringLiteral("Base SQLite (remplace storage/databasePath)."),
                             QStringLiteral("fichier"));
    QCommandLineOption fullOpt(QStringLiteral("fullscreen"), QStringLiteral("Plein écran (poste opérateur)."));
    QCommandLineOption simOpt(QStringLiteral("simulator"),
                              QStringLiteral("Testeur simulé intégré, sans port série (démonstration)."));
    QCommandLineOption simModeOpt(QStringLiteral("sim-mode"), QStringLiteral("Mode du simulateur : MANU ou AUTO."),
                                  QStringLiteral("mode"), QStringLiteral("MANU"));
    QCommandLineOption simStepsOpt(QStringLiteral("sim-steps"), QStringLiteral("Étapes du simulateur."),
                                   QStringLiteral("spec"), QStringLiteral("ACW:1000:5:PASS"));
    QCommandLineOption smokeOpt(QStringLiteral("smoke-test"),
                                QStringLiteral("Charge l'interface puis quitte (vérification automatique)."));
    QCommandLineOption shotOpt(QStringLiteral("screenshots"),
                               QStringLiteral("Capture chaque écran en PNG dans ce dossier puis quitte (documentation)."),
                               QStringLiteral("dossier"));
    p.addOptions({configOpt, dbOpt, fullOpt, simOpt, simModeOpt, simStepsOpt, smokeOpt, shotOpt});
    p.process(app);

    // Hors écran, Qt choisit une police arbitraire : on fixe celle du système.
    if (p.isSet(shotOpt) && QGuiApplication::platformName() == QLatin1String("offscreen")) {
#ifdef Q_OS_WIN
        app.setFont(QFont(QStringLiteral("Segoe UI")));
#else
        app.setFont(QFont(QStringLiteral("DejaVu Sans")));
#endif
    }

    AppSettings settings(p.value(configOpt));

    Database db;
    const QString dbPath = p.isSet(dbOpt) ? p.value(dbOpt) : settings.databasePath();
    if (!db.open(dbPath)) qCritical() << "Base locale indisponible :" << db.lastError();
    // Essais restés actifs lors d'une coupure : marqués interrompus, relevés conservés.
    db.recoverInterrupted();

    const TimingConfig timing = settings.timing();
    TesterLink link;
    link.setExpectedModel(settings.expectedModel());
    link.setIdentifyTimeoutMs(timing.identifyTimeoutMs);
    link.setLossThreshold(timing.lossThreshold);

    std::unique_ptr<sim::SimDevice> simDevice;
    if (p.isSet(simOpt)) {
        sim::SimConfig cfg;
        cfg.mode = testModeFromString(p.value(simModeOpt));
        cfg.steps = sim::parseStepSpec(p.value(simStepsOpt));
        if (cfg.steps.isEmpty()) cfg.steps = {sim::SimStep{}};
        simDevice = std::make_unique<sim::SimDevice>(cfg);
        link.setTransportFactory([dev = simDevice.get()](const SerialProfile &prof) {
            return std::make_unique<sim::SimTransport>(dev, prof.portName);
        });
        qInfo() << "Mode simulation : aucun port série n'est ouvert.";
    }

    TestController testCtl(&link, &db, &settings);
    ConnectionController connection(&link, &settings, &testCtl);
    QNetworkAccessManager nam;
    CloudClient cloud(&nam);
    SyncManager sync(&db, &cloud, &settings);
    WifiManager wifi;
    HistoryModel history(&db);

    // Un essai terminé est transmis dès que possible, sans bloquer le suivant.
    QObject::connect(&testCtl, &TestController::testFinished, &sync, &SyncManager::kick);

    // Évolution prévue : un détecteur de fermeture de relais appellera
    //   testCtl.requestStart(TestController::StartSource::RelayContact);
    // qui applique les mêmes contrôles que le bouton « Démarrer ».

    qmlRegisterSingletonInstance("Gpt9803.Backend", 1, 0, "TestCtl", &testCtl);
    qmlRegisterSingletonInstance("Gpt9803.Backend", 1, 0, "Tester", &connection);
    qmlRegisterSingletonInstance("Gpt9803.Backend", 1, 0, "Sync", &sync);
    qmlRegisterSingletonInstance("Gpt9803.Backend", 1, 0, "Wifi", &wifi);
    qmlRegisterSingletonInstance("Gpt9803.Backend", 1, 0, "History", &history);
    qmlRegisterSingletonInstance("Gpt9803.Backend", 1, 0, "Settings", &settings);
    qmlRegisterSingletonInstance("Gpt9803.Backend", 1, 0, "Storage", &db);

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("appFullScreen"), p.isSet(fullOpt));
    engine.rootContext()->setContextProperty(QStringLiteral("appSimulated"), p.isSet(simOpt));
    int qmlWarnings = 0;
    QObject::connect(&engine, &QQmlApplicationEngine::warnings, [&](const QList<QQmlError> &w) {
        qmlWarnings += static_cast<int>(w.size());
        for (const auto &e : w) qWarning().noquote() << e.toString();
    });
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); },
                     Qt::QueuedConnection);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Gpt9803/Main.qml")));
    if (engine.rootObjects().isEmpty()) return 1;

    if (p.isSet(smokeOpt)) {
        QTimer::singleShot(1500, &app, [&] {
            qInfo() << "smoke-test : avertissements QML =" << qmlWarnings;
            QCoreApplication::exit(qmlWarnings == 0 ? 0 : 3);
        });
    }

    if (p.isSet(shotOpt)) {
        // Scénario de captures : écrans au repos, essai en cours, essai terminé,
        // historique et onglets de Réglages. Utilisé pour la documentation.
        const QString dir = p.value(shotOpt);
        QDir().mkpath(dir);
        auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        auto show = [win](int page, int tab = 0) {
            win->setProperty("currentPage", page);
            if (QObject *o = win->findChild<QObject *>(QStringLiteral("settingsPage"))) o->setProperty("tab", tab);
        };
        auto shot = [win, dir](const char *name) {
            win->grabWindow().save(dir + QLatin1Char('/') + QLatin1String(name) + QStringLiteral(".png"));
        };
        using Step = std::pair<int, std::function<void()>>;  // délai avant l'action (ms), action
        auto steps = std::make_shared<std::vector<Step>>(std::vector<Step>{
            {1500, [&] { show(0); }},
            {600, [&] { shot("1-test-repos");
                 // Comme un scan : le champ reçoit l'ID, puis Entrée le valide.
                 if (QObject *f = win->findChild<QObject *>(QStringLiteral("objectIdField")))
                     f->setProperty("text", QStringLiteral("00051487"));
                 testCtl.submitObjectId(QStringLiteral("00051487")); }},
            {600, [&] { shot("2-test-id-pret"); testCtl.startFromOperator(); }},
            {3200, [&] { shot("3-test-en-cours"); }},
            {6000, [&] { shot("4-test-termine"); }},
            {200, [&] { show(1); }},
            {800, [&] {
                 if (QObject *h = win->findChild<QObject *>(QStringLiteral("historyPage")))
                     h->setProperty("selectedId", testCtl.testId());
             }},
            {800, [&] { shot("5-historique"); show(2, 0); }},
            {800, [&] { shot("6-reglages-testeur"); show(2, 1); }},
            {800, [&] { shot("7-reglages-programme"); show(2, 2); }},
            {800, [&] { shot("8-reglages-cloud"); show(2, 3); }},
            {800, [&] { shot("9-reglages-wifi"); QCoreApplication::quit(); }},
        });
        auto index = std::make_shared<std::size_t>(0);
        auto next = std::make_shared<std::function<void()>>();
        *next = [steps, index, next, &app] {
            if (*index >= steps->size()) return;
            const Step &st = steps->at(*index);
            QTimer::singleShot(st.first, &app, [steps, index, next] {
                steps->at((*index)++).second();
                (*next)();
            });
        };
        (*next)();
    }

    // Restauration du profil actif et identification (*IDN? uniquement).
    connection.restore();
    sync.kick();

    return app.exec();
}
