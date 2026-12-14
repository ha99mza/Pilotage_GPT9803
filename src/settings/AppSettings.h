#pragma once

#include "core/Types.h"
#include "serial/SerialTransport.h"

#include <QObject>
#include <QSettings>

#include <memory>

namespace gpt {

struct ProgramConfig {
    TestMode mode = TestMode::Manu;
    QString programId;               // ex. « 003 », sans les numéros d'étape
    QString programSource = QStringLiteral("OPERATOR_CONFIG");
    QList<int> expectedSteps;        // ex. {1, 2} en AUTO
    // AUTO : « STEP_SCAN » interroge MEAS<n>? de l'étape supposée active ;
    // « MEAS » interroge MEAS? et lit le numéro d'étape s'il est renvoyé.
    QString autoLiveQuery = QStringLiteral("STEP_SCAN");
    // Tant que le banc n'a pas confirmé que la tension de MEAS? pendant
    // l'essai est une mesure, la régler à false la range en consigne.
    bool voltageFieldIsMeasured = true;
    // À activer seulement si le banc confirme que le testeur efface ses
    // résultats au lancement d'un essai.
    bool acceptIdenticalResults = false;
};

struct CloudConfig {
    bool enabled = false;
    QString url;
    QString authType = QStringLiteral("NONE");  // NONE, BEARER, HEADER
    QString authHeaderName = QStringLiteral("X-Api-Key");
    QString authSecret;                           // jamais journalisé
    int timeoutMs = 15000;
    bool allowInsecureHttp = false;               // réservé aux essais en laboratoire
};

struct TimingConfig {
    int sampleIntervalMs = 1000;
    int sampleTimeoutMs = 800;
    int commandTimeoutMs = 1500;
    int identifyTimeoutMs = 1500;
    int lossThreshold = 3;
};

// Réglages persistants (QSettings, format INI). Les profils USB et RS-232
// sont mémorisés séparément ; le profil actif est restauré au lancement.
class AppSettings : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString programMode READ programModeName NOTIFY programChanged)
    Q_PROPERTY(QString programId READ programId NOTIFY programChanged)
    Q_PROPERTY(QString expectedSteps READ expectedStepsText NOTIFY programChanged)
    Q_PROPERTY(QString autoLiveQuery READ autoLiveQuery NOTIFY programChanged)
    Q_PROPERTY(bool voltageFieldIsMeasured READ voltageFieldIsMeasured NOTIFY programChanged)
    Q_PROPERTY(bool acceptIdenticalResults READ acceptIdenticalResults NOTIFY programChanged)
    Q_PROPERTY(QString objectIdPattern READ objectIdPattern NOTIFY programChanged)
    Q_PROPERTY(bool cloudEnabled READ cloudEnabled NOTIFY cloudChanged)
    Q_PROPERTY(QString cloudUrl READ cloudUrl NOTIFY cloudChanged)
    Q_PROPERTY(QString cloudAuthType READ cloudAuthType NOTIFY cloudChanged)
    Q_PROPERTY(QString cloudAuthHeaderName READ cloudAuthHeaderName NOTIFY cloudChanged)
    Q_PROPERTY(bool cloudHasSecret READ cloudHasSecret NOTIFY cloudChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    Q_PROPERTY(QString filePath READ filePath CONSTANT)

public:
    explicit AppSettings(const QString &iniPath = QString(), QObject *parent = nullptr);

    QString filePath() const;

    // Profils de connexion
    SerialProfile profile(ConnectionMode mode) const;
    void saveProfile(const SerialProfile &p);
    ConnectionMode activeMode() const;
    void setActiveMode(ConnectionMode m);
    SerialProfile activeProfile() const { return profile(activeMode()); }
    QString expectedModel() const;

    // Programme
    ProgramConfig program() const;
    QString programModeName() const { return codeOf(program().mode); }
    QString programId() const { return program().programId; }
    QString expectedStepsText() const { return formatSteps(program().expectedSteps); }
    QString autoLiveQuery() const { return program().autoLiveQuery; }
    bool voltageFieldIsMeasured() const { return program().voltageFieldIsMeasured; }
    bool acceptIdenticalResults() const { return program().acceptIdenticalResults; }
    QString objectIdPattern() const;
    Q_INVOKABLE bool saveProgram(const QString &mode, const QString &programId, const QString &steps,
                                 const QString &autoLiveQuery, bool voltageFieldIsMeasured, bool acceptIdenticalResults);
    void setProgram(const ProgramConfig &p);

    // Cloud
    CloudConfig cloud() const;
    bool cloudEnabled() const { return cloud().enabled; }
    QString cloudUrl() const { return cloud().url; }
    QString cloudAuthType() const { return cloud().authType; }
    QString cloudAuthHeaderName() const { return cloud().authHeaderName; }
    bool cloudHasSecret() const { return !cloud().authSecret.isEmpty(); }
    // secret vide = conserver le secret actuel ; clearSecret = l'effacer.
    Q_INVOKABLE bool saveCloud(bool enabled, const QString &url, const QString &authType, const QString &headerName,
                               const QString &secret, bool clearSecret);
    void setCloud(const CloudConfig &c);

    TimingConfig timing() const;
    QString databasePath() const;

    QString lastError() const { return m_lastError; }

signals:
    void programChanged();
    void cloudChanged();
    void profilesChanged();
    void lastErrorChanged();

private:
    void setLastError(const QString &e);
    void protectFile();

    std::unique_ptr<QSettings> m_settings;
    QString m_lastError;
};

}  // namespace gpt
