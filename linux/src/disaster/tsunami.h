#pragma once

#include "telegram.h"

#include <QHash>
#include <QJsonArray>
#include <QMap>

namespace pixovue::disaster {

class TsunamiState {
public:
    bool applySnapshot(const QJsonObject& envelope, const QDateTime& now);
    int applyLive(const Telegram& telegram, const QString& areaCode);
    void markGap();
    QJsonObject state() const;
    QDateTime lastRecoverySuccess() const { return lastRecoverySuccess_; }
    QJsonObject recoveryState() const;
    bool restoreRecovery(const QJsonObject& recovery);

private:
    bool cancel(const QString& id, const QDateTime& issued);
    bool merge(QJsonObject row, bool live);

    QMap<QString, QJsonObject> areas_;
    QMap<QString, QDateTime> tombstones_;
    QHash<QString, QDateTime> observations_;
    QSet<QString> conflicting_;
    QDateTime watermark_;
    QDateTime lastSnapshot_;
    QDateTime lastRecoverySuccess_;
    QString coverage_ = "unknown";
    QJsonArray earthquakes_;
};

} // namespace pixovue::disaster
