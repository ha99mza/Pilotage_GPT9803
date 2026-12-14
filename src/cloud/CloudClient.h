#pragma once

#include "settings/AppSettings.h"

#include <QNetworkReply>
#include <QObject>

#include <functional>

class QNetworkAccessManager;

namespace gpt {

// Client HTTPS dédié à l'API cloud. Isolé pour s'adapter au contrat d'API :
// URL, authentification et interprétation de l'accusé de réception.
class CloudClient : public QObject
{
    Q_OBJECT
public:
    enum class Outcome { Accepted, Retry, Rejected };
    struct Result {
        Outcome outcome = Outcome::Retry;
        int httpStatus = 0;
        QString message;
        int retryAfterSec = -1;
    };
    using Callback = std::function<void(const Result &)>;

    explicit CloudClient(QNetworkAccessManager *nam, QObject *parent = nullptr);

    void setConfig(const CloudConfig &config) { m_config = config; }
    const CloudConfig &config() const { return m_config; }
    bool isReady(QString *why = nullptr) const;

    void post(const QString &testId, const QByteArray &json, Callback cb);

    // Classement d'une réponse : accepté, erreur temporaire, refus définitif.
    static Outcome classify(int httpStatus, QNetworkReply::NetworkError error);

private:
    QNetworkAccessManager *m_nam;
    CloudConfig m_config;
};

}  // namespace gpt
