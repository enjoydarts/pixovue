#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QStringList>
#include <QUrlQuery>

namespace pixovue::linuxapp {

const QStringList& galleryProviders();

// An empty provider list uses all eight providers. A Wikimedia request is
// enabled only for the complete list and an explicit exhibition or detail.
QString galleryPath(QString theme, const QStringList& providers, QString exhibition = {},
                    QString artwork = {}, bool translate = true, bool ai = false);

QJsonObject normalizeGallery(const QJsonObject& envelope, const QDateTime& now,
                             const QStringList& providers, bool allowWikimedia);

QJsonObject normalizeJourney(const QJsonObject& envelope, const QDateTime& now);

QJsonObject normalizeJourneyElevation(const QJsonObject& envelope, const QDateTime& now);

} // namespace pixovue::linuxapp
