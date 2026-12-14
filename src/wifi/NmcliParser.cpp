#include "wifi/NmcliParser.h"

#include <QHash>
#include <algorithm>

namespace gpt::nmcli {

QStringList splitTerse(const QString &line)
{
    QStringList out;
    QString cur;
    for (int i = 0; i < line.size(); ++i) {
        const QChar c = line.at(i);
        if (c == QLatin1Char('\\') && i + 1 < line.size()) {
            cur += line.at(++i);
        } else if (c == QLatin1Char(':')) {
            out << cur;
            cur.clear();
        } else {
            cur += c;
        }
    }
    out << cur;
    return out;
}

QList<WifiNetwork> parseWifiList(const QString &output)
{
    // Un même SSID peut apparaître pour plusieurs points d'accès : on garde
    // le meilleur signal et l'état « en cours d'utilisation ».
    QHash<QString, WifiNetwork> bySsid;
    const QStringList lines = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &line : lines) {
        const QStringList f = splitTerse(line.trimmed());
        if (f.size() < 4) continue;
        WifiNetwork n;
        n.inUse = f.at(0).trimmed() == QLatin1String("*");
        n.ssid = f.at(1);
        n.signal = f.at(2).toInt();
        n.security = f.at(3).trimmed();
        if (n.security == QLatin1String("--")) n.security.clear();
        if (n.ssid.isEmpty()) continue;  // réseau masqué
        auto it = bySsid.find(n.ssid);
        if (it == bySsid.end()) {
            bySsid.insert(n.ssid, n);
        } else {
            it->inUse = it->inUse || n.inUse;
            if (n.signal > it->signal) {
                it->signal = n.signal;
                it->security = n.security;
            }
        }
    }
    QList<WifiNetwork> out = bySsid.values();
    std::sort(out.begin(), out.end(), [](const WifiNetwork &a, const WifiNetwork &b) {
        if (a.inUse != b.inUse) return a.inUse;
        if (a.signal != b.signal) return a.signal > b.signal;
        return a.ssid < b.ssid;
    });
    return out;
}

QString wifiDevice(const QString &output)
{
    const QStringList lines = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &line : lines) {
        const QStringList f = splitTerse(line.trimmed());
        if (f.size() >= 2 && f.at(1) == QLatin1String("wifi")) return f.at(0);
    }
    return QString();
}

}  // namespace gpt::nmcli
