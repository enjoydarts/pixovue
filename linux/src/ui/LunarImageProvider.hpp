#pragma once

#include <QCache>
#include <QImage>
#include <QMutex>
#include <QMutexLocker>
#include <QQuickImageProvider>
#include <QSize>
#include <QString>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

// Render the NASA LROC color mosaic and LOLA elevation map onto a north-up,
// orthographic lunar disc. The maps are spherical longitude/latitude data;
// the changing solar vector supplies phase and the elevation gradients supply
// restrained local relief.
class LunarImageProvider final : public QQuickImageProvider {
public:
    LunarImageProvider()
        : QQuickImageProvider(QQuickImageProvider::Image), imageCache_(48 * 1024) {}

    QImage requestImage(const QString &id, QSize *size,
                        const QSize &requestedSize) override {
        bool parsed = false;
        const double requestedAge = id.toDouble(&parsed);
        if (!parsed || !std::isfinite(requestedAge) || requestedAge < 0.0 ||
            requestedAge > kSynodicMonth) {
            if (size) *size = QSize();
            return QImage();
        }

        const int requestedSide = std::max(requestedSize.width(), requestedSize.height());
        const int side = std::clamp(requestedSide > 0 ? requestedSide : 480, 128, 1024);
        // A bin is about a quarter degree of phase and avoids repeated work for
        // ages that are visually indistinguishable at the requested size.
        const int phaseBin = static_cast<int>(std::lround(requestedAge * 48.0));
        const QString key = QStringLiteral("%1:%2").arg(side).arg(phaseBin);
        {
            QMutexLocker lock(&mutex_);
            if (const QImage *cached = imageCache_.object(key)) {
                if (size) *size = cached->size();
                return *cached;
            }
        }

        QImage colorMap;
        QImage elevationMap;
        if (!loadMaps(colorMap, elevationMap)) {
            if (size) *size = QSize();
            return QImage();
        }
        const double age = std::min(kSynodicMonth, phaseBin / 48.0);
        QImage image = shade(colorMap, elevationMap, side, age);
        if (size) *size = image.size();

        {
            QMutexLocker lock(&mutex_);
            if (const QImage *cached = imageCache_.object(key)) return *cached;
            const int costKb = std::max(1, static_cast<int>((image.sizeInBytes() + 1023) / 1024));
            imageCache_.insert(key, new QImage(image), costKb);
        }
        return image;
    }

private:
    static constexpr double kSynodicMonth = 29.530588853;
    static constexpr double kTwoPi = 2.0 * std::numbers::pi;
    static constexpr double kHeightRangeOverRadius = 0.012;
    static constexpr double kEarthshine = 0.018;

    bool loadMaps(QImage &colorMap, QImage &elevationMap) {
        QMutexLocker lock(&mutex_);
        if (!mapsLoaded_) {
            colorMap_ = QImage(QStringLiteral(":/pixovue/data/lroc_color_2k.jpg"))
                            .convertToFormat(QImage::Format_RGB32);
            elevationMap_ = QImage(QStringLiteral(":/pixovue/data/ldem_3_8bit.jpg"))
                                .convertToFormat(QImage::Format_Grayscale8);
            mapsLoaded_ = true;
        }
        if (colorMap_.isNull() || elevationMap_.isNull()) return false;
        colorMap = colorMap_;
        elevationMap = elevationMap_;
        return true;
    }

    static double mix(double a, double b, double t) {
        return a + (b - a) * t;
    }

    static double smoothstep(double a, double b, double value) {
        const double t = std::clamp((value - a) / (b - a), 0.0, 1.0);
        return t * t * (3.0 - 2.0 * t);
    }

    static double wrapUnit(double value) {
        value -= std::floor(value);
        return value;
    }

    static QRgb sampleColor(const QImage &image, double u, double v) {
        const double x = wrapUnit(u) * image.width() - 0.5;
        const int rawX0 = static_cast<int>(std::floor(x));
        const double fx = x - rawX0;
        const int x0 = (rawX0 % image.width() + image.width()) % image.width();
        const int x1 = (x0 + 1) % image.width();
        const double y = std::clamp(v * image.height() - 0.5, 0.0,
                                    static_cast<double>(image.height() - 1));
        const int y0 = static_cast<int>(std::floor(y));
        const int y1 = std::min(y0 + 1, image.height() - 1);
        const double fy = y - y0;
        const auto *top = reinterpret_cast<const QRgb *>(image.constScanLine(y0));
        const auto *bottom = reinterpret_cast<const QRgb *>(image.constScanLine(y1));
        const QRgb p00 = top[x0], p10 = top[x1], p01 = bottom[x0], p11 = bottom[x1];
        const auto channel = [fx, fy](int a, int b, int c, int d) {
            return static_cast<int>(std::lround(mix(mix(a, b, fx), mix(c, d, fx), fy)));
        };
        return qRgb(channel(qRed(p00), qRed(p10), qRed(p01), qRed(p11)),
                    channel(qGreen(p00), qGreen(p10), qGreen(p01), qGreen(p11)),
                    channel(qBlue(p00), qBlue(p10), qBlue(p01), qBlue(p11)));
    }

    static double sampleElevation(const QImage &image, double u, double v) {
        const double x = wrapUnit(u) * image.width() - 0.5;
        const int rawX0 = static_cast<int>(std::floor(x));
        const double fx = x - rawX0;
        const int x0 = (rawX0 % image.width() + image.width()) % image.width();
        const int x1 = (x0 + 1) % image.width();
        const double y = std::clamp(v * image.height() - 0.5, 0.0,
                                    static_cast<double>(image.height() - 1));
        const int y0 = static_cast<int>(std::floor(y));
        const int y1 = std::min(y0 + 1, image.height() - 1);
        const double fy = y - y0;
        const auto *top = image.constScanLine(y0);
        const auto *bottom = image.constScanLine(y1);
        return mix(mix(top[x0], top[x1], fx), mix(bottom[x0], bottom[x1], fx), fy) / 255.0;
    }

    static double linearChannel(int value) {
        const double srgb = value / 255.0;
        return srgb <= 0.04045 ? srgb / 12.92
                               : std::pow((srgb + 0.055) / 1.055, 2.4);
    }

    static int srgbChannel(double linear) {
        linear = std::clamp(linear, 0.0, 1.0);
        const double srgb = linear <= 0.0031308 ? 12.92 * linear
                                                 : 1.055 * std::pow(linear, 1.0 / 2.4) - 0.055;
        return static_cast<int>(std::lround(srgb * 255.0));
    }

    static QImage shade(const QImage &colorMap, const QImage &elevationMap,
                        int side, double age) {
        QImage image(side, side, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        const double center = side * 0.5;
        const double radius = center - 1.25;
        const double phase = age / kSynodicMonth * kTwoPi;
        const double sunX = std::sin(phase);
        const double sunZ = -std::cos(phase);
        const double longitudeStep = kTwoPi / elevationMap.width();
        const double latitudeStep = std::numbers::pi / elevationMap.height();

        for (int y = 0; y < side; ++y) {
            auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            const double ny = (center - (y + 0.5)) / radius;
            for (int x = 0; x < side; ++x) {
                const double nx = ((x + 0.5) - center) / radius;
                const double rr = nx * nx + ny * ny;
                if (rr >= 1.0) continue;

                const double nz = std::sqrt(std::max(0.0, 1.0 - rr));
                const double latitude = std::asin(std::clamp(ny, -1.0, 1.0));
                const double longitude = std::atan2(nx, nz);
                const double u = longitude / kTwoPi + 0.5;
                const double v = 0.5 - latitude / std::numbers::pi;

                // Estimate the local slope from the matching LOLA height map.
                // The scale corresponds to the Moon's roughly 20 km global
                // topographic range over its 1737.4 km reference radius.
                const double eastCosine = std::max(0.08, std::cos(latitude));
                const double heightWest = sampleElevation(elevationMap,
                    u - 1.0 / elevationMap.width(), v);
                const double heightEast = sampleElevation(elevationMap,
                    u + 1.0 / elevationMap.width(), v);
                const double heightSouth = sampleElevation(elevationMap,
                    u, v + 1.0 / elevationMap.height());
                const double heightNorth = sampleElevation(elevationMap,
                    u, v - 1.0 / elevationMap.height());
                const double slopeEast = (heightEast - heightWest) * kHeightRangeOverRadius /
                    (2.0 * longitudeStep * eastCosine);
                const double slopeNorth = (heightNorth - heightSouth) * kHeightRangeOverRadius /
                    (2.0 * latitudeStep);

                const double sinLon = std::sin(longitude);
                const double cosLon = std::cos(longitude);
                const double sinLat = std::sin(latitude);
                const double cosLat = std::cos(latitude);
                double normalX = nx - slopeEast * cosLon + slopeNorth * sinLat * sinLon;
                double normalY = ny - slopeNorth * cosLat;
                double normalZ = nz + slopeEast * sinLon + slopeNorth * sinLat * cosLon;
                const double normalLength = std::sqrt(normalX * normalX + normalY * normalY + normalZ * normalZ);
                normalX /= normalLength;
                normalY /= normalLength;
                normalZ /= normalLength;

                const double incidence = normalX * sunX + normalZ * sunZ;
                const double terminator = smoothstep(-0.012, 0.012, incidence);
                const double diffuse = std::max(0.0, incidence);
                const double limb = 0.88 + 0.12 * nz;
                const double illumination = (kEarthshine + (1.0 - kEarthshine) *
                    terminator * diffuse) * limb;
                const QRgb albedo = sampleColor(colorMap, u, v);
                const int red = srgbChannel(linearChannel(qRed(albedo)) * illumination);
                const int green = srgbChannel(linearChannel(qGreen(albedo)) * illumination);
                const int blue = srgbChannel(linearChannel(qBlue(albedo)) * illumination);
                const double edgeDistance = (1.0 - std::sqrt(rr)) * radius;
                const int alpha = static_cast<int>(std::lround(
                    smoothstep(-0.5, 0.5, edgeDistance) * 255.0));
                line[x] = qPremultiply(qRgba(red, green, blue, alpha));
            }
        }
        return image;
    }

    QMutex mutex_;
    QCache<QString, QImage> imageCache_;
    bool mapsLoaded_ = false;
    QImage colorMap_;
    QImage elevationMap_;
};
