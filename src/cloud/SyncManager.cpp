#include "cloud/SyncManager.h"

#include "cloud/CloudClient.h"
#include "cloud/RecordSerializer.h"
#include "settings/AppSettings.h"
#include "storage/Database.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QRandomGenerator>

Q_LOGGING_CATEGORY(lcSync, "gpt.sync")

namespace gpt {

SyncManager::SyncManager(Database *db, CloudClient *client, AppSettings *settings, QObject *parent)
    : QObject(parent), m_db(db), m_client(client), m_settings(settings)
{
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &SyncManager::process);
    connect(m_db, &Database::syncChanged, this, &SyncManager::refreshCounts);
    connect(m_settings, &AppSettings::cloudChanged, this, [this] {
        m_client->setConfig(m_settings->cloud());
        // Nouvelle configuration : les essais en erreur sont retentés.
        m_db->requeueErrors();
        kick();
    });
    m_client->setConfig(m_settings->cloud());
    refreshCounts();
}

QString SyncManager::state() const
{
    if (m_busy) return QStringLiteral("SENDING");
    if (m_errors > 0) return QStringLiteral("ERROR");
    if (m_pending > 0) return QStringLiteral("PENDING");
    return QStringLiteral("IDLE");
}

QString SyncManager::stateText() const
{
    QString why;
    const bool ready = m_client->isReady(&why);
    if (m_busy) return tr("Envoi en cours… (%1 en attente)").arg(m_pending);
    if (m_errors > 0) return tr("Erreur d'envoi (%1)").arg(m_errors) + (m_pending ? tr(" · %1 en attente").arg(m_pending) : QString());
    if (m_pending > 0) return ready ? tr("En attente (%1)").arg(m_pending) : tr("En attente (%1) · %2").arg(m_pending).arg(why);
    return ready ? tr("Tout est envoyé") : why;
}

void SyncManager::refreshCounts()
{
    m_pending = m_db->countSync(SyncState::Pending);
    m_errors = m_db->countSync(SyncState::Error);
    emit changed();
}

qint64 SyncManager::backoffMs(int attempts) const
{
    const int n = qBound(1, attempts, 20);
    double d = static_cast<double>(m_baseMs) * static_cast<double>(1LL << (n - 1));
    d = qMin(d, static_cast<double>(m_maxMs));
    if (m_jitter) d *= 0.8 + 0.4 * QRandomGenerator::global()->generateDouble();
    return static_cast<qint64>(d);
}

void SyncManager::kick()
{
    if (!m_busy) m_timer.start(0);
}

void SyncManager::retryAll()
{
    m_db->requeueErrors();
    kick();
}

void SyncManager::retry(const QString &testId)
{
    m_db->requeue(testId);
    kick();
}

void SyncManager::scheduleNext()
{
    const auto next = m_db->nextSyncDueMs();
    if (!next) return;
    const qint64 delay = *next - QDateTime::currentMSecsSinceEpoch();
    // Révision au moins toutes les 60 s (retour du Wi-Fi, horloge ajustée).
    m_timer.start(static_cast<int>(qBound(qint64(0), delay, qint64(60000))));
}

void SyncManager::process()
{
    if (m_busy) return;
    if (!m_client->isReady()) {
        refreshCounts();
        m_timer.start(60000);
        return;
    }
    const auto items = m_db->dueSyncItems(QDateTime::currentMSecsSinceEpoch(), 1);
    if (items.isEmpty()) {
        scheduleNext();
        return;
    }
    const Database::SyncItem item = items.first();
    const auto rec = m_db->loadTest(item.testId);
    if (!rec) {
        m_db->markSyncError(item.testId, item.attempts, tr("Essai introuvable en base"), 0);
        kick();
        return;
    }
    const QJsonObject json = RecordSerializer::toJson(*rec, m_db->loadSteps(item.testId), m_db->loadSamples(item.testId));
    m_busy = true;
    emit changed();
    m_client->post(item.testId, QJsonDocument(json).toJson(QJsonDocument::Compact),
                   [this, item](const CloudClient::Result &r) {
                       m_busy = false;
                       const int attempts = item.attempts + 1;
                       switch (r.outcome) {
                       case CloudClient::Outcome::Accepted:
                           m_db->markSyncSent(item.testId, r.httpStatus);
                           m_lastError.clear();
                           emit itemSent(item.testId);
                           break;
                       case CloudClient::Outcome::Retry: {
                           qint64 delay = backoffMs(attempts);
                           if (r.retryAfterSec >= 0) delay = qMax<qint64>(delay, r.retryAfterSec * 1000LL);
                           m_db->markSyncRetry(item.testId, attempts, QDateTime::currentMSecsSinceEpoch() + delay,
                                               r.message, r.httpStatus);
                           m_lastError = r.message;
                           qCInfo(lcSync) << "nouvel essai dans" << delay << "ms pour" << item.testId;
                           break;
                       }
                       case CloudClient::Outcome::Rejected:
                           m_db->markSyncError(item.testId, attempts, r.message, r.httpStatus);
                           m_lastError = r.message;
                           break;
                       }
                       refreshCounts();
                       m_timer.start(0);
                   });
}

}  // namespace gpt
