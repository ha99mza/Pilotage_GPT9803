// Décodage de la sortie de nmcli (mode terse).
#include "wifi/NmcliParser.h"

#include <QTest>

using namespace gpt;

class TstNmcli : public QObject
{
    Q_OBJECT
private slots:
    void splitWithEscapes()
    {
        QCOMPARE(nmcli::splitTerse(QStringLiteral("*:Atelier\\:B:72:WPA2")),
                 (QStringList{QStringLiteral("*"), QStringLiteral("Atelier:B"), QStringLiteral("72"), QStringLiteral("WPA2")}));
        QCOMPARE(nmcli::splitTerse(QStringLiteral(" :a\\\\b::")),
                 (QStringList{QStringLiteral(" "), QStringLiteral("a\\b"), QString(), QString()}));
    }

    void wifiList()
    {
        const QString out = QStringLiteral(
            " :Atelier:54:WPA2\n"
            "*:Atelier:81:WPA2\n"
            " :Invités:40:\n"
            " ::30:WPA2\n"
            " :Bureau 2:67:WPA1 WPA2\n");
        const auto nets = nmcli::parseWifiList(out);
        QCOMPARE(nets.size(), 3);                 // doublon fusionné, réseau masqué ignoré
        QCOMPARE(nets[0].ssid, QStringLiteral("Atelier"));
        QVERIFY(nets[0].inUse);
        QCOMPARE(nets[0].signal, 81);
        QCOMPARE(nets[1].ssid, QStringLiteral("Bureau 2"));
        QCOMPARE(nets[2].ssid, QStringLiteral("Invités"));
        QVERIFY(nets[2].security.isEmpty());
    }

    void device()
    {
        QCOMPARE(nmcli::wifiDevice(QStringLiteral("eth0:ethernet:connected\nwlan0:wifi:disconnected\nlo:loopback:unmanaged\n")),
                 QStringLiteral("wlan0"));
        QVERIFY(nmcli::wifiDevice(QStringLiteral("eth0:ethernet:connected\n")).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TstNmcli)
#include "tst_nmcli.moc"
