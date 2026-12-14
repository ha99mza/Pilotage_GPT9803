#pragma once

#include "wifi/NmcliParser.h"

#include <QObject>
#include <QTimer>
#include <QVariantList>

#include <functional>

namespace gpt {

// Réglages Wi-Fi via NetworkManager.
//  - recherche et état actif : nmcli, arguments passés en liste (QProcess) ;
//  - connexion avec mot de passe : D-Bus AddAndActivateConnection, pour que
//    le mot de passe n'apparaisse jamais dans une ligne de commande.
// NetworkManager stocke les identifiants. Droits polkit nécessaires : voir
// config/50-gpt9803-wifi.rules.
class WifiManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QVariantList networks READ networks NOTIFY changed)
    Q_PROPERTY(QString activeSsid READ activeSsid NOTIFY changed)
    Q_PROPERTY(int activeSignal READ activeSignal NOTIFY changed)
    Q_PROPERTY(bool connected READ connected NOTIFY changed)
    Q_PROPERTY(QString statusText READ statusText NOTIFY changed)
    Q_PROPERTY(QString lastError READ lastError NOTIFY changed)

public:
    explicit WifiManager(QObject *parent = nullptr);

    bool available() const { return !m_nmcli.isEmpty(); }
    bool busy() const { return m_busy; }
    QVariantList networks() const;
    QString activeSsid() const { return m_activeSsid; }
    int activeSignal() const { return m_activeSignal; }
    bool connected() const { return !m_activeSsid.isEmpty(); }
    QString statusText() const;
    QString lastError() const { return m_lastError; }

    Q_INVOKABLE void scan();
    Q_INVOKABLE void refreshActive();
    Q_INVOKABLE void connectTo(const QString &ssid, const QString &password);

signals:
    void changed();
    void connectFinished(bool ok, const QString &message);

private:
    using Done = std::function<void(int exitCode, const QString &out, const QString &err)>;
    void runNmcli(const QStringList &args, int timeoutMs, Done done);
    void connectWithSecret(const QString &ssid, const QString &password, const QString &security);
    void finishConnect(bool ok, const QString &message);

    QString m_nmcli;
    bool m_busy = false;
    QList<WifiNetwork> m_networks;
    QString m_activeSsid;
    int m_activeSignal = 0;
    QString m_lastError;
    QTimer m_poll;
};

}  // namespace gpt
