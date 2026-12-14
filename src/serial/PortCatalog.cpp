#include "serial/PortCatalog.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QSerialPortInfo>

namespace gpt {

QList<PortEntry> PortCatalog::scan(const QString &byIdDir)
{
    // Correspondance nœud réel -> lien stable by-id.
    QHash<QString, QString> byId;
    const QDir dir(byIdDir);
    if (dir.exists()) {
        const QFileInfoList links = dir.entryInfoList(QDir::System | QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo &fi : links) {
            const QString target = fi.canonicalFilePath();
            if (!target.isEmpty()) byId.insert(target, fi.absoluteFilePath());
        }
    }

    QList<PortEntry> out;
    const auto ports = QSerialPortInfo::availablePorts();
    for (const QSerialPortInfo &info : ports) {
        QStringList desc;
        if (!info.manufacturer().isEmpty()) desc << info.manufacturer();
        if (!info.description().isEmpty() && info.description() != info.manufacturer()) desc << info.description();
        if (!info.serialNumber().isEmpty()) desc << QStringLiteral("S/N %1").arg(info.serialNumber());
        const QString device = info.systemLocation();
        const bool usb = info.hasVendorIdentifier() || device.contains(QLatin1String("ttyUSB"))
                         || device.contains(QLatin1String("ttyACM"));

        const QString stable = byId.value(QFileInfo(device).canonicalFilePath());
        if (!stable.isEmpty()) {
            PortEntry e;
            e.path = stable;
            e.device = device;
            e.description = desc.join(QStringLiteral(" · "));
            e.stable = true;
            e.usb = usb;
            out << e;
        }
        PortEntry e;
        e.path = device;
        e.device = device;
        e.description = desc.join(QStringLiteral(" · "));
        e.usb = usb;
        out << e;
    }
    return out;
}

}  // namespace gpt
