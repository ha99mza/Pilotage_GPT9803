#include "cloud/CloudClient.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QUrl>

Q_LOGGING_CATEGORY(lcCloud, "gpt.cloud")

namespace gpt {

CloudClient::CloudClient(QNetworkAccessManager *nam, QObject *parent) : QObject(parent), m_nam(nam) {}

bool CloudClient::isReady(QString *why) const
{
    auto no = [why](const QString &w) {
        if (why) *why = w;
        return false;
    };
    if (!m_config.enabled) return no(tr("Envoi cloud désactivé"));
    const QUrl url(m_config.url);
    if (!url.isValid() || url.host().isEmpty()) return no(tr("URL du cloud non configurée"));
    if (url.scheme() != QLatin1String("https") && !(m_config.allowInsecureHttp && url.scheme() == QLatin1String("http")))
        return no(tr("HTTPS obligatoire"));
    if (m_config.authType != QLatin1String("NONE") && m_config.authSecret.isEmpty())
        return no(tr("Identifiant d'authentification manquant"));
    return true;
}

CloudClient::Outcome CloudClient::classify(int httpStatus, QNetworkReply::NetworkError error)
{
    if (httpStatus >= 200 && httpStatus < 300) return Outcome::Accepted;
    // 409 : le serveur a déjà ce testId (déduplication par clé d'idempotence).
    if (httpStatus == 409) return Outcome::Accepted;
    if (httpStatus == 408 || httpStatus == 425 || httpStatus == 429 || httpStatus >= 500) return Outcome::Retry;
    if (httpStatus >= 400) return Outcome::Rejected;
    // Pas de statut HTTP : réseau absent, DNS, délai, TLS (portail captif...).
    Q_UNUSED(error)
    return Outcome::Retry;
}

void CloudClient::post(const QString &testId, const QByteArray &json, Callback cb)
{
    QString why;
    if (!isReady(&why)) {
        Result r;
        r.outcome = Outcome::Retry;
        r.message = why;
        cb(r);
        return;
    }
    QNetworkRequest req{QUrl(m_config.url)};
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setRawHeader("Accept", "application/json");
    // testId sert de clé d'idempotence : un renvoi du même essai est dédupliqué.
    req.setRawHeader("Idempotency-Key", testId.toUtf8());
    req.setTransferTimeout(m_config.timeoutMs);
    if (m_config.authType == QLatin1String("BEARER"))
        req.setRawHeader("Authorization", "Bearer " + m_config.authSecret.toUtf8());
    else if (m_config.authType == QLatin1String("HEADER"))
        req.setRawHeader(m_config.authHeaderName.toLatin1(), m_config.authSecret.toUtf8());

    // Journal : URL et testId seulement, jamais les en-têtes d'authentification.
    qCInfo(lcCloud) << "POST" << QUrl(m_config.url).toDisplayString(QUrl::RemoveUserInfo | QUrl::RemoveQuery) << testId;

    QNetworkReply *reply = m_nam->post(req, json);
    connect(reply, &QNetworkReply::finished, this, [reply, testId, cb] {
        reply->deleteLater();
        Result r;
        r.httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        r.outcome = classify(r.httpStatus, reply->error());
        if (reply->hasRawHeader("Retry-After")) {
            bool ok = false;
            const int s = reply->rawHeader("Retry-After").trimmed().toInt(&ok);
            if (ok && s >= 0) r.retryAfterSec = s;
        }
        if (r.outcome == Outcome::Accepted && r.httpStatus != 409) {
            // Accusé : si le serveur renvoie un testId, il doit correspondre.
            const QJsonDocument doc = QJsonDocument::fromJson(body);
            const QString echoed = doc.object().value(QStringLiteral("testId")).toString();
            if (!echoed.isEmpty() && echoed != testId) {
                r.outcome = Outcome::Rejected;
                r.message = tr("Accusé de réception incohérent (testId %1).").arg(echoed);
            }
        }
        if (r.outcome != Outcome::Accepted && r.message.isEmpty()) {
            r.message = r.httpStatus > 0 ? tr("HTTP %1").arg(r.httpStatus) : reply->errorString();
        }
        qCInfo(lcCloud) << "réponse" << testId << r.httpStatus << static_cast<int>(r.outcome);
        cb(r);
    });
}

}  // namespace gpt
