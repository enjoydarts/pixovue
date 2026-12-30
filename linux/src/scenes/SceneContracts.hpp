#pragma once

#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>
#include <QUrlQuery>

namespace pixovue::linuxapp {

struct WorkerScene {
    QString key;
    QString path;
    QString legacyPath;
    qint64 intervalMs = 0;
    bool privateData = false;
    bool selectionOnly = false;
};

WorkerScene workerScene(const QString& sceneId, const QDateTime& now);
QJsonObject normalizeWorkerScene(const WorkerScene& scene, const QJsonObject& response, const QDateTime& now);
QString marketFavoriteTicker(const QString& sceneId);
bool normalizeMarketFavorites(const QJsonObject& response, const QDateTime& now, QJsonArray& result);
QJsonObject normalizeMarketFavoriteQuote(const QJsonObject& response, const QString& ticker, const QDateTime& now);
QJsonObject indoorComparison(const QJsonObject& indoor, const QJsonObject& weather,
                             const QJsonObject& settings, const QDateTime& now);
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
