#include "settings/AppSettings.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

namespace gpt {

// QSettings lit une valeur INI non quotée contenant une virgule (« 1,2 »,
// « {1,64} ») comme une liste : on la recompose en chaîne.
static QString textValue(const QSettings &s, const QString &key, const QString &def = QString())
{
    const QVariant v = s.value(key, def);
    if (v.metaType().id() == QMetaType::QStringList) return v.toStringList().join(QLatin1Char(','));
    return v.toString();
}

AppSettings::AppSettings(const QString &iniPath, QObject *parent) : QObject(parent)
{
    if (iniPath.isEmpty()) {
        m_settings = std::make_unique<QSettings>(QSettings::IniFormat, QSettings::UserScope,
                                                 QStringLiteral("Gpt9803Pilot"), QStringLiteral("gpt9803-pilot"));
    } else {
        QDir().mkpath(QFileInfo(iniPath).absolutePath());
        m_settings = std::make_unique<QSettings>(iniPath, QSettings::IniFormat);
    }
}

QString AppSettings::filePath() const { return m_settings->fileName(); }

void AppSettings::setLastError(const QString &e)
{
    m_lastError = e;
    emit lastErrorChanged();
}

void AppSettings::protectFile()
{
    m_settings->sync();
    // Le fichier peut contenir le secret d'API : lecture réservée au propriétaire.
    QFile::setPermissions(m_settings->fileName(), QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}

// ---------------------------------------------------------------- Profils

SerialProfile AppSettings::profile(ConnectionMode mode) const
{
    SerialProfile p;
    p.mode = mode;
    if (mode == ConnectionMode::Usb) {
        p.portName = m_settings->value(QStringLiteral("tester/usb/port"), QStringLiteral("/dev/ttyACM0")).toString();
        p.baudRate = kUsbBaudRate;
    } else {
        p.portName = m_settings->value(QStringLiteral("tester/rs232/port"), QStringLiteral("/dev/ttyUSB0")).toString();
        p.baudRate = m_settings->value(QStringLiteral("tester/rs232/baud"), 9600).toInt();
        if (!rs232BaudRates().contains(p.baudRate)) p.baudRate = 9600;
    }
    return p;
}

void AppSettings::saveProfile(const SerialProfile &p)
{
    if (p.mode == ConnectionMode::Usb) {
        m_settings->setValue(QStringLiteral("tester/usb/port"), p.portName);
    } else {
        m_settings->setValue(QStringLiteral("tester/rs232/port"), p.portName);
        m_settings->setValue(QStringLiteral("tester/rs232/baud"), p.baudRate);
    }
    m_settings->sync();
    emit profilesChanged();
}

ConnectionMode AppSettings::activeMode() const
{
    return connectionModeFromString(m_settings->value(QStringLiteral("tester/activeMode"), QStringLiteral("USB")).toString());
}

void AppSettings::setActiveMode(ConnectionMode m)
{
    m_settings->setValue(QStringLiteral("tester/activeMode"), codeOf(m));
    m_settings->sync();
    emit profilesChanged();
}

QString AppSettings::expectedModel() const
{
    return m_settings->value(QStringLiteral("tester/expectedModel"), QStringLiteral("GPT-9803")).toString();
}

// ---------------------------------------------------------------- Programme

ProgramConfig AppSettings::program() const
{
    ProgramConfig p;
    p.mode = testModeFromString(m_settings->value(QStringLiteral("program/mode"), QStringLiteral("MANU")).toString());
    p.programId = textValue(*m_settings, QStringLiteral("program/programId"));
    p.programSource = m_settings->value(QStringLiteral("program/source"), QStringLiteral("OPERATOR_CONFIG")).toString();
    p.expectedSteps = parseSteps(textValue(*m_settings, QStringLiteral("program/expectedSteps"), QStringLiteral("1")));
    p.autoLiveQuery = m_settings->value(QStringLiteral("program/autoLiveQuery"), QStringLiteral("STEP_SCAN")).toString();
    p.voltageFieldIsMeasured = m_settings->value(QStringLiteral("program/voltageFieldIsMeasured"), true).toBool();
    p.acceptIdenticalResults = m_settings->value(QStringLiteral("program/acceptIdenticalResults"), false).toBool();
    return p;
}

QString AppSettings::objectIdPattern() const
{
    return textValue(*m_settings, QStringLiteral("program/objectIdPattern"), QStringLiteral("^[A-Za-z0-9._/-]{1,64}$"));
}

void AppSettings::setProgram(const ProgramConfig &p)
{
    m_settings->setValue(QStringLiteral("program/mode"), codeOf(p.mode));
    m_settings->setValue(QStringLiteral("program/programId"), p.programId);
    m_settings->setValue(QStringLiteral("program/source"), p.programSource);
    m_settings->setValue(QStringLiteral("program/expectedSteps"), formatSteps(p.expectedSteps));
    m_settings->setValue(QStringLiteral("program/autoLiveQuery"), p.autoLiveQuery);
    m_settings->setValue(QStringLiteral("program/voltageFieldIsMeasured"), p.voltageFieldIsMeasured);
    m_settings->setValue(QStringLiteral("program/acceptIdenticalResults"), p.acceptIdenticalResults);
    m_settings->sync();
    emit programChanged();
}

bool AppSettings::saveProgram(const QString &mode, const QString &programId, const QString &steps,
                              const QString &autoLiveQuery, bool voltageFieldIsMeasured, bool acceptIdenticalResults)
{
    ProgramConfig p;
    p.mode = testModeFromString(mode);
    p.programId = programId.trimmed();
    p.programSource = QStringLiteral("OPERATOR_CONFIG");
    bool ok = true;
    p.expectedSteps = parseSteps(steps, &ok);
    if (p.mode == TestMode::Auto && (!ok || p.expectedSteps.isEmpty())) {
        setLastError(tr("Étapes attendues invalides : saisir des numéros séparés par des virgules (ex. 1,2)."));
        return false;
    }
    if (p.mode == TestMode::Manu && p.expectedSteps.isEmpty()) p.expectedSteps = {1};
    p.autoLiveQuery = autoLiveQuery == QLatin1String("MEAS") ? QStringLiteral("MEAS") : QStringLiteral("STEP_SCAN");
    p.voltageFieldIsMeasured = voltageFieldIsMeasured;
    p.acceptIdenticalResults = acceptIdenticalResults;
    setProgram(p);
    setLastError(QString());
    return true;
}

// ---------------------------------------------------------------- Cloud

CloudConfig AppSettings::cloud() const
{
    CloudConfig c;
    c.enabled = m_settings->value(QStringLiteral("cloud/enabled"), false).toBool();
    c.url = textValue(*m_settings, QStringLiteral("cloud/url"));
    c.authType = m_settings->value(QStringLiteral("cloud/authType"), QStringLiteral("NONE")).toString().toUpper();
    c.authHeaderName = m_settings->value(QStringLiteral("cloud/authHeaderName"), QStringLiteral("X-Api-Key")).toString();
    c.authSecret = textValue(*m_settings, QStringLiteral("cloud/authSecret"));
    c.timeoutMs = m_settings->value(QStringLiteral("cloud/timeoutMs"), 15000).toInt();
    c.allowInsecureHttp = m_settings->value(QStringLiteral("cloud/allowInsecureHttp"), false).toBool();
    return c;
}

void AppSettings::setCloud(const CloudConfig &c)
{
    m_settings->setValue(QStringLiteral("cloud/enabled"), c.enabled);
    m_settings->setValue(QStringLiteral("cloud/url"), c.url);
    m_settings->setValue(QStringLiteral("cloud/authType"), c.authType);
    m_settings->setValue(QStringLiteral("cloud/authHeaderName"), c.authHeaderName);
    m_settings->setValue(QStringLiteral("cloud/authSecret"), c.authSecret);
    m_settings->setValue(QStringLiteral("cloud/timeoutMs"), c.timeoutMs);
    m_settings->setValue(QStringLiteral("cloud/allowInsecureHttp"), c.allowInsecureHttp);
    protectFile();
    emit cloudChanged();
}

bool AppSettings::saveCloud(bool enabled, const QString &url, const QString &authType, const QString &headerName,
                            const QString &secret, bool clearSecret)
{
    CloudConfig c = cloud();
    const QUrl u(url.trimmed(), QUrl::StrictMode);
    if (enabled) {
        if (!u.isValid() || u.host().isEmpty()) {
            setLastError(tr("URL invalide."));
            return false;
        }
        if (u.scheme() != QLatin1String("https") && !(c.allowInsecureHttp && u.scheme() == QLatin1String("http"))) {
            setLastError(tr("L'URL doit commencer par https://"));
            return false;
        }
    }
    const QString type = authType.toUpper();
    if (type != QLatin1String("NONE") && type != QLatin1String("BEARER") && type != QLatin1String("HEADER")) {
        setLastError(tr("Type d'authentification inconnu."));
        return false;
    }
    static const QRegularExpression headerRe(QStringLiteral("^[A-Za-z0-9-]{1,64}$"));
    if (type == QLatin1String("HEADER") && !headerRe.match(headerName.trimmed()).hasMatch()) {
        setLastError(tr("Nom d'en-tête invalide."));
        return false;
    }
    c.enabled = enabled;
    c.url = url.trimmed();
    c.authType = type;
    c.authHeaderName = headerName.trimmed();
    if (clearSecret) c.authSecret.clear();
    else if (!secret.isEmpty()) c.authSecret = secret;
    setCloud(c);
    setLastError(QString());
    return true;
}

TimingConfig AppSettings::timing() const
{
    TimingConfig t;
    t.sampleIntervalMs = qBound(200, m_settings->value(QStringLiteral("timing/sampleIntervalMs"), 1000).toInt(), 10000);
    t.sampleTimeoutMs = qBound(100, m_settings->value(QStringLiteral("timing/sampleTimeoutMs"), 800).toInt(),
                               t.sampleIntervalMs - 50);
    t.commandTimeoutMs = qBound(200, m_settings->value(QStringLiteral("timing/commandTimeoutMs"), 1500).toInt(), 10000);
    t.identifyTimeoutMs = qBound(200, m_settings->value(QStringLiteral("timing/identifyTimeoutMs"), 1500).toInt(), 10000);
    t.lossThreshold = qBound(1, m_settings->value(QStringLiteral("timing/lossThreshold"), 3).toInt(), 20);
    return t;
}

QString AppSettings::databasePath() const
{
    const QString configured = m_settings->value(QStringLiteral("storage/databasePath")).toString();
    if (!configured.isEmpty()) return configured;
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/gpt9803.sqlite");
}

}  // namespace gpt
