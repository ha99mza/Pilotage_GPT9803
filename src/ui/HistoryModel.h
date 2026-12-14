#pragma once

#include "storage/Database.h"

#include <QAbstractListModel>
#include <QTimer>

namespace gpt {

// Historique : recherche par ID d'objet, liste des essais et détail
// (résultats par étape, courbe de tension, état d'envoi).
class HistoryModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QString filter READ filter NOTIFY filterChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Role {
        TestIdRole = Qt::UserRole + 1,
        ObjectIdRole,
        StartedAtRole,
        VerdictRole,
        StatusRole,
        StatusTextRole,
        SyncStateRole,
        SyncTextRole,
        ProgramRole,
    };

    explicit HistoryModel(Database *db, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString filter() const { return m_filter; }
    Q_INVOKABLE void search(const QString &objectFilter);
    Q_INVOKABLE void reload();
    Q_INVOKABLE QVariantMap detail(const QString &testId) const;

signals:
    void filterChanged();
    void countChanged();

private:
    Database *m_db;
    QString m_filter;
    QList<Database::TestSummary> m_rows;
    QTimer m_reloadTimer;
};

}  // namespace gpt
