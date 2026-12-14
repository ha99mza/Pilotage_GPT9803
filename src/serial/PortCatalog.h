#pragma once

#include <QList>
#include <QString>

namespace gpt {

struct PortEntry {
    QString path;         // chemin à utiliser pour ouvrir le port
    QString device;       // nœud /dev/tty* réel
    QString description;  // fabricant, produit, numéro de série USB
    bool stable = false;  // true pour un chemin /dev/serial/by-id/
    bool usb = false;     // vrai pour ttyACM/ttyUSB
};

// Recense les ports série Linux. Pour chaque port USB, le chemin stable
// /dev/serial/by-id/ est proposé en premier lorsqu'il existe.
class PortCatalog
{
public:
    static QList<PortEntry> scan(const QString &byIdDir = QStringLiteral("/dev/serial/by-id"));
};

}  // namespace gpt
