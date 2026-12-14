#include "wifi/WifiManager.h"

#include <QLoggingCategory>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>

#ifdef GPT_HAVE_DBUS
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QUuid>

using NMSettings = QMap<QString, QVariantMap>;
Q_DECLARE_METATYPE(NMSettings)
#endif

Q_LOGGING_CATEGORY(lcWifi, "gpt.wifi")

namespace gpt {

WifiManager::WifiManager(QObject *parent) : QObject(parent)
{
    m_nmcli = QStandardPaths::findExecutable(QStringLiteral("nmcli"));
#ifdef GPT_HAVE_DBUS
    qDBusRegisterMetaType<NMSettings>();
#endif
    m_poll.setInterval(15000);
    connect(&m_poll, &QTimer::timeout, this, &WifiManager::refreshActive);
    if (available()) {
        m_poll.start();
        QTimer::singleShot(0, this, &WifiManager::refreshActive);
    }
}

QVariantList WifiManager::networks() const
{
    QVariantList out;
    for (const WifiNetwork &n : m_networks) {
        out << QVariantMap{{QStringLiteral("ssid"), n.ssid},
                           {QStringLiteral("signal"), n.signal},
                           {QStringLiteral("security"), n.security},
                           {QStringLiteral("inUse"), n.inUse}};
    }
    return out;
}

QString WifiManager::statusText() const
{
    if (!available()) return tr("NetworkManager indisponible");
    if (!m_activeSsid.isEmpty()) return tr("Connecté à %1 (%2 %)").arg(m_activeSsid).arg(m_activeSignal);
    return tr("Non connecté");
}

void WifiManager::runNmcli(const QStringList &args, int timeoutMs, Done done)
{
    auto *p = new QProcess(this);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    p->setProcessEnvironment(env);
    auto *timer = new QTimer(p);
    timer->setSingleShot(true);
    connect(timer, &QTimer::timeout, p, [p] { p->kill(); });
    connect(p, &QProcess::finished, this, [p, done](int code, QProcess::ExitStatus st) {
        const QString out = QString::fromUtf8(p->readAllStandardOutput());
        const QString err = QString::fromUtf8(p->readAllStandardError()).trimmed();
        p->deleteLater();
        done(st == QProcess::NormalExit ? code : -1, out, err);
    });
    connect(p, &QProcess::errorOccurred, this, [p, done](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            p->deleteLater();
            done(-1, QString(), tr("nmcli introuvable"));
        }
    });
    timer->start(timeoutMs);
    // Arguments en liste : aucun passage par un shell.
    p->start(m_nmcli, args);
}

void WifiManager::scan()
{
    if (!available() || m_busy) return;
    m_busy = true;
    m_lastError.clear();
    emit changed();
    runNmcli({QStringLiteral("-t"), QStringLiteral("-f"), QStringLiteral("IN-USE,SSID,SIGNAL,SECURITY"),
              QStringLiteral("device"), QStringLiteral("wifi"), QStringLiteral("list"), QStringLiteral("--rescan"),
              QStringLiteral("yes")},
             30000, [this](int code, const QString &out, const QString &err) {
                 m_busy = false;
                 if (code != 0) {
                     m_lastError = err.isEmpty() ? tr("Recherche impossible") : err;
                 } else {
                     m_networks = nmcli::parseWifiList(out);
                     m_activeSsid.clear();
                     m_activeSignal = 0;
                     for (const WifiNetwork &n : std::as_const(m_networks)) {
                         if (n.inUse) {
                             m_activeSsid = n.ssid;
                             m_activeSignal = n.signal;
                         }
                     }
                 }
                 emit changed();
             });
}

void WifiManager::refreshActive()
{
    if (!available() || m_busy) return;
    runNmcli({QStringLiteral("-t"), QStringLiteral("-f"), QStringLiteral("IN-USE,SSID,SIGNAL,SECURITY"),
              QStringLiteral("device"), QStringLiteral("wifi"), QStringLiteral("list"), QStringLiteral("--rescan"),
              QStringLiteral("no")},
             10000, [this](int code, const QString &out, const QString &) {
                 if (code != 0) return;
                 QString ssid;
                 int signal = 0;
                 for (const WifiNetwork &n : nmcli::parseWifiList(out)) {
                     if (n.inUse) {
                         ssid = n.ssid;
                         signal = n.signal;
                     }
                 }
                 if (ssid != m_activeSsid || signal != m_activeSignal) {
                     m_activeSsid = ssid;
                     m_activeSignal = signal;
                     emit changed();
                 }
             });
}

void WifiManager::finishConnect(bool ok, const QString &message)
{
    m_busy = false;
    m_lastError = ok ? QString() : message;
    emit changed();
    emit connectFinished(ok, message);
    // L'activation peut prendre quelques secondes après l'acceptation.
    QTimer::singleShot(3000, this, &WifiManager::refreshActive);
    QTimer::singleShot(8000, this, &WifiManager::refreshActive);
}

void WifiManager::connectTo(const QString &ssid, const QString &password)
{
    if (!available() || m_busy || ssid.isEmpty()) return;
    m_busy = true;
    m_lastError.clear();
    emit changed();

    QString security;
    for (const WifiNetwork &n : std::as_const(m_networks))
        if (n.ssid == ssid) security = n.security;

    if (password.isEmpty()) {
        // Réseau ouvert ou déjà enregistré dans NetworkManager.
        runNmcli({QStringLiteral("device"), QStringLiteral("wifi"), QStringLiteral("connect"), ssid}, 45000,
                 [this, ssid](int code, const QString &, const QString &err) {
                     if (code == 0) finishConnect(true, tr("Connecté à %1").arg(ssid));
                     else finishConnect(false, err.isEmpty() ? tr("Connexion impossible (mot de passe requis ?)") : err);
                 });
        return;
    }
    connectWithSecret(ssid, password, security);
}

void WifiManager::connectWithSecret(const QString &ssid, const QString &password, const QString &security)
{
#ifdef GPT_HAVE_DBUS
    // 1) interface Wi-Fi ; 2) suppression d'un ancien profil du même nom
    //    (mot de passe changé) ; 3) AddAndActivateConnection via D-Bus.
    runNmcli({QStringLiteral("-t"), QStringLiteral("-f"), QStringLiteral("DEVICE,TYPE,STATE"), QStringLiteral("device")},
             10000, [this, ssid, password, security](int code, const QString &out, const QString &err) {
                 const QString iface = code == 0 ? nmcli::wifiDevice(out) : QString();
                 if (iface.isEmpty()) {
                     finishConnect(false, err.isEmpty() ? tr("Aucune interface Wi-Fi") : err);
                     return;
                 }
                 runNmcli({QStringLiteral("connection"), QStringLiteral("delete"), QStringLiteral("id"), ssid}, 10000,
                          [this, ssid, password, security, iface](int, const QString &, const QString &) {
                              QDBusInterface nm(QStringLiteral("org.freedesktop.NetworkManager"),
                                                QStringLiteral("/org/freedesktop/NetworkManager"),
                                                QStringLiteral("org.freedesktop.NetworkManager"),
                                                QDBusConnection::systemBus());
                              const QDBusReply<QDBusObjectPath> dev =
                                  nm.call(QStringLiteral("GetDeviceByIpIface"), iface);
                              if (!dev.isValid()) {
                                  finishConnect(false, dev.error().message());
                                  return;
                              }
                              const bool sae = security.contains(QLatin1String("WPA3"))
                                               && !security.contains(QLatin1String("WPA2"));
                              NMSettings s;
                              s[QStringLiteral("connection")] = QVariantMap{
                                  {QStringLiteral("id"), ssid},
                                  {QStringLiteral("uuid"), QUuid::createUuid().toString(QUuid::WithoutBraces)},
                                  {QStringLiteral("type"), QStringLiteral("802-11-wireless")},
                                  {QStringLiteral("autoconnect"), true}};
                              s[QStringLiteral("802-11-wireless")] =
                                  QVariantMap{{QStringLiteral("ssid"), ssid.toUtf8()},
                                              {QStringLiteral("mode"), QStringLiteral("infrastructure")}};
                              s[QStringLiteral("802-11-wireless-security")] = QVariantMap{
                                  {QStringLiteral("key-mgmt"), sae ? QStringLiteral("sae") : QStringLiteral("wpa-psk")},
                                  {QStringLiteral("psk"), password}};
                              s[QStringLiteral("ipv4")] = QVariantMap{{QStringLiteral("method"), QStringLiteral("auto")}};
                              s[QStringLiteral("ipv6")] = QVariantMap{{QStringLiteral("method"), QStringLiteral("auto")}};

                              QDBusPendingCall call = nm.asyncCall(QStringLiteral("AddAndActivateConnection"),
                                                                   QVariant::fromValue(s), QVariant::fromValue(dev.value()),
                                                                   QVariant::fromValue(QDBusObjectPath(QStringLiteral("/"))));
                              auto *w = new QDBusPendingCallWatcher(call, this);
                              connect(w, &QDBusPendingCallWatcher::finished, this, [this, ssid](QDBusPendingCallWatcher *w) {
                                  w->deleteLater();
                                  if (w->isError()) {
                                      qCWarning(lcWifi) << "connexion refusée" << w->error().name();
                                      finishConnect(false, w->error().message());
                                  } else {
                                      finishConnect(true, tr("Connexion à %1 en cours…").arg(ssid));
                                  }
                              });
                          });
             });
#else
    Q_UNUSED(password)
    Q_UNUSED(security)
    finishConnect(false, tr("Connexion avec mot de passe indisponible : Qt D-Bus absent (%1).").arg(ssid));
#endif
}

}  // namespace gpt
