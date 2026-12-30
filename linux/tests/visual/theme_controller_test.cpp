#include "ThemeController.hpp"

#include <QCoreApplication>

#include <cstdlib>
#include <iostream>

namespace {
void expect(bool condition, const char *test) {
    if (condition) return;
    std::cerr << test << '\n';
    std::exit(1);
}
}

int main(int argc, char **argv) {
    const QCoreApplication application(argc, argv);
    const QTimeZone jst("Asia/Tokyo");
    const auto time = [](const char *utc) {
        return QDateTime::fromString(QString::fromLatin1(utc), Qt::ISODate);
    };
    const auto dawn = time("2026-12-26T21:49:00Z");
    const auto dusk = time("2026-12-27T07:33:00Z");
    ThemeController theme(false);
    expect(theme.effective() == QStringLiteral("ダーク"), "initial appearance");
    expect(theme.preview("auto", "solar", "07:00", "19:00"), "automatic mode");
    theme.updateContext(dawn.addSecs(-60), true, jst, dawn, dusk, false, false);
    expect(theme.effective() == QStringLiteral("ダーク"), "before sunrise");
    theme.updateContext(dawn, true, jst, dawn, dusk, false, false);
    expect(theme.effective() == QStringLiteral("ライト"), "sunrise is inclusive");
    theme.updateContext(dusk, true, jst, dawn, dusk, false, true);
    expect(theme.effective() == QStringLiteral("ライト"), "hold appearance during an alert");
    theme.updateContext(dusk.addSecs(60), true, jst, dawn, dusk, false, false);
    expect(theme.effective() == QStringLiteral("ダーク"), "apply current appearance at alert end");
    theme.updateContext(dawn, false, jst, dawn, dusk, false, false);
    expect(theme.effective() == QStringLiteral("ダーク"), "clock loss does not change the appearance");
    expect(theme.preview("auto", "schedule", "22:00", "06:00"), "schedule across midnight");
    theme.updateContext(time("2026-12-27T14:00:00Z"), true, jst, {}, {}, false, false);
    expect(theme.effective() == QStringLiteral("ライト"), "light before midnight");
    theme.updateContext(time("2026-12-27T18:00:00Z"), true, jst, {}, {}, false, false);
    expect(theme.effective() == QStringLiteral("ライト"), "light after midnight");
    theme.updateContext(time("2026-12-27T21:00:00Z"), true, jst, {}, {}, false, false);
    expect(theme.effective() == QStringLiteral("ダーク"), "dark interval start is inclusive");
    expect(!theme.preview("auto", "schedule", "06:00", "06:00"), "invalid schedule rejected");
    expect(theme.preview("light", "schedule", "22:00", "06:00") && theme.save(), "save fixed light");
    expect(theme.preview("dark", "schedule", "22:00", "06:00"), "preview fixed dark");
    theme.discard();
    expect(theme.effective() == QStringLiteral("ライト"), "discard restores saved appearance");
    theme.updateContext(dawn, true, jst, dawn, dusk, true, false);
    expect(theme.effective() == QStringLiteral("夜間時計"), "quiet clock has its own colors");
    theme.updateContext(dawn, true, jst, dawn, dusk, true, true);
    expect(theme.effective() == QStringLiteral("ダーク"), "dark alert panel over quiet clock");
}
