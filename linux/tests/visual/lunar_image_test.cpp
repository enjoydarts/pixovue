#include "LunarImageProvider.hpp"

#include <QCoreApplication>
#include <QDebug>
#include <QImage>
#include <QPoint>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <tuple>

namespace {
int failures = 0;

void expect(bool condition, const char *message) {
    if (condition) return;
    qCritical().noquote() << message;
    ++failures;
}

QPoint discPoint(double longitudeDegrees, double latitudeDegrees, int side) {
    const double center = side * 0.5;
    const double radius = center - 1.25;
    const double longitude = longitudeDegrees * std::numbers::pi / 180.0;
    const double latitude = latitudeDegrees * std::numbers::pi / 180.0;
    const double x = center + radius * std::cos(latitude) * std::sin(longitude) - 0.5;
    const double y = center - radius * std::sin(latitude) - 0.5;
    return QPoint(static_cast<int>(std::lround(x)), static_cast<int>(std::lround(y)));
}

QRgb mapPoint(const QImage &map, double longitudeDegrees, double latitudeDegrees) {
    const double u = longitudeDegrees / 360.0 + 0.5;
    const double v = 0.5 - latitudeDegrees / 180.0;
    const int x = (static_cast<int>(std::lround(u * map.width() - 0.5)) % map.width() + map.width()) % map.width();
    const int y = std::clamp(static_cast<int>(std::lround(v * map.height() - 0.5)), 0, map.height() - 1);
    return map.pixel(x, y);
}

bool nearColor(QRgb actual, QRgb reference, int tolerance = 52) {
    return std::abs(qRed(actual) - qRed(reference)) <= tolerance &&
           std::abs(qGreen(actual) - qGreen(reference)) <= tolerance &&
           std::abs(qBlue(actual) - qBlue(reference)) <= tolerance;
}

int litChannel(int value, double illumination) {
    const double srgb = value / 255.0;
    const double linear = srgb <= 0.04045 ? srgb / 12.92
                                          : std::pow((srgb + 0.055) / 1.055, 2.4);
    const double lit = std::clamp(linear * illumination, 0.0, 1.0);
    const double encoded = lit <= 0.0031308 ? 12.92 * lit
                                             : 1.055 * std::pow(lit, 1.0 / 2.4) - 0.055;
    return static_cast<int>(std::lround(encoded * 255.0));
}

QRgb expectedFullColor(QRgb albedo, double longitudeDegrees, double latitudeDegrees) {
    const double longitude = longitudeDegrees * std::numbers::pi / 180.0;
    const double latitude = latitudeDegrees * std::numbers::pi / 180.0;
    const double incidence = std::cos(latitude) * std::cos(longitude);
    const double terminator = std::clamp((incidence + 0.012) / 0.024, 0.0, 1.0);
    const double easedTerminator = terminator * terminator * (3.0 - 2.0 * terminator);
    const double limb = 0.88 + 0.12 * incidence;
    const double illumination = (0.018 + 0.982 * easedTerminator * std::max(0.0, incidence)) * limb;
    return qRgb(litChannel(qRed(albedo), illumination),
                litChannel(qGreen(albedo), illumination),
                litChannel(qBlue(albedo), illumination));
}

double gray(QRgb pixel) {
    return qGray(pixel);
}
}

int main(int argc, char *argv[]) {
    QCoreApplication application(argc, argv);
    LunarImageProvider provider;
    const QSize dimensions(256, 256);
    QSize actual;

    const QImage colorMap(QStringLiteral(":/pixovue/data/lroc_color_2k.jpg"));
    const QImage elevationMap(QStringLiteral(":/pixovue/data/ldem_3_8bit.jpg"));
    expect(colorMap.size() == QSize(2048, 1024), "The NASA LROC color map resource should be embedded at 2K");
    expect(elevationMap.size() == QSize(1024, 512), "The NASA LOLA elevation map resource should be embedded");
    if (colorMap.isNull() || elevationMap.isNull()) return 1;

    for (const auto *invalid : {"", "nan", "-0.1", "29.6"}) {
        actual = dimensions;
        expect(provider.requestImage(QString::fromLatin1(invalid), &actual, dimensions).isNull() && !actual.isValid(),
               "Invalid ages should not produce a disc");
    }

    const auto newMoon = provider.requestImage(QStringLiteral("0"), &actual, dimensions);
    expect(newMoon.size() == dimensions && actual == dimensions,
           "Valid ages should produce the requested square");
    const auto waxing = provider.requestImage(QStringLiteral("7.3826"), nullptr, dimensions);
    const auto fullMoon = provider.requestImage(QStringLiteral("14.7653"), nullptr, dimensions);
    const auto waning = provider.requestImage(QStringLiteral("22.1479"), nullptr, dimensions);

    expect(qAlpha(fullMoon.pixel(0, 0)) == 0 && qAlpha(fullMoon.pixel(QPoint(128, 128))) == 255,
           "The disc should be circular with a transparent background");
    const QPoint center(128, 128);
    expect(gray(newMoon.pixel(center)) + 45 < gray(fullMoon.pixel(center)),
           "A new moon should be much darker than a full moon at the same surface point");

    const QPoint left(62, 128);
    const QPoint right(194, 128);
    expect(gray(waxing.pixel(right)) > gray(waxing.pixel(left)) + 25,
           "The waxing quarter should be illuminated on the right");
    expect(gray(waning.pixel(left)) > gray(waning.pixel(right)) + 25,
           "The waning quarter should be illuminated on the left");

    // Check known longitude/latitude positions against the real equirectangular
    // map. These samples also catch a north/south flip or a misplaced 0° meridian.
    for (const auto &[longitude, latitude, label] : {
             std::tuple{0.0, 0.0, "equator at the centered 0 degree meridian"},
             std::tuple{-15.6, 32.8, "Mare Imbrium"},
             std::tuple{30.0, 20.0, "eastern near-side highland"},
             std::tuple{0.0, 55.0, "northern hemisphere"},
             std::tuple{0.0, -55.0, "southern hemisphere"}}) {
        const QPoint point = discPoint(longitude, latitude, dimensions.width());
        const QRgb rendered = fullMoon.pixel(point);
        const QRgb baseColor = expectedFullColor(mapPoint(colorMap, longitude, latitude), longitude, latitude);
        expect(nearColor(rendered, baseColor, 48),
               (std::string("Full phase should preserve the NASA map at ") + label).c_str());
    }

    // A real LOLA surface has non-flat elevation; keep checking this source
    // independently so a missing or flat resource cannot silently pass.
    int minimumHeight = 255;
    int maximumHeight = 0;
    for (int y = 0; y < elevationMap.height(); y += 8) {
        for (int x = 0; x < elevationMap.width(); x += 8) {
            const int value = qGray(elevationMap.pixel(x, y));
            minimumHeight = std::min(minimumHeight, value);
            maximumHeight = std::max(maximumHeight, value);
        }
    }
    expect(maximumHeight - minimumHeight > 40,
           "The LOLA displacement map should contain visible lunar relief");

    const auto nearby = provider.requestImage(QStringLiteral("7.3827"), &actual, dimensions);
    expect(nearby == waxing && actual == dimensions,
           "Nearby ages should reuse the same phase and report the image size");
    expect(provider.requestImage(QStringLiteral("29.530588853"), &actual, QSize(1, 1)).size() == QSize(128, 128),
           "The end of the lunar cycle should render at the minimum resolution");
    return failures == 0 ? 0 : 1;
}
