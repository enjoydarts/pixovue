#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QString>

namespace pixovue::disaster {

// Durable notification state. This type has no network or audio API.
class Ledger final {
public:
    enum class State { Reserved, Sent, Started, Finished, Cancelled, Expired, Uncertain };
    struct Revision {
        QString eventId;
        QString kind;
        qint64 revision = 0;
        QDateTime publishedUtc;
        bool cancelled = false;
        QByteArray payloadHash;
    };
    struct Notification {
        QString eventId;
        QString kind;
        qint64 revision = 0;
        QString key;
        QDateTime expiresUtc;
    };

    explicit Ledger(QString path);
    ~Ledger();
    bool open(QString *error = nullptr);
    bool ingest(const Revision &revision, QString *error = nullptr);
    // Returns false for duplicates, stale revisions, cancelled events, or expired reservations.
    bool reserve(const Notification &notification, QString *error = nullptr);
    bool transition(const QString &key, State state, QDateTime atUtc = QDateTime::currentDateTimeUtc(), QString *error = nullptr);
    bool expire(QDateTime nowUtc = QDateTime::currentDateTimeUtc(), QString *error = nullptr);
    State state(const QString &key, bool *found = nullptr) const;
    qint64 latestRevision(const QString &eventId, const QString &kind, bool *found = nullptr) const;
    QJsonObject notificationCounts(QString* error = nullptr) const;
    QJsonObject loadTsunami(QString* error = nullptr) const;
    bool saveTsunami(const QJsonObject& recovery, QString* error = nullptr);
    bool eventCancelled(const QString& id, const QString& kind) const;
    bool hasNotificationAtOrAbove(const QString& prefix, int rank, QString* error = nullptr) const;
    static QString stateName(State state);
private:
    QString path_;
    QString connectionName_;
    QSqlDatabase db_;
};

} // namespace pixovue::disaster
