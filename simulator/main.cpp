// Simulateur autonome du GW Instek GPT-9803.
//
//   gpt9803-sim --pty --link /tmp/gpt9803 --mode AUTO --steps "ACW:1000:3:PASS,IR:500:2:PASS"
//       crée un pseudo-terminal (Linux) ; l'application s'y connecte en saisissant
//       /tmp/gpt9803 comme port.
//   gpt9803-sim --serial /dev/ttyUSB1 --baud 9600
//       répond sur un vrai port (null-modem vers le port testé par l'application).
//
// Commandes au clavier (stdin) : help, status, start, stop, mute, unmute,
// delay <ms>, drop <n>, fail <étape>, pass <étape>, quit.

#include "SimDevice.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QFile>
#include <QSerialPort>
#include <QSocketNotifier>
#include <QTextStream>
#include <QThread>

#include <iostream>
#include <string>

#ifdef Q_OS_UNIX
#include <fcntl.h>
#include <stdlib.h>
#include <termios.h>
#include <unistd.h>
#endif

using namespace gpt;
using namespace gpt::sim;

namespace {

QTextStream &out()
{
    static QTextStream s(stdout);
    return s;
}

// Lecture des commandes opérateur sur stdin, hors du fil principal.
class StdinReader : public QThread
{
    Q_OBJECT
public:
    using QThread::QThread;
signals:
    void line(const QString &l);

protected:
    void run() override
    {
        std::string l;
        while (std::getline(std::cin, l)) emit line(QString::fromStdString(l));
    }
};

#ifdef Q_OS_UNIX
class PtyEndpoint : public QObject
{
public:
    explicit PtyEndpoint(SimDevice *dev, QObject *parent = nullptr) : QObject(parent), m_dev(dev) {}
    ~PtyEndpoint() override
    {
        if (!m_link.isEmpty()) ::unlink(m_link.toLocal8Bit().constData());
        if (m_slave >= 0) ::close(m_slave);
        if (m_master >= 0) ::close(m_master);
    }

    bool open(const QString &link)
    {
        m_master = ::posix_openpt(O_RDWR | O_NOCTTY);
        if (m_master < 0 || ::grantpt(m_master) != 0 || ::unlockpt(m_master) != 0) return false;
        const char *name = ::ptsname(m_master);
        if (!name) return false;
        m_slaveName = QString::fromLocal8Bit(name);
        // Le côté esclave reste ouvert : pas d'erreur EIO quand l'application se déconnecte.
        m_slave = ::open(name, O_RDWR | O_NOCTTY);
        if (m_slave >= 0) {
            termios t{};
            ::tcgetattr(m_slave, &t);
            ::cfmakeraw(&t);
            ::tcsetattr(m_slave, TCSANOW, &t);
        }
        termios mt{};
        ::tcgetattr(m_master, &mt);
        ::cfmakeraw(&mt);
        ::tcsetattr(m_master, TCSANOW, &mt);
        ::fcntl(m_master, F_SETFL, ::fcntl(m_master, F_GETFL) | O_NONBLOCK);

        if (!link.isEmpty()) {
            ::unlink(link.toLocal8Bit().constData());
            if (::symlink(name, link.toLocal8Bit().constData()) == 0) m_link = link;
        }
        auto *n = new QSocketNotifier(m_master, QSocketNotifier::Read, this);
        connect(n, &QSocketNotifier::activated, this, [this] {
            char buf[512];
            for (;;) {
                const ssize_t r = ::read(m_master, buf, sizeof buf);
                if (r <= 0) break;
                m_dev->feed(QByteArray(buf, static_cast<int>(r)));
            }
        });
        connect(m_dev, &SimDevice::output, this, [this](const QByteArray &b) {
            const ssize_t w = ::write(m_master, b.constData(), static_cast<size_t>(b.size()));
            Q_UNUSED(w)
        });
        return true;
    }
    QString slaveName() const { return m_slaveName; }

private:
    SimDevice *m_dev;
    int m_master = -1;
    int m_slave = -1;
    QString m_slaveName;
    QString m_link;
};
#endif

}  // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("gpt9803-sim"));

    QCommandLineParser p;
    p.setApplicationDescription(QStringLiteral("Simulateur du testeur GW Instek GPT-9803"));
    p.addHelpOption();
    QCommandLineOption ptyOpt(QStringLiteral("pty"), QStringLiteral("Crée un pseudo-terminal (Linux)."));
    QCommandLineOption linkOpt(QStringLiteral("link"), QStringLiteral("Lien symbolique vers le pseudo-terminal."),
                               QStringLiteral("chemin"));
    QCommandLineOption serialOpt(QStringLiteral("serial"), QStringLiteral("Répond sur ce port série réel."),
                                 QStringLiteral("port"));
    QCommandLineOption baudOpt(QStringLiteral("baud"), QStringLiteral("Débit du port réel (défaut 115200)."),
                               QStringLiteral("bauds"), QStringLiteral("115200"));
    QCommandLineOption modeOpt(QStringLiteral("mode"), QStringLiteral("MANU ou AUTO."), QStringLiteral("mode"),
                               QStringLiteral("MANU"));
    QCommandLineOption stepsOpt(QStringLiteral("steps"),
                                QStringLiteral("Étapes TYPE:V:DURÉE_S:PASS|FAIL[:HOLD],... (défaut ACW:1000:3:PASS)."),
                                QStringLiteral("spec"), QStringLiteral("ACW:1000:3:PASS"));
    QCommandLineOption idnOpt(QStringLiteral("idn"), QStringLiteral("Réponse à *IDN?."), QStringLiteral("texte"),
                              QStringLiteral("GW-INSTEK,GPT-9803,SIM000123,V1.02"));
    QCommandLineOption keepOpt(QStringLiteral("keep-results"),
                               QStringLiteral("Ne pas effacer les résultats au démarrage d'un essai."));
    QCommandLineOption lfOpt(QStringLiteral("accept-lf"), QStringLiteral("Accepter les commandes terminées par LF seul."));
    QCommandLineOption fragOpt(QStringLiteral("fragment"), QStringLiteral("Découpe les réponses en morceaux de N octets."),
                               QStringLiteral("N"), QStringLiteral("0"));
    QCommandLineOption delayOpt(QStringLiteral("delay"), QStringLiteral("Délai de réponse supplémentaire (ms)."),
                                QStringLiteral("ms"), QStringLiteral("0"));
    QCommandLineOption verboseOpt(QStringLiteral("verbose"), QStringLiteral("Affiche les échanges."));
    p.addOptions({ptyOpt, linkOpt, serialOpt, baudOpt, modeOpt, stepsOpt, idnOpt, keepOpt, lfOpt, fragOpt, delayOpt,
                  verboseOpt});
    p.process(app);

    SimConfig cfg;
    QString err;
    cfg.steps = parseStepSpec(p.value(stepsOpt), &err);
    if (cfg.steps.isEmpty()) {
        out() << "Erreur : " << err << Qt::endl;
        return 2;
    }
    cfg.mode = testModeFromString(p.value(modeOpt));
    cfg.idn = p.value(idnOpt).toLatin1();
    cfg.clearResultsOnStart = !p.isSet(keepOpt);
    cfg.requireCrLf = !p.isSet(lfOpt);
    cfg.fragmentBytes = p.value(fragOpt).toInt();
    SimDevice dev(cfg);
    dev.setExtraDelayMs(p.value(delayOpt).toInt());
    if (p.isSet(verboseOpt)) QObject::connect(&dev, &SimDevice::log, [](const QString &l) { out() << l << Qt::endl; });

    QSerialPort serial;
#ifdef Q_OS_UNIX
    PtyEndpoint pty(&dev);
#endif
    if (p.isSet(serialOpt)) {
        serial.setPortName(p.value(serialOpt));
        serial.setBaudRate(p.value(baudOpt).toInt());
        serial.setDataBits(QSerialPort::Data8);
        serial.setParity(QSerialPort::NoParity);
        serial.setStopBits(QSerialPort::OneStop);
        serial.setFlowControl(QSerialPort::NoFlowControl);
        if (!serial.open(QIODevice::ReadWrite)) {
            out() << "Ouverture de " << serial.portName() << " impossible : " << serial.errorString() << Qt::endl;
            return 1;
        }
        QObject::connect(&serial, &QSerialPort::readyRead, [&] { dev.feed(serial.readAll()); });
        QObject::connect(&dev, &SimDevice::output, [&](const QByteArray &b) { serial.write(b); });
        out() << "Simulateur GPT-9803 sur " << serial.portName() << " à " << serial.baudRate() << " bauds 8N1" << Qt::endl;
    } else if (p.isSet(ptyOpt)) {
#ifdef Q_OS_UNIX
        if (!pty.open(p.value(linkOpt))) {
            out() << "Création du pseudo-terminal impossible" << Qt::endl;
            return 1;
        }
        out() << "Simulateur GPT-9803 prêt sur " << pty.slaveName();
        if (p.isSet(linkOpt)) out() << " (lien " << p.value(linkOpt) << ")";
        out() << Qt::endl;
#else
        out() << "--pty n'est disponible que sous Linux ; utiliser --serial avec com0com." << Qt::endl;
        return 2;
#endif
    } else {
        p.showHelp(2);
    }
    out() << "Mode " << codeOf(cfg.mode) << ", " << cfg.steps.size() << " étape(s). Taper « help »." << Qt::endl;

    StdinReader reader;
    QObject::connect(&reader, &StdinReader::line, &app, [&](const QString &l) {
        const QStringList a = l.trimmed().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (a.isEmpty()) return;
        const QString c = a.first().toLower();
        const int arg = a.size() > 1 ? a.at(1).toInt() : 0;
        if (c == QLatin1String("help")) {
            out() << "status | start | stop | mute | unmute | delay <ms> | drop <n> | fail <étape> | pass <étape> | quit"
                  << Qt::endl;
        } else if (c == QLatin1String("status")) {
            out() << (dev.isHolding() ? "HOLD" : dev.isRunning() ? "EN COURS" : "REPOS") << ", étape "
                  << dev.currentStepIndex() + 1 << ", muet=" << dev.isMuted() << ", démarrages reçus="
                  << dev.startCommandCount() << Qt::endl;
        } else if (c == QLatin1String("start")) {
            dev.pressStart();
        } else if (c == QLatin1String("stop")) {
            dev.pressStop();
        } else if (c == QLatin1String("mute")) {
            dev.setMuted(true);
        } else if (c == QLatin1String("unmute")) {
            dev.setMuted(false);
        } else if (c == QLatin1String("delay")) {
            dev.setExtraDelayMs(arg);
        } else if (c == QLatin1String("drop")) {
            dev.setDropEveryN(arg);
        } else if (c == QLatin1String("fail")) {
            dev.setFailStep(arg - 1, true);
        } else if (c == QLatin1String("pass")) {
            dev.setFailStep(arg - 1, false);
        } else if (c == QLatin1String("quit")) {
            app.quit();
        } else {
            out() << "commande inconnue" << Qt::endl;
        }
    });
    QObject::connect(&reader, &QThread::finished, &app, [] {});
    reader.start();
    const int rc = app.exec();
    reader.terminate();
    reader.wait(500);
    return rc;
}

#include "main.moc"
