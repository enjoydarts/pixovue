#pragma once
#include <QTime>
#include <QJsonObject>

namespace pixovue::core {
QJsonObject defaultSettings();
bool applySettings(QJsonObject &current, const QJsonObject &patch);
bool nightAt(const QJsonObject &settings, const QTime &time);
}
