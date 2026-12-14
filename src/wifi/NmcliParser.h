#pragma once

#include <QList>
#include <QString>
#include <QStringList>

namespace gpt {

struct WifiNetwork {
    QString ssid;
    int signal = 0;
    QString security;
    bool inUse = false;
};

// Décodage de la sortie « nmcli -t » (champs séparés par « : », « \: » échappé).
namespace nmcli {
QStringList splitTerse(const QString &line);
QList<WifiNetwork> parseWifiList(const QString &output);  // -f IN-USE,SSID,SIGNAL,SECURITY
QString wifiDevice(const QString &output);                // -f DEVICE,TYPE,STATE device
}  // namespace nmcli

}  // namespace gpt
