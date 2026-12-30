#include "ledger.h"

#include <QSqlError>
#include <QJsonDocument>
#include <QSqlQuery>
#include <QUuid>

namespace pixovue::disaster {
namespace {

using State = Ledger::State;

bool fail(QString* output, const QString& message)
{
    if (output)
        *output = message;
    return false;
}

QString stamp(const QDateTime& time)
{
    return time.toUTC().toString(Qt::ISODateWithMs);
}

bool bindExecute(QSqlQuery& query, const QString& command, const QVariantList& values)
{
    if (!query.prepare(command))
        return false;
    for (const auto& value : values)
        query.addBindValue(value);
    return query.exec();
}

bool validKind(const QString& kind)
{
    return kind == "eew" || kind == "eew-warning" || kind == "eew-forecast" ||
        kind == "tsunami" || kind == "space-weather";
}

} // namespace

Ledger::Ledger(QString path)
    : path_(std::move(path)), connectionName_(QUuid::createUuid().toString(QUuid::WithoutBraces))
{
}

Ledger::~Ledger()
{
    if (!db_.isValid())
        return;
    db_.close();
    db_ = {};
    QSqlDatabase::removeDatabase(connectionName_);
}

bool Ledger::open(QString* error)
{
    if (db_.isOpen())
        return true;
    if (!db_.isValid())
        db_ = QSqlDatabase::addDatabase("QSQLITE", connectionName_);
    db_.setDatabaseName(path_);
    if (!db_.open())
        return fail(error, db_.lastError().text());
    QSqlQuery query(db_);
    if (!query.exec("PRAGMA user_version") || !query.next() || query.value(0).toInt() > 1) {
        db_.close();
        return fail(error, "unsupported notification ledger schema");
    }
    query.finish();
    const QStringList setup{
        "PRAGMA journal_mode=WAL",
        "PRAGMA synchronous=FULL",
        "PRAGMA foreign_keys=ON",
        "CREATE TABLE IF NOT EXISTS event_revision(event_id TEXT NOT NULL, kind TEXT NOT NULL, "
        "revision INTEGER NOT NULL, published_utc TEXT NOT NULL, cancelled INTEGER NOT NULL, "
        "payload_hash BLOB NOT NULL, PRIMARY KEY(event_id,kind,revision))",
        "CREATE TABLE IF NOT EXISTS event_head(event_id TEXT NOT NULL, kind TEXT NOT NULL, "
        "revision INTEGER NOT NULL, cancelled INTEGER NOT NULL, PRIMARY KEY(event_id,kind))",
        "CREATE TABLE IF NOT EXISTS notification(event_id TEXT NOT NULL, kind TEXT NOT NULL, "
        "revision INTEGER NOT NULL, notification_key TEXT NOT NULL UNIQUE, expires_utc TEXT NOT NULL, "
        "state TEXT NOT NULL, updated_utc TEXT NOT NULL, PRIMARY KEY(event_id,kind,revision,notification_key), "
        "FOREIGN KEY(event_id,kind,revision) REFERENCES event_revision(event_id,kind,revision))",
        "CREATE TABLE IF NOT EXISTS tsunami_recovery(slot INTEGER PRIMARY KEY CHECK(slot=1), state BLOB NOT NULL)",
        "PRAGMA user_version=1",
    };
    for (const auto& sql : setup) {
        if (!query.exec(sql)) {
            const auto message = query.lastError().text();
            db_.close();
            return fail(error, message);
        }
    }
    // A process restart cannot prove whether a dispatched notification began.
    if (!bindExecute(query, "UPDATE notification SET state='uncertain',updated_utc=? "
                            "WHERE state IN ('sent','started')", {stamp(QDateTime::currentDateTimeUtc())})) {
        const auto message = query.lastError().text();
        db_.close();
        return fail(error, message);
    }
    return true;
}

bool Ledger::ingest(const Revision& event, QString* error)
{
    const auto now = QDateTime::currentDateTimeUtc();
    if (event.eventId.isEmpty() || event.eventId.size() > 96 || !validKind(event.kind) ||
        event.revision < 0 || !event.publishedUtc.isValid() || event.publishedUtc > now.addSecs(2) ||
        event.payloadHash.isEmpty() || event.payloadHash.size() > 64)
        return fail(error, "invalid revision");
    if (!db_.transaction())
        return fail(error, db_.lastError().text());

    QSqlQuery query(db_);
    const auto rollback = [&] {
        const auto message = query.lastError().isValid() ? query.lastError().text() : db_.lastError().text();
        db_.rollback();
        return fail(error, message);
    };
    if (!bindExecute(query, "INSERT INTO event_head VALUES(?,?,?,?) "
                            "ON CONFLICT(event_id,kind) DO UPDATE SET revision=max(event_head.revision,excluded.revision), "
                            "cancelled=excluded.cancelled WHERE (excluded.revision > event_head.revision AND "
                            "event_head.cancelled=0) OR (excluded.cancelled=1 AND "
                            "(event_head.cancelled=0 OR excluded.revision > event_head.revision))",
                     {event.eventId, event.kind, event.revision, event.cancelled}))
        return rollback();
    if (query.numRowsAffected() != 1) {
        db_.rollback();
        return false;
    }
    if (!bindExecute(query, "INSERT INTO event_revision VALUES(?,?,?,?,?,?) "
                            "ON CONFLICT(event_id,kind,revision) DO UPDATE SET "
                            "cancelled=excluded.cancelled WHERE excluded.cancelled=1",
                     {event.eventId, event.kind, event.revision, stamp(event.publishedUtc),
                      event.cancelled, event.payloadHash}))
        return rollback();
    if (event.cancelled && !bindExecute(query, "UPDATE notification SET state='cancelled',updated_utc=? "
                                              "WHERE event_id=? AND kind=? AND state IN ('reserved','sent','started','uncertain')",
                                        {stamp(now), event.eventId, event.kind}))
        return rollback();
    if (!db_.commit())
        return rollback();
    return true;
}

bool Ledger::reserve(const Notification& notification, QString* error)
{
    const auto now = QDateTime::currentDateTimeUtc();
    if (notification.key.isEmpty() || notification.key.size() > 160 || !notification.expiresUtc.isValid() ||
        notification.expiresUtc <= now || notification.expiresUtc > now.addSecs(300))
        return false;
    QSqlQuery query(db_);
    if (!bindExecute(query, "INSERT OR IGNORE INTO notification "
                            "SELECT r.event_id,r.kind,r.revision,?,?,'reserved',? "
                            "FROM event_head h JOIN event_revision r USING (event_id,kind,revision) "
                            "WHERE h.event_id=? AND h.kind=? AND h.revision=? AND h.cancelled=0 "
                            "AND r.published_utc>=? AND r.published_utc<=?",
                     {notification.key, stamp(notification.expiresUtc), stamp(now),
                      notification.eventId, notification.kind, notification.revision,
                      stamp(now.addSecs(-300)), stamp(now.addSecs(2))}))
        return fail(error, query.lastError().text());
    return query.numRowsAffected() == 1;
}

bool Ledger::transition(const QString& key, State target, QDateTime at, QString* error)
{
    if (!at.isValid() || target == State::Reserved)
        return fail(error, "invalid transition");
    QSqlQuery query(db_);
    const auto name = stateName(target);
    const auto time = stamp(at);
    constexpr auto update =
        "UPDATE notification AS n SET state=?,updated_utc=? WHERE notification_key=? AND updated_utc<=? AND ("
        "(?='cancelled' AND state IN ('reserved','sent','started','uncertain')) OR "
        "(?='uncertain' AND state IN ('reserved','sent','started')) OR "
        "(?='expired' AND state='reserved' AND expires_utc<=?) OR "
        "(?='finished' AND state='started') OR "
        "((?='sent' AND state='reserved' OR ?='started' AND state='sent') AND expires_utc>? "
        "AND EXISTS(SELECT 1 FROM event_head h WHERE h.event_id=n.event_id AND h.kind=n.kind "
        "AND h.revision=n.revision AND h.cancelled=0)))";
    if (!bindExecute(query, update, {name, time, key, time, name, name, name, time, name, name, name, time}))
        return fail(error, query.lastError().text());
    return query.numRowsAffected() == 1;
}

bool Ledger::expire(QDateTime now, QString* error)
{
    if (!now.isValid())
        return fail(error, "invalid timestamp");
    QSqlQuery query(db_);
    const auto time = stamp(now);
    if (!bindExecute(query, "UPDATE notification SET state=CASE WHEN state='reserved' THEN 'expired' "
                            "ELSE 'uncertain' END,updated_utc=? WHERE state IN ('reserved','sent','started') "
                            "AND expires_utc<=?", {time, time}))
        return fail(error, query.lastError().text());
    return true;
}

Ledger::State Ledger::state(const QString& key, bool* found) const
{
    QSqlQuery query(db_);
    const bool exists = bindExecute(query, "SELECT state FROM notification WHERE notification_key=?", {key})
        && query.next();
    if (found)
        *found = exists;
    if (!exists)
        return State::Uncertain;
    const auto stored = query.value(0).toString();
    for (const auto candidate : {State::Reserved, State::Sent, State::Started, State::Finished,
                                 State::Cancelled, State::Expired, State::Uncertain}) {
        if (stateName(candidate) == stored)
            return candidate;
    }
    return State::Uncertain;
}

qint64 Ledger::latestRevision(const QString& id, const QString& kind, bool* found) const
{
    QSqlQuery query(db_);
    const bool exists = bindExecute(query, "SELECT revision FROM event_head WHERE event_id=? AND kind=?",
                                    {id, kind}) && query.next();
    if (found)
        *found = exists;
    return exists ? query.value(0).toLongLong() : -1;
}

QJsonObject Ledger::notificationCounts(QString* error) const
{
    QSqlQuery query(db_);
    if (!query.exec("SELECT state,count(*) FROM notification GROUP BY state")) {
        fail(error, query.lastError().text());
        return {};
    }
    QJsonObject counts;
    while (query.next())
        counts.insert(query.value(0).toString(), query.value(1).toLongLong());
    return counts;
}

QJsonObject Ledger::loadTsunami(QString* error) const
{
    QSqlQuery query(db_);
    if (!query.exec("SELECT state FROM tsunami_recovery WHERE slot=1")) {
        fail(error, query.lastError().text());
        return {};
    }
    if (!query.next())
        return {};
    const auto data = query.value(0).toByteArray();
    if (data.size() <= 512 * 1024) {
        const auto state = QJsonDocument::fromJson(data);
        if (state.isObject() && !state.object().isEmpty())
            return state.object();
    }
    fail(error, "invalid tsunami recovery storage");
    return {};
}

bool Ledger::saveTsunami(const QJsonObject& recovery, QString* error)
{
    const auto bytes = QJsonDocument(recovery).toJson(QJsonDocument::Compact);
    if (bytes.size() > 512 * 1024)
        return fail(error, "oversized tsunami recovery state");
    QSqlQuery query(db_);
    if (!bindExecute(query, "INSERT INTO tsunami_recovery VALUES(1,?) "
                            "ON CONFLICT(slot) DO UPDATE SET state=excluded.state", {bytes}))
        return fail(error, query.lastError().text());
    return true;
}

bool Ledger::eventCancelled(const QString& id, const QString& kind) const
{
    QSqlQuery query(db_);
    return bindExecute(query, "SELECT cancelled FROM event_head WHERE event_id=? AND kind=?",
                       {id, kind}) && query.next() && query.value(0).toBool();
}

bool Ledger::hasNotificationAtOrAbove(const QString& prefix, int rank, QString* error) const
{
    QSqlQuery query(db_);
    if (!bindExecute(query, "SELECT 1 FROM notification WHERE substr(notification_key,1,?)=? "
                            "AND CAST(substr(notification_key,?) AS INTEGER)>=? LIMIT 1",
                     {prefix.size(), prefix, prefix.size() + 1, rank})) {
        fail(error, query.lastError().text());
        return false;
    }
    return query.next();
}

QString Ledger::stateName(State state)
{
    switch (state) {
        case State::Reserved: return "reserved";
        case State::Sent: return "sent";
        case State::Started: return "started";
        case State::Finished: return "finished";
        case State::Cancelled: return "cancelled";
        case State::Expired: return "expired";
        case State::Uncertain: return "uncertain";
    }
    return "uncertain";
}

} // namespace pixovue::disaster
