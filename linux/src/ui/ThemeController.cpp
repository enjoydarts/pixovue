#include "ThemeController.hpp"

#include <QColor>
#include <QRegularExpression>
#include <QSettings>

namespace {
const QString dark = QStringLiteral("dark");
const QString light = QStringLiteral("light");
const QString automatic = QStringLiteral("auto");
const QString solar = QStringLiteral("solar");
const QString schedule = QStringLiteral("schedule");

QTime parseTime(const QString &text) {
    static const QRegularExpression form(QStringLiteral("^(?:[01][0-9]|2[0-3]):[0-5][0-9]$"));
    return form.match(text).hasMatch() ? QTime::fromString(text, QStringLiteral("HH:mm")) : QTime{};
}

bool inLightInterval(const QTime &time, const QTime &start, const QTime &end) {
    return start < end ? start <= time && time < end : start <= time || time < end;
}

QDateTime nextScheduledChange(const QDateTime &now, const QTime &lightStart, const QTime &darkStart) {
    const bool currentLight = inLightInterval(now.time(), lightStart, darkStart);
    // Walk real elapsed minutes so skipped or repeated local times never create invalid timestamps.
    QDateTime candidate = now.addSecs(60 - now.time().second());
    for (int minutes = 0; minutes <= 26 * 60; ++minutes, candidate = candidate.addSecs(60)) {
        if (inLightInterval(candidate.time(), lightStart, darkStart) != currentLight)
            return candidate;
    }
    return {};
}
}

ThemeController::ThemeController(bool persist, QObject *parent) : QObject(parent), persist_(persist) {
    if (persist_) load();
    resolve();
}

void ThemeController::load() {
    QSettings settings;
    const auto preferences = settings.value(QStringLiteral("theme/preferences")).toMap();
    if (preferences.value(QStringLiteral("version")).toInt() == 1 &&
        preview(preferences.value(QStringLiteral("mode")).toString(),
                preferences.value(QStringLiteral("method")).toString(),
                preferences.value(QStringLiteral("lightStart")).toString(),
                preferences.value(QStringLiteral("darkStart")).toString())) {
        saved_ = draft_;
    }
    error_.clear();
}

QVariantMap ThemeController::colors() const {
    const bool dim = quietNight_ && !majorAlert_;
    const bool useLight = actualLight_ && !quietNight_;
    return {
        {"observatory", QVariantMap{
            {"bg", QColor(useLight ? "#F5F2E9" : "#0B1112")},
            {"ink", QColor(useLight ? "#162623" : "#F1F0E9")},
            {"muted", QColor(useLight ? "#415752" : "#BCC7C1")},
            {"faint", QColor(useLight ? "#516560" : "#9DAAA2")},
            {"accent", QColor(useLight ? "#805B28" : "#D4B887")},
            {"secondary", QColor(useLight ? "#266A59" : "#93C0B2")},
            {"rule", QColor(useLight ? "#B3C0B9" : "#344540")},
            {"soft", QColor(useLight ? "#E6EAE2" : "#20302B")},
            {"alert", QColor(useLight ? "#9D2A31" : "#FF9D96")},
            {"warn", QColor(useLight ? "#805526" : "#E8C18D")},
            {"ok", QColor(useLight ? "#27634B" : "#A2C5B5")}
        }},
        {"background", QColor(dim ? "#080D10" : useLight ? "#F5F2E9" : "#0B1112")},
        {"surface", QColor(dim ? "#11161A" : useLight ? "#E6EAE2" : "#20302B")},
        {"ink", QColor(dim ? "#C3AC8D" : useLight ? "#162623" : "#F1F0E9")},
        {"muted", QColor(dim ? "#A69A85" : useLight ? "#415752" : "#BCC7C1")},
        {"rule", QColor(useLight ? "#B3C0B9" : "#344540")},
        {"control", QColor(useLight ? "#6E7575" : "#7D8989")},
        {"alert", QColor(useLight ? "#9E292F" : "#FFA99F")},
        {"accent", QColor(useLight ? "#246253" : "#B2D3CA")},
        {"weather", QColor(useLight ? "#1E626D" : "#A7CDD7")},
        {"settings", QColor(useLight ? "#805B28" : "#D4B887")},
        {"gold", QColor(useLight ? "#805B28" : "#D4B887")},
        {"atlas", QColor(useLight ? "#1C6667" : "#90CBC9")},
        {"solar", QColor(useLight ? "#805B28" : "#E9C591")},
        {"olive", QColor(useLight ? "#3B6337" : "#B6CDAF")},
        {"onAccent", QColor(useLight ? "#FFFFFF" : "#0B1112")}
    };
}

QString ThemeController::mode() const { return draft_.mode; }
QString ThemeController::method() const { return draft_.method; }
QString ThemeController::lightStart() const { return draft_.light.toString(QStringLiteral("HH:mm")); }
QString ThemeController::darkStart() const { return draft_.dark.toString(QStringLiteral("HH:mm")); }
QString ThemeController::effective() const {
    if (quietNight_ && !majorAlert_) return QStringLiteral("夜間時計");
    return actualLight_ && !quietNight_ ? QStringLiteral("ライト") : QStringLiteral("ダーク");
}
QString ThemeController::reason() const { return reason_; }
QString ThemeController::nextChange() const { return next_.isValid() ? next_.toString(QStringLiteral("MM/dd HH:mm")) : QString{}; }
QString ThemeController::zone() const { return QString::fromUtf8(zone_.id()); }
QString ThemeController::error() const { return error_; }

bool ThemeController::preview(const QString &mode, const QString &method,
                              const QString &lightStart, const QString &darkStart) {
    const auto day = parseTime(lightStart), night = parseTime(darkStart);
    if ((mode != dark && mode != light && mode != automatic) ||
        (method != solar && method != schedule) || !day.isValid() || !night.isValid() || day == night) {
        error_ = QStringLiteral("昼と夜の開始には異なる時刻を HH:mm で指定してください");
        emit changed();
        return false;
    }
    draft_ = {mode, method, day, night};
    error_.clear();
    resolve();
    return true;
}

bool ThemeController::save() {
    if (persist_) {
        QSettings settings;
        settings.setAtomicSyncRequired(true);
        const QString key = QStringLiteral("theme/preferences");
        const auto previous = settings.value(key);
        settings.setValue(key, QVariantMap{{"version", 1}, {"mode", mode()}, {"method", method()},
                                          {"lightStart", lightStart()}, {"darkStart", darkStart()}});
        settings.sync();
        if (settings.status() != QSettings::NoError) {
            if (previous.isValid()) settings.setValue(key, previous);
            else settings.remove(key);
            draft_ = saved_;
            error_ = QStringLiteral("外観設定を保存できませんでした");
            resolve();
            return false;
        }
    }
    saved_ = draft_;
    return true;
}

void ThemeController::discard() {
    draft_ = saved_;
    error_.clear();
    resolve();
}

void ThemeController::updateContext(const QDateTime &time, bool trusted, const QTimeZone &zone,
                                    const QDateTime &sunrise, const QDateTime &sunset,
                                    bool quietNight, bool majorAlert) {
    const auto localTime = time.toTimeZone(zone);
    if (time_.date() == localTime.date() && time_.time().hour() == localTime.time().hour() &&
        time_.time().minute() == localTime.time().minute() && time_.offsetFromUtc() == localTime.offsetFromUtc() &&
        trusted_ == trusted && zone_ == zone && sunrise_ == sunrise && sunset_ == sunset &&
        quietNight_ == quietNight && majorAlert_ == majorAlert) {
        return;
    }
    time_ = localTime;
    trusted_ = trusted;
    zone_ = zone;
    sunrise_ = sunrise;
    sunset_ = sunset;
    quietNight_ = quietNight;
    majorAlert_ = majorAlert;
    resolve();
}

QVariantMap ThemeController::interval() const {
    const auto dawn = sunrise_.toTimeZone(zone_), dusk = sunset_.toTimeZone(zone_);
    const bool useSun = draft_.method == solar && trusted_ && dawn.isValid() && dusk.isValid() &&
        dawn.date() == time_.date() && dusk.date() == time_.date() && dawn < dusk;
    return {{"start", (useSun ? dawn.time() : draft_.light).msecsSinceStartOfDay() / 86400000.0},
            {"end", (useSun ? dusk.time() : draft_.dark).msecsSinceStartOfDay() / 86400000.0},
            {"now", trusted_ ? time_.time().msecsSinceStartOfDay() / 86400000.0 : -1.0},
            {"solar", useSun}};
}

void ThemeController::resolve() {
    next_ = {};
    bool desiredLight = baseLight_;
    if (draft_.mode != automatic) {
        desiredLight = draft_.mode == light;
        reason_ = QStringLiteral("手動選択");
    } else if (!trusted_ || !time_.isValid()) {
        reason_ = QStringLiteral("時刻未同期 · 同期後に再計算");
    } else {
        const auto dawn = sunrise_.toTimeZone(zone_), dusk = sunset_.toTimeZone(zone_);
        const bool solarAvailable = dawn.isValid() && dusk.isValid() &&
            dawn.date() == time_.date() && dusk.date() == time_.date() && dawn < dusk;
        if (draft_.method == solar && solarAvailable) {
            desiredLight = dawn <= time_ && time_ < dusk;
            if (time_ < dawn) next_ = dawn;
            else if (time_ < dusk) next_ = dusk;
            reason_ = QStringLiteral("日の出・日の入り");
        } else {
            desiredLight = inLightInterval(time_.time(), draft_.light, draft_.dark);
            next_ = nextScheduledChange(time_, draft_.light, draft_.dark);
            reason_ = draft_.method == solar ? QStringLiteral("日の出・日の入りを取得できないため指定時刻を使用")
                                            : QStringLiteral("指定時刻");
        }
    }
    if (majorAlert_) {
        reason_ = QStringLiteral("重大警報の表示中 · 外観切替を保留中");
    } else {
        baseLight_ = desiredLight;
        actualLight_ = baseLight_;
        if (quietNight_) reason_ = QStringLiteral("夜間時計を表示中");
    }
    emit changed();
}
