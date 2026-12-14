#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>

namespace gpt {

// Abstraction d'un flux d'octets vers le testeur.
// SerialTransport l'implémente avec QSerialPort ; les tests utilisent un
// transport relié au simulateur, sans port physique.
class Transport : public QObject
{
    Q_OBJECT
public:
    enum class Error { None, NotFound, Busy, PermissionDenied, OpenFailed, Removed, IoError };
    Q_ENUM(Error)

    using QObject::QObject;
    ~Transport() override = default;

    virtual bool open() = 0;
    virtual void close() = 0;
    virtual bool isOpen() const = 0;
    virtual qint64 write(const QByteArray &data) = 0;
    virtual void clearInput() = 0;
    virtual QString portName() const = 0;

    Error lastError() const { return m_error; }
    QString lastErrorText() const { return m_errorText; }

signals:
    void dataReceived(const QByteArray &data);
    // Erreur survenue après ouverture (retrait de l'adaptateur USB, E/S).
    void fatalError(gpt::Transport::Error error, const QString &text);

protected:
    void setError(Error e, const QString &text)
    {
        m_error = e;
        m_errorText = text;
    }

private:
    Error m_error = Error::None;
    QString m_errorText;
};

}  // namespace gpt
