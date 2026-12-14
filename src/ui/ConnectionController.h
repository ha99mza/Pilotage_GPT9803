#pragma once

#include <QObject>
#include <QVariantList>

namespace gpt {

class AppSettings;
class TestController;
class TesterLink;

// Réglages → Testeur : choix USB / RS-232, port, débit, test de connexion.
class ConnectionController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString activeMode READ activeMode NOTIFY profileChanged)
    Q_PROPERTY(QString activePort READ activePort NOTIFY profileChanged)
    Q_PROPERTY(int activeBaud READ activeBaud NOTIFY profileChanged)
    Q_PROPERTY(QVariantList ports READ ports NOTIFY portsChanged)
    Q_PROPERTY(QVariantList rs232BaudRates READ rs232BaudRates CONSTANT)
    Q_PROPERTY(int usbBaudRate READ usbBaudRate CONSTANT)
    Q_PROPERTY(bool identified READ identified NOTIFY linkChanged)
    Q_PROPERTY(bool linkLost READ linkLost NOTIFY linkChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY linkChanged)
    Q_PROPERTY(QString model READ model NOTIFY linkChanged)
    Q_PROPERTY(QString serial READ serial NOTIFY linkChanged)
    Q_PROPERTY(QString firmware READ firmware NOTIFY linkChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY linkChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY linkChanged)
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)
    Q_PROPERTY(bool canChangeProfile READ canChangeProfile NOTIFY lockChanged)
    Q_PROPERTY(QString lockReason READ lockReason NOTIFY lockChanged)

public:
    ConnectionController(TesterLink *link, AppSettings *settings, TestController *test, QObject *parent = nullptr);

    QString activeMode() const;
    QString activePort() const;
    int activeBaud() const;
    QVariantList ports() const { return m_ports; }
    QVariantList rs232BaudRates() const;
    int usbBaudRate() const;
    bool identified() const;
    bool linkLost() const;
    bool busy() const;
    QString model() const;
    QString serial() const;
    QString firmware() const;
    QString statusText() const;
    QString errorText() const;
    QString message() const { return m_message; }
    bool canChangeProfile() const { return lockReason().isEmpty(); }
    QString lockReason() const;

    // Valeurs mémorisées pour un mode (pour remplir le formulaire).
    Q_INVOKABLE QVariantMap storedProfile(const QString &mode) const;
    Q_INVOKABLE void refreshPorts();
    // Envoie uniquement *IDN? avec les paramètres du formulaire.
    Q_INVOKABLE bool testConnection(const QString &mode, const QString &port, int baud);
    // Enregistre le profil, le rend actif et vérifie de nouveau l'identité.
    Q_INVOKABLE bool applyProfile(const QString &mode, const QString &port, int baud);
    // Au lancement : restaure le profil actif et l'identifie.
    void restore();

signals:
    void profileChanged();
    void portsChanged();
    void linkChanged();
    void messageChanged();
    void lockChanged();

private:
    bool checkUnlocked();
    void setMessage(const QString &m);

    TesterLink *m_link;
    AppSettings *m_settings;
    TestController *m_test;
    QVariantList m_ports;
    QString m_message;
};

}  // namespace gpt
