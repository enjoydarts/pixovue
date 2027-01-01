#pragma once

#include <QElapsedTimer>
#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QFontInfo>
#include <QFontMetricsF>
#include <QGlyphRun>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRawFont>
#include <QScreen>
#include <QSGRendererInterface>
#include <QTimer>
#include <QTextLayout>
#include <QVariant>

#include <algorithm>
#include <utility>

namespace pixovue::linuxapp {

// Fixture-only runtime diagnostics. This inspects the real QML item tree after
// layout; it does not connect to Core or alter scene state.
class SignatureDiagnostics final : public QObject {
public:
    SignatureDiagnostics(QQuickWindow *window, QString outputPath, QObject *parent = nullptr)
        : QObject(parent), window_(window), outputPath_(std::move(outputPath)) {
        connect(window_, &QQuickWindow::frameSwapped, this, [this] {
            if (started_) frameTimes_.push_back(frameClock_.nsecsElapsed() / 1.0e6);
            frameClock_.restart();
            started_ = true;
        });
        QTimer::singleShot(1500, this, [this] { writeReport(); });
    }

private:
    static QVariant read(QObject *object, const char *name) {
        const auto index = object->metaObject()->indexOfProperty(name);
        return index < 0 ? QVariant{} : object->metaObject()->property(index).read(object);
    }

    static QString graphicsApiName(QSGRendererInterface::GraphicsApi api) {
        switch (api) {
        case QSGRendererInterface::Software: return QStringLiteral("Software");
        case QSGRendererInterface::OpenVG: return QStringLiteral("OpenVG");
        case QSGRendererInterface::OpenGL: return QStringLiteral("OpenGL");
        case QSGRendererInterface::Direct3D11: return QStringLiteral("Direct3D11");
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
        case QSGRendererInterface::Direct3D12: return QStringLiteral("Direct3D12");
#endif
        case QSGRendererInterface::Vulkan: return QStringLiteral("Vulkan");
        case QSGRendererInterface::Metal: return QStringLiteral("Metal");
        case QSGRendererInterface::Null: return QStringLiteral("Null");
        case QSGRendererInterface::Unknown: return QStringLiteral("Unknown");
        }
        return QStringLiteral("Unknown");
    }

    static bool cjk(uint codePoint) {
        return (codePoint >= 0x3400 && codePoint <= 0x9fff) ||
               (codePoint >= 0xf900 && codePoint <= 0xfaff) ||
               (codePoint >= 0x20000 && codePoint <= 0x3134f);
    }

    static QJsonArray digitMetrics(const QFont &font) {
        const QRawFont raw = QRawFont::fromFont(font);
        const QFontMetricsF effective(font);
        QJsonArray digits;
        for (int digit = 0; digit <= 9; ++digit) {
            const QString glyph(QChar(u'0' + digit));
            const auto indexes = raw.isValid() ? raw.glyphIndexesForString(glyph) : QVector<quint32>{};
            const auto advances = indexes.isEmpty() ? QVector<QPointF>{} : raw.advancesForGlyphIndexes(indexes);
            digits.append(QJsonObject{
                {"digit", QString::number(digit)},
                {"rawGlyphIndex", indexes.isEmpty() ? 0 : static_cast<int>(indexes.constFirst())},
                {"rawAdvancePx", advances.isEmpty() ? 0.0 : advances.constFirst().x()},
                {"effectiveAdvancePx", effective.horizontalAdvance(glyph)},
                {"missingInPrimaryRawFont", indexes.isEmpty() || indexes.constFirst() == 0}
            });
        }
        return digits;
    }

    static QJsonArray cjkMetrics(const QString &text, const QFont &font) {
        const QRawFont raw = QRawFont::fromFont(font);
        const QFontMetricsF effective(font);
        QJsonArray glyphs;
        QSet<uint> seen;
        const auto points = text.toUcs4();
        for (const auto point : points) {
            if (!cjk(point) || seen.contains(point)) continue;
            seen.insert(point);
            const char32_t codePoint32 = static_cast<char32_t>(point);
            const QString character = QString::fromUcs4(&codePoint32, 1);
            const auto indexes = raw.isValid() ? raw.glyphIndexesForString(character) : QVector<quint32>{};
            QTextLayout layout(character, font);
            layout.beginLayout();
            auto line = layout.createLine();
            if (line.isValid()) line.setLineWidth(4096);
            layout.endLayout();
            const auto runs = layout.glyphRuns();
            const QRawFont resolved = runs.isEmpty() ? QRawFont{} : runs.constFirst().rawFont();
            const auto resolvedIndexes = runs.isEmpty() ? QVector<quint32>{} : runs.constFirst().glyphIndexes();
            const auto resolvedAdvances = runs.isEmpty() ? QVector<QPointF>{} : runs.constFirst().rawFont().advancesForGlyphIndexes(resolvedIndexes);
            glyphs.append(QJsonObject{
                {"character", character}, {"codePoint", static_cast<qint64>(point)},
                {"primaryRawGlyphIndex", indexes.isEmpty() ? 0 : static_cast<int>(indexes.constFirst())},
                {"missingInPrimaryRawFont", indexes.isEmpty() || indexes.constFirst() == 0},
                {"resolvedFontFamily", resolved.isValid() ? resolved.familyName() : QString{}},
                {"resolvedGlyphIndex", resolvedIndexes.isEmpty() ? 0 : static_cast<int>(resolvedIndexes.constFirst())},
                {"resolvedFontAdvancePx", resolvedAdvances.isEmpty() ? 0.0 : resolvedAdvances.constFirst().x()},
                {"effectiveAdvancePx", effective.horizontalAdvance(character)}
            });
            if (seen.size() >= 12) break;
        }
        return glyphs;
    }

    static QJsonArray scrollAncestors(QQuickItem *item) {
        QJsonArray ancestors;
        for (auto *parent = item->parentItem(); parent; parent = parent->parentItem()) {
            if (!parent->inherits("QQuickFlickable") && parent->metaObject()->indexOfProperty("contentY") < 0) continue;
            ancestors.append(QJsonObject{
                {"objectName", parent->objectName()}, {"className", parent->metaObject()->className()},
                {"x", parent->x()}, {"y", parent->y()}, {"width", parent->width()}, {"height", parent->height()},
                {"contentX", read(parent, "contentX").toDouble()}, {"contentY", read(parent, "contentY").toDouble()},
                {"clip", parent->clip()}
            });
        }
        return ancestors;
    }

    static void walk(QQuickItem *item, const QRectF &viewport, QJsonArray &texts, int &visibleItems) {
        if (!item) return;
        if (item->isVisible()) ++visibleItems;
        const auto textIndex = item->metaObject()->indexOfProperty("text");
        if (textIndex >= 0) {
            const QString text = read(item, "text").toString();
            const QFont font = read(item, "font").value<QFont>();
            const QFontInfo resolved(font);
            const QFontMetricsF metrics(font);
            const QRawFont raw = QRawFont::fromFont(font);
            const QRectF localBounds(0, 0, item->width(), item->height());
            const QRectF sceneBounds = item->mapRectToScene(localBounds);
            const QRectF visibleBounds = sceneBounds.intersected(viewport);
            bool effectiveClip = false;
            auto clipArea = viewport;
            for (auto *ancestor = item; ancestor; ancestor = ancestor->parentItem()) {
                if (!ancestor->clip()) continue;
                effectiveClip = true;
                clipArea = clipArea.intersected(ancestor->mapRectToScene(ancestor->clipRect()));
            }
            const auto ink = metrics.tightBoundingRect(text);
            const auto origin = item->mapToScene(QPointF(0, 0));
            const double scaleX = item->width() > 0 ? sceneBounds.width() / item->width() : 0;
            const double scaleY = item->height() > 0 ? sceneBounds.height() / item->height() : 0;
            QJsonObject value{
                {"objectName", item->objectName()}, {"className", item->metaObject()->className()}, {"text", text},
                {"x", item->x()}, {"y", item->y()}, {"width", item->width()}, {"height", item->height()},
                {"logicalAbsoluteX", origin.x()}, {"logicalAbsoluteY", origin.y()},
                {"sceneBounds", QJsonArray{sceneBounds.x(), sceneBounds.y(), sceneBounds.width(), sceneBounds.height()}},
                {"viewportIntersection", QJsonArray{visibleBounds.x(), visibleBounds.y(), visibleBounds.width(), visibleBounds.height()}},
                {"visible", item->isVisible()}, {"intersectsViewport", !visibleBounds.isEmpty()},
                {"fullyOutsideViewport", visibleBounds.isEmpty()}, {"effectivelyClipped", effectiveClip},
                {"scrollAncestors", scrollAncestors(item)}, {"effectiveSceneScaleX", scaleX}, {"effectiveSceneScaleY", scaleY},
                {"effectiveStageScaleX", scaleX}, {"effectiveStageScaleY", scaleY},
                {"fontFamily", font.family()}, {"resolvedFontFamily", resolved.family()},
                {"rawFontFamily", raw.isValid() ? raw.familyName() : QString{}},
                {"fontExactMatch", resolved.exactMatch()}, {"fontPixelSize", font.pixelSize()},
                {"resolvedFontPixelSize", resolved.pixelSize()}, {"fontPointSize", font.pointSizeF()},
                {"clipArea", QJsonArray{clipArea.x(), clipArea.y(), clipArea.width(), clipArea.height()}},
                {"inkRect", QJsonArray{ink.x(), ink.y(), ink.width(), ink.height()}},
                {"baseline", item->baselineOffset()}, {"lineCount", read(item, "lineCount").toInt()},
                {"horizontalAlignment", read(item, "horizontalAlignment").toInt()},
                {"verticalAlignment", read(item, "verticalAlignment").toInt()},
                {"paintedWidth", QJsonValue::fromVariant(read(item, "paintedWidth"))},
                {"paintedHeight", QJsonValue::fromVariant(read(item, "paintedHeight"))},
                {"fontMetricsAdvancePx", metrics.horizontalAdvance(text)},
                {"truncated", QJsonValue::fromVariant(read(item, "truncated"))},
                {"elide", QJsonValue::fromVariant(read(item, "elide"))},
                {"wrapMode", read(item, "wrapMode").toInt()}, {"clip", item->clip()},
                {"manropeDigitMetrics", digitMetrics(font)}, {"cjkGlyphMetrics", cjkMetrics(text, font)}
            };
            texts.append(value);
        }
        const auto children = item->childItems();
        for (auto *child : children) walk(child, viewport, texts, visibleItems);
    }

    void writeReport() {
        if (!window_) return;
        QJsonArray texts;
        int visibleItems = 0;
        const QRectF viewport(0, 0, window_->width(), window_->height());
        for (auto *item : window_->contentItem()->childItems()) walk(item, viewport, texts, visibleItems);
        std::sort(frameTimes_.begin(), frameTimes_.end());
        const auto percentile = [this](double p) {
            if (frameTimes_.isEmpty()) return 0.0;
            const auto index = std::min(frameTimes_.size() - 1, qsizetype(p * (frameTimes_.size() - 1)));
            return frameTimes_.at(index);
        };
        QJsonArray frames;
        for (const auto frame : frameTimes_) frames.append(frame);
        const auto screen = window_->screen();
        const auto dpr = window_->devicePixelRatio();
        const auto *renderer = window_->rendererInterface();
        const auto api = renderer ? renderer->graphicsApi() : QSGRendererInterface::Unknown;
        const QJsonObject report{
            {"schema", "pixovue.signature-diagnostics.v2"},
            {"logicalSize", QJsonArray{window_->width(), window_->height()}},
            {"physicalPixelSize", QJsonArray{qRound(window_->width() * dpr), qRound(window_->height() * dpr)}},
            {"windowDevicePixelRatio", dpr}, {"screenDevicePixelRatio", screen ? screen->devicePixelRatio() : 0.0},
            {"screenGeometry", screen ? QJsonArray{screen->geometry().x(), screen->geometry().y(), screen->geometry().width(), screen->geometry().height()} : QJsonArray{}},
            {"screenPhysicalSizeMm", screen ? QJsonArray{screen->physicalSize().width(), screen->physicalSize().height()} : QJsonArray{}},
            {"screenRefreshRateHz", screen ? screen->refreshRate() : 0.0},
            {"platform", QGuiApplication::platformName()}, {"graphicsApi", graphicsApiName(api)},
            {"graphicsApiEnum", static_cast<int>(api)},
            {"visibleItemCount", visibleItems}, {"textItems", texts},
            {"frameMeasurementWindowMs", 1500}, {"frameSampleCount", frameTimes_.size()},
            {"frameIntervalMs", frames}, {"frameIntervalP50Ms", percentile(0.50)},
            {"frameIntervalP95Ms", percentile(0.95)},
            {"installedFontFamilyCount", QFontDatabase::families().size()}
        };
        QFile output(outputPath_);
        if (output.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            output.write(QJsonDocument(report).toJson(QJsonDocument::Indented));
            output.close();
            QCoreApplication::exit(0);
        } else {
            qCritical("Could not write signature diagnostics report '%s': %s",
                      qPrintable(outputPath_), qPrintable(output.errorString()));
            QCoreApplication::exit(5);
        }
    }

    QQuickWindow *window_;
    QString outputPath_;
    QElapsedTimer frameClock_;
    QVector<double> frameTimes_;
    bool started_ = false;
};

} // namespace pixovue::linuxapp
