#pragma once

#include "../../../shared/domain/EewState.hpp"

#include <QDateTime>
#include <QJsonObject>
#include <QSet>

namespace pixovue::disaster {

struct Telegram {
    QString type;
    QString id;
    QDateTime reported;
    bool cancelled = false;
    bool partial = false;
    eew::Update eew;
    QJsonArray areas() const;
    QJsonObject seismic;
};

bool validSubscription(const QJsonObject& object);
bool decodeWireTelegram(const QJsonObject& data, QByteArray& xml, QString& type, QString& id);
Telegram parseTelegram(const QByteArray& xml, const QString& type, const QString& telegramId,
                       const QSet<QString>& eewCodes, QDateTime now);
QDateTime utcStamp(const QJsonValue& value);
bool validTsunamiCode(const QString& code);
int tsunamiSeverity(const QString& kindCode);

} // namespace pixovue::disaster
