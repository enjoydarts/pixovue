#pragma once

#include <QCache>
#include <QImage>
#include <QMutex>
#include <QMutexLocker>
#include <QQuickImageProvider>
#include <QSize>
#include <QString>
#include <QVector>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

// Procedural lunar phase imagery for Qt Quick. This is a deterministic
// calculated illustration, not an observational photograph.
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
        // A 1/48-day step is about 30 minutes, or 0.2 degrees of lunar phase.
        // This avoids regenerating essentially identical frames for live ages.
        const int phaseBin = static_cast<int>(std::lround(requestedAge * 48.0));
        const QString key = QStringLiteral("%1:%2").arg(side).arg(phaseBin);
        {
            QMutexLocker lock(&mutex_);
            if (const QImage *cached = imageCache_.object(key)) {
                if (size) *size = cached->size();
                return *cached;
            }
        }

        const double age = std::min(kSynodicMonth, phaseBin / 48.0);
        const QImage texture = terrainTexture();
        QImage image = shade(texture, side, age);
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
    static constexpr int kTerrainSide = 480;

    struct Crater {
        float x;
        float y;
        float radius;
        float depth;
    };

    struct Maria {
        float x;
        float y;
        float rx;
        float ry;
        float cosine;
        float sine;
        float darkness;
    };

    static double smoothstep(double a, double b, double value) {
        const double t = std::clamp((value - a) / (b - a), 0.0, 1.0);
        return t * t * (3.0 - 2.0 * t);
    }

    static uint32_t hash(uint32_t x, uint32_t y, uint32_t seed) {
        uint32_t n = x * 0x8da6b343U + y * 0xd8163841U + seed * 0xcb1ab31fU;
        n ^= n >> 13;
        n *= 0x85ebca6bU;
        n ^= n >> 16;
        return n;
    }

    static float unitHash(uint32_t x, uint32_t y, uint32_t seed) {
        return static_cast<float>(hash(x, y, seed) & 0x00ffffffU) / 16777215.0f;
    }

    static float valueNoise(float x, float y, int scale, uint32_t seed) {
        const float px = (x + 1.0f) * scale;
        const float py = (y + 1.0f) * scale;
        const int ix = static_cast<int>(std::floor(px));
        const int iy = static_cast<int>(std::floor(py));
        const float fx = px - ix;
        const float fy = py - iy;
        const float ux = fx * fx * (3.0f - 2.0f * fx);
        const float uy = fy * fy * (3.0f - 2.0f * fy);
        const float a = unitHash(ix, iy, seed);
        const float b = unitHash(ix + 1, iy, seed);
        const float c = unitHash(ix, iy + 1, seed);
        const float d = unitHash(ix + 1, iy + 1, seed);
        const float top = a + (b - a) * ux;
        const float bottom = c + (d - c) * ux;
        return top + (bottom - top) * uy;
    }

    QImage terrainTexture() {
        QMutexLocker lock(&mutex_);
        if (terrainCache_.isNull()) terrainCache_ = createTerrainTexture();
        return terrainCache_;
    }

    static QImage createTerrainTexture() {
        QImage texture(kTerrainSide, kTerrainSide, QImage::Format_Grayscale8);
        texture.fill(0);
        QVector<Crater> craters;
        craters.reserve(46);
        uint32_t state = 0x51a7c0deU;
        auto random = [&state]() {
            state = state * 1664525U + 1013904223U;
            return static_cast<float>(state & 0x00ffffffU) / 16777215.0f;
        };
        for (int i = 0; i < 46; ++i) {
            const float angle = random() * 2.0f * std::numbers::pi_v<float>;
            const float distance = std::sqrt(random()) * 0.92f;
            const float sizeRoll = random();
            const float craterRadius = i < 12 ? 0.025f + sizeRoll * 0.045f
                                              : 0.008f + sizeRoll * 0.022f;
            craters.push_back({std::cos(angle) * distance, std::sin(angle) * distance,
                               craterRadius, 0.045f + random() * 0.080f});
        }

        const auto basin = [](float x, float y, float rx, float ry, float angle, float darkness) {
            return Maria{x, y, rx, ry, std::cos(angle), std::sin(angle), darkness};
        };
        const Maria maria[] = {
            basin(-0.38f, -0.25f, 0.26f, 0.16f, -0.32f, 0.27f),
            basin(-0.02f, -0.48f, 0.21f, 0.11f,  0.20f, 0.30f),
            basin( 0.31f, -0.21f, 0.19f, 0.23f,  0.46f, 0.22f),
            basin( 0.10f,  0.13f, 0.25f, 0.17f, -0.18f, 0.34f),
            basin(-0.29f,  0.40f, 0.17f, 0.12f,  0.60f, 0.29f),
            basin( 0.40f,  0.41f, 0.14f, 0.18f, -0.47f, 0.24f)
        };

        const float center = kTerrainSide * 0.5f;
        const float radius = center - 1.0f;
        for (int y = 0; y < kTerrainSide; ++y) {
            auto *line = texture.scanLine(y);
            const float ny = (center - y) / radius;
            for (int x = 0; x < kTerrainSide; ++x) {
                const float nx = (x - center) / radius;
                const float rr = nx * nx + ny * ny;
                if (rr >= 1.0f) {
                    line[x] = 220;
                    continue;
                }

                const float broad = valueNoise(nx + 0.03f, ny - 0.07f, 5, 11);
                const float medium = valueNoise(nx - 0.11f, ny + 0.17f, 17, 27);
                const float fine = valueNoise(nx + 0.19f, ny + 0.23f, 49, 43);
                float albedo = 0.91f + (broad - 0.5f) * 0.105f +
                               (medium - 0.5f) * 0.085f + (fine - 0.5f) * 0.045f;

                for (const Maria &m : maria) {
                    const float dx = nx - m.x;
                    const float dy = ny - m.y;
                    const float rx = (dx * m.cosine + dy * m.sine) / m.rx;
                    const float ry = (-dx * m.sine + dy * m.cosine) / m.ry;
                    const float distance = std::sqrt(rx * rx + ry * ry);
                    const float warped = distance + (broad - 0.5f) * 0.20f + (medium - 0.5f) * 0.12f;
                    const float coverage = 1.0f - static_cast<float>(smoothstep(0.76, 1.18, warped));
                    albedo *= 1.0f - coverage * m.darkness;
                }

                // Crater centers are spatially sparse; this low-resolution
                // relief map is computed once and reused for every phase.
                for (const Crater &crater : craters) {
                    const float dx = nx - crater.x;
                    const float dy = ny - crater.y;
                    const float distanceSquared = dx * dx + dy * dy;
                    const float outerRim = crater.radius * 1.30f;
                    if (distanceSquared >= outerRim * outerRim) continue;
                    const float scaled = std::sqrt(distanceSquared) / crater.radius;
                    const float bowl = 1.0f - static_cast<float>(smoothstep(0.42, 0.91, scaled));
                    const float rimDistance = (scaled - 0.91f) / 0.12f;
                    const float rim = std::exp(-(rimDistance * rimDistance));
                    albedo -= bowl * crater.depth;
                    albedo += rim * crater.depth * 0.56f;
                }

                const float grain = (unitHash(static_cast<uint32_t>(x),
                                              static_cast<uint32_t>(y), 91) - 0.5f) * 0.025f;
                albedo = std::clamp(albedo + grain, 0.45f, 1.0f);
                line[x] = static_cast<uchar>(std::lround(albedo * 255.0f));
            }
        }
        return texture;
    }

    static QImage shade(const QImage &terrain, int side, double age) {
        QImage image(side, side, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        const double center = side * 0.5;
        const double radius = center - 1.25;
        const double phase = age / kSynodicMonth * 2.0 * std::numbers::pi;
        const double edgeLimit = 1.0 + 0.5 / radius;
        const double sunX = std::sin(phase);
        const double sunZ = -std::cos(phase);
        const double scale = static_cast<double>(terrain.width()) / side;

        for (int y = 0; y < side; ++y) {
            auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            const double ny = (center - y) / radius;
            const double tyf = std::clamp((y + 0.5) * scale - 0.5,
                                          0.0, static_cast<double>(terrain.height() - 1));
            const int ty0 = static_cast<int>(tyf);
            const int ty1 = std::min(ty0 + 1, terrain.height() - 1);
            const double tyMix = tyf - ty0;
            const auto *terrainLine0 = terrain.constScanLine(ty0);
            const auto *terrainLine1 = terrain.constScanLine(ty1);
            for (int x = 0; x < side; ++x) {
                const double nx = (x - center) / radius;
                const double rr = nx * nx + ny * ny;
                if (rr >= edgeLimit * edgeLimit) continue;
                const double nz = std::sqrt(std::max(0.0, 1.0 - rr));
                const double dot = nx * sunX + nz * sunZ;
                const double terminator = smoothstep(-0.032, 0.032, dot);
                const double diffuse = std::max(0.0, dot);
                const double limb = 0.84 + 0.16 * nz;
                // Earthshine remains visible as a restrained blue-gray fill.
                const double light = (0.105 + 0.895 * terminator *
                                      (0.23 + 0.77 * diffuse)) * limb;
                const double txf = std::clamp((x + 0.5) * scale - 0.5,
                                              0.0, static_cast<double>(terrain.width() - 1));
                const int tx0 = static_cast<int>(txf);
                const int tx1 = std::min(tx0 + 1, terrain.width() - 1);
                const double txMix = txf - tx0;
                const double top = terrainLine0[tx0] + (terrainLine0[tx1] - terrainLine0[tx0]) * txMix;
                const double bottom = terrainLine1[tx0] + (terrainLine1[tx1] - terrainLine1[tx0]) * txMix;
                const double albedo = (top + (bottom - top) * tyMix) / 220.0;
                const double subtle = (1.0 - nz) * 0.025;
                const int red = std::clamp(static_cast<int>(std::lround((18.0 + 206.0 * albedo) * light)), 0, 255);
                const int green = std::clamp(static_cast<int>(std::lround((24.0 + 207.0 * albedo) * light)), 0, 255);
                const int blue = std::clamp(static_cast<int>(std::lround((35.0 + 211.0 * albedo) * light + subtle * 255.0)), 0, 255);
                const double edgeDistance = (1.0 - std::sqrt(rr)) * radius;
                const int alpha = std::clamp(static_cast<int>(std::lround(smoothstep(-0.5, 0.5, edgeDistance) * 255.0)), 0, 255);
                line[x] = qPremultiply(qRgba(red, green, blue, alpha));
            }
        }
        return image;
    }

    QMutex mutex_;
    QCache<QString, QImage> imageCache_;
    QImage terrainCache_;
};
