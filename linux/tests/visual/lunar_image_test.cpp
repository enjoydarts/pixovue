#include "LunarImageProvider.hpp"

#include <QCoreApplication>
#include <QDebug>
#include <QRect>

namespace {
int failures = 0;

double meanBrightness(const QImage &image, const QRect &region) {
    int sum = 0;
    for (int y = region.top(); y <= region.bottom(); ++y) {
        for (int x = region.left(); x <= region.right(); ++x)
            sum += qGray(image.pixel(x, y));
    }
    return static_cast<double>(sum) / (region.width() * region.height());
}

void expect(bool condition, const char *message) {
    if (condition) return;
    qCritical().noquote() << message;
    ++failures;
}
}

int main(int argc, char *argv[]) {
    QCoreApplication application(argc, argv);
    LunarImageProvider provider;
    const QSize dimensions(256, 256);
    QSize actual;

    for (const auto *invalid : {"", "nan", "-0.1", "29.6"}) {
        actual = dimensions;
        expect(provider.requestImage(QString::fromLatin1(invalid), &actual, dimensions).isNull()
                   && !actual.isValid(),
               "Invalid ages should not produce a disc");
    }

    const auto newMoon = provider.requestImage(QStringLiteral("0"), &actual, dimensions);
    expect(newMoon.size() == dimensions && actual == dimensions,
           "Valid ages should produce the requested square");
    const auto waxing = provider.requestImage(QStringLiteral("7.3826"), nullptr, dimensions);
    const auto fullMoon = provider.requestImage(QStringLiteral("14.7653"), nullptr, dimensions);
    const auto waning = provider.requestImage(QStringLiteral("22.1479"), nullptr, dimensions);

    const QPoint center(128, 128);
    const QPoint left(62, 128);
    const QPoint right(194, 128);
    expect(qAlpha(fullMoon.pixel(0, 0)) == 0 && qAlpha(fullMoon.pixel(center)) == 255,
           "The disc should be circular with a transparent background");
    expect(qGray(newMoon.pixel(center)) < 40 && qGray(fullMoon.pixel(center)) > 145,
           "A new moon should be shadowed and a full moon should be illuminated");
    expect(qGray(waxing.pixel(right)) > qGray(waxing.pixel(left)) + 50,
           "The waxing quarter should be illuminated on the right");
    expect(qGray(waning.pixel(left)) > qGray(waning.pixel(right)) + 50,
           "The waning quarter should be illuminated on the left");
    // Sample the basin at (-0.38, -0.25) and a highland near (0.03, 0.45).
    // Their pixel centers have the same distance from the center of the disc.
    const QRect basin(77, 156, 7, 7);
    const QRect highland(129, 68, 7, 7);
    expect(meanBrightness(fullMoon, basin) + 20 < meanBrightness(fullMoon, highland),
           "The full moon should preserve contrast between a basin and highland at the same radial distance");

    const auto nearby = provider.requestImage(QStringLiteral("7.3827"), &actual, dimensions);
    expect(nearby == waxing && actual == dimensions,
           "Nearby ages should reuse the same phase and report the image size");
    expect(provider.requestImage(QStringLiteral("29.530588853"), &actual, QSize(1, 1)).size() == QSize(128, 128),
           "The end of the lunar cycle should render at the minimum resolution");
    return failures == 0 ? 0 : 1;
}
