#pragma once

#include <QObject>
#include <QTimer>

namespace gpt {

class AppSettings;
class CloudClient;
class Database;

// File d'envoi persistante : un essai à la fois, nouvelle tentative avec
// délai croissant pour les erreurs temporaires. N'interfère jamais avec
// le déroulement des essais.
class SyncManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int pendingCount READ pendingCount NOTIFY changed)
    Q_PROPERTY(int errorCount READ errorCount NOTIFY changed)
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QString stateText READ stateText NOTIFY changed)
    Q_PROPERTY(QString lastError READ lastError NOTIFY changed)

public:
    SyncManager(Database *db, CloudClient *client, AppSettings *settings, QObject *parent = nullptr);

    void setBackoff(int baseMs, int maxMs)
    {
        m_baseMs = baseMs;
        m_maxMs = maxMs;
    }
    void setJitter(bool on) { m_jitter = on; }

    int pendingCount() const { return m_pending; }
    int errorCount() const { return m_errors; }
    QString state() const;
    QString stateText() const;
    QString lastError() const { return m_lastError; }
    bool isBusy() const { return m_busy; }

    Q_INVOKABLE void kick();
    Q_INVOKABLE void retryAll();
    Q_INVOKABLE void retry(const QString &testId);

    qint64 backoffMs(int attempts) const;

signals:
    void changed();
    void itemSent(const QString &testId);

private:
    void refreshCounts();
    void process();
    void scheduleNext();

    Database *m_db;
    CloudClient *m_client;
    AppSettings *m_settings;
    QTimer m_timer;
    bool m_busy = false;
    int m_pending = 0;
    int m_errors = 0;
    int m_baseMs = 5000;
    int m_maxMs = 15 * 60 * 1000;
    bool m_jitter = true;
    QString m_lastError;
};

}  // namespace gpt
