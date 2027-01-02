#pragma once
#include "D1001Progress.hpp"
#include <esp_heap_caps.h>

#include "Antialias.hpp"
#include "DevicePlatform.hpp"
#include "FramebufferRegion.hpp"
#include "SmoothFont.hpp"
#include "StatusOverlay.hpp"
#include "render.hpp"

namespace pixovue {
struct RenderResources {
  uint8_t* gradient = nullptr;
  uint64_t gradientKey = 0;
  uint8_t* clockBase = nullptr;
  size_t clockCapacity = 0;
  bool clockValid = false;
  int patchX = 0, patchY = 0, patchW = 0, patchH = 0;
  uint8_t* statusBase = nullptr;
  size_t statusCapacity = 0;
  uint8_t* mapBase = nullptr;
  size_t mapCapacity = 0;
  uint64_t mapKey = 0;
  int mapX=0, mapY=0, mapW=0, mapH=0, mapBpp=0;
  bool mapValid = false;
  bool statusValid = false;
  StatusOverlayRect statusRect{};
  void invalidateClock() { clockValid = false; }
  void invalidateStatus() { statusValid = false; }
  ~RenderResources() {
    if (gradient) heap_caps_free(gradient);
    if (clockBase) heap_caps_free(clockBase);
    if (statusBase) heap_caps_free(statusBase);
    if (mapBase) heap_caps_free(mapBase);
  }
};
class DisplayCanvas final : public Canvas, public aa::PixelWriter {
  miruba::DevicePlatform& platform_;
  lgfx::LovyanGFX& display_;
  RenderResources& resources_;
  quality::Settings quality_;
  bool cacheClock_ = false;
  mutable uint32_t checkpointAt_ = 0;
  SceneId scene_ = SceneId::Clock;
  static uint32_t packed(Color c) { return uint32_t(c.r) << 16 | uint32_t(c.g) << 8 | c.b; }
  static uint32_t packed(aa::Rgb c) { return uint32_t(c.r) << 16 | uint32_t(c.g) << 8 | c.b; }
  static uint32_t packed(quality::ColorF c) { return packed(color8(c)); }
  static bool ipaSupports(std::string_view value) {
    lgfx::FontMetrics metrics{};
    fonts::lgfxJapanGothic_40.getDefaultMetric(&metrics);
    for (size_t i = 0; i < value.size();) {
      uint8_t lead = value[i++];
      uint32_t cp = lead;
      unsigned count = 0;
      if (lead >= 0xf0)
        return false;
      else if (lead >= 0xe0) {
        cp = lead & 15;
        count = 2;
      } else if (lead >= 0xc0) {
        cp = lead & 31;
        count = 1;
      }
      if (i + count > value.size()) return false;
      for (unsigned j = 0; j < count; ++j) {
        uint8_t tail = value[i++];
        if ((tail & 0xc0) != 0x80) return false;
        cp = cp << 6 | (tail & 63);
      }
      if (!fonts::lgfxJapanGothic_40.updateFontMetric(&metrics, cp)) return false;
    }
    return true;
  }
  bool performance() const { return quality_.mode == quality::RenderQuality::Performance; }
  uint64_t gradientKey(const std::vector<quality::Stop>& stops, const GradientOptions& options,
                       quality::Settings q) const {
    uint64_t hash = 1469598103934665603ULL;
    auto add = [&](uint32_t value) { hash = (hash ^ value) * 1099511628211ULL; };
    for (auto stop : stops) {
      add(uint32_t(stop.position * 100000));
      add(packed(stop.color));
    }
    add(unsigned(q.mode));
    add(unsigned(q.dither));
    add(unsigned(q.interpolation));
    add(q.dithering);
    add(options.radial);
    add(options.horizontal);
    add(options.simulate565);
    add(options.legacy);
    add(packed(options.glowColor));
    add(uint32_t(options.glowStrength * 10000));
    add(platform_.colorBits());
    add(platform_.orientationGeneration());
    return hash;
  }

 public:
  DisplayCanvas(miruba::DevicePlatform& platform, RenderResources& resources, quality::RenderQuality mode,
                bool dithering, SceneId scene = SceneId::Clock, bool cacheClock = false)
      : platform_(platform),
        display_(platform.display()),
        resources_(resources),
        cacheClock_(cacheClock),
        scene_(scene) {
    quality_.mode = mode;
    quality_.dithering = dithering;
    quality_.interpolation = mode == quality::RenderQuality::Balanced ? quality::Interpolation::LinearRgb
                                                                      : quality::Interpolation::OKLab;
    quality_.dither =
        mode == quality::RenderQuality::Balanced ? quality::Dither::Bayer4 : quality::Dither::Bayer8;
  }
  int width() const override { return display_.width(); }
  int height() const override { return display_.height(); }
  bool restoreGradientRegion(int x,int y,int w,int h) {
    return copyFramebufferRegion(static_cast<uint8_t*>(platform_.framebuffer()),resources_.gradient,
                                 width(),height(),platform_.bytesPerPixel(),x,y,w,h,platform_.orientation());
  }
  void renderCheckpoint() override {
    const uint32_t now = millis();
    if (uint32_t(now - checkpointAt_) >= 12) {
      checkpointAt_ = now;
      vTaskDelay(1);
    }
  }
  uint64_t regionKey(uint64_t key,int x,int y,int w,int h) const {
    return key ^ platform_.orientationGeneration() ^ (uint64_t(uint32_t(x)) << 32) ^ uint32_t(y) ^
        (uint64_t(uint32_t(w)) << 17) ^ (uint64_t(uint32_t(h)) << 1) ^
        (uint64_t(platform_.colorBits()) << 56) ^ (uint64_t(quality_.mode) << 48) ^ quality_.dithering;
  }
  bool restoreCachedRegion(uint64_t key, int x, int y, int w, int h) override {
    auto& r = resources_;
    const uint64_t fullKey = regionKey(key,x,y,w,h);
    return r.mapValid && r.mapKey == fullKey && r.mapX == x && r.mapY == y && r.mapW == w && r.mapH == h &&
        r.mapBpp == platform_.bytesPerPixel() && restoreFramebufferRegion(
            static_cast<uint8_t*>(platform_.framebuffer()), width(), height(), platform_.bytesPerPixel(),
            x, y, w, h, r.mapBase, r.mapCapacity, platform_.orientation());
  }
  void captureCachedRegion(uint64_t key, int x, int y, int w, int h) override {
    auto& r = resources_;
    r.mapValid = false;
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > width() || y + h > height()) return;
    const size_t need = size_t(w) * h * platform_.bytesPerPixel();
    if (need > r.mapCapacity) {
      if (r.mapBase) heap_caps_free(r.mapBase);
      r.mapBase = static_cast<uint8_t*>(heap_caps_malloc(need, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
      r.mapCapacity = r.mapBase ? need : 0;
    }
    if (!r.mapBase) return;
    r.mapKey = regionKey(key,x,y,w,h);
    r.mapX=x; r.mapY=y; r.mapW=w; r.mapH=h; r.mapBpp=platform_.bytesPerPixel();
    r.mapValid = captureFramebufferRegion(static_cast<const uint8_t*>(platform_.framebuffer()), width(), height(),
        r.mapBpp, x, y, w, h, r.mapBase, r.mapCapacity, platform_.orientation());
  }
  aa::Rgb read(int x, int y) const override {
    auto c = platform_.readRgb(x, y);
    return {uint8_t(c >> 16), uint8_t(c >> 8), uint8_t(c)};
  }
  void write(int x, int y, aa::Rgb c) override {
    if (x >= 0 && y >= 0 && x < width() && y < height()) platform_.writeRgb(x, y, packed(c));
  }
  void span(int x, int y, int count, aa::Rgb c) override { display_.fillRect(x, y, count, 1, packed(c)); }
  void fill(Color c) override { display_.fillScreen(packed(c)); }
  void rect(int x, int y, int w, int h, Color c) override { display_.fillRect(x, y, w, h, packed(c)); }
  bool mapPng(int x, int y, int w, int h, const uint8_t* data, size_t bytes) override {
    if (!data || !bytes || w <= 0 || h <= 0) return false;
    // Journey cache PNGs have a validated 512×512 IHDR. LovyanGFX maxWidth/
    // maxHeight clip rather than resize, so provide explicit uniform zoom.
    if (w > 512 || h > 512) return false;
    return display_.drawPng(data, bytes, x, y, 0, 0, 0, 0, float(w) / 512.0f, float(h) / 512.0f);
  }
  bool imageRgb565(int x,int y,int w,int h,int sourceW,int sourceH,const uint8_t* data,size_t bytes) override {
    PX_TIME(Pixels);
    if(!data||w<=0||h<=0||sourceW<=0||sourceH<=0||w>width()||h>height()||sourceW>1280||sourceH>800||
       bytes<size_t(sourceW)*size_t(sourceH)*2||x<0||y<0||x+w>width()||y+h>height())return false;
    // The decoder writes native little-endian RGB565. A uint16_t pointer
    // would follow the sprite's global swap setting and read swapped colors.
    const auto* source=reinterpret_cast<const lgfx::rgb565_t*>(data);
    if(w==sourceW&&h==sourceH)display_.pushImage(x,y,w,h,source);
    else {
      lgfx::rgb565_t row[1280];
      for(int dy=0;dy<h;++dy){
        const auto* sourceRow=source+size_t(dy*sourceH/h)*sourceW;
        for(int dx=0;dx<w;++dx)row[dx]=sourceRow[dx*sourceW/w];
        display_.pushImage(x,y+dy,w,1,row);
      }
    }
    return true;
  }
  bool logoPng(int x,int y,int side,const uint8_t* data,size_t bytes) override {
    if(!data||!bytes||side<=0||side>128)return false;
    return display_.drawPng(data,bytes,x,y,0,0,0,0,float(side)/64.0f,float(side)/64.0f);
  }
  void circle(Point p, int r, Color c) override {
    if (performance())
      display_.fillCircle(p.x, p.y, r, packed(c));
    else
      aa::circle(*this, p.x + .5f, p.y + .5f, r, {c.r, c.g, c.b});
  }
  void line(Point a, Point b, Color c, int width) override {
    aa::line(*this, a.x + .5f, a.y + .5f, b.x + .5f, b.y + .5f, width, {c.r, c.g, c.b}, !performance());
  }
  void alphaRect(int x, int y, int w, int h, Color c, uint8_t alpha) override {
    for (int yy = y; yy < y + h; ++yy)
      for (int xx = x; xx < x + w; ++xx) aa::blend(*this, xx, yy, {c.r, c.g, c.b}, alpha);
  }
  void gradientRect(int x, int y, int w, int h, const std::vector<quality::Stop>& stops,
                    GradientOptions options = {}) override {
    PX_TIME(Gradient);
    if (w <= 0 || h <= 0 || stops.empty()) return;
    auto q = quality_;
    if (options.interpolation >= 0)
      q.interpolation = static_cast<quality::Interpolation>(options.interpolation);
    if (options.dither >= 0) {
      q.dither = static_cast<quality::Dither>(options.dither);
      q.dithering = q.dither != quality::Dither::Off;
    }
    const bool legacy = options.legacy || performance();
    bool quant = platform_.colorBits() == 16 || options.simulate565;
    const bool full = x == 0 && y == 0 && w == width() && h == height();
    const auto key = gradientKey(stops, options, q);
    if (full && resources_.gradient && resources_.gradientKey == key) {
      memcpy(platform_.framebuffer(), resources_.gradient, platform_.framebufferBytes());
      return;
    }
    if (options.glowStrength > 0) {
      Canvas::gradientRect(x, y, w, h, stops, options);
    } else if (legacy) {
      for (int i = 0; i < (options.horizontal ? w : h); i += 8) {
        const int n = options.horizontal ? w : h;
        auto value = quality::sampleStops(stops, float(i) / n, quality::Interpolation::SRgb);
        if (quant) {
          auto rgb565 = quality::packRgb565(value, 0, 0,
                                            {quality::RenderQuality::Performance, false, quality::Dither::Off,
                                             quality::Interpolation::SRgb});
          const uint32_t r = (rgb565 >> 11) & 31, g = (rgb565 >> 5) & 63, b = rgb565 & 31;
          value = {(r * 255 / 31) / 255.f, (g * 255 / 63) / 255.f, (b * 255 / 31) / 255.f, 1};
        }
        if (options.horizontal)
          rect(x + i, y, std::min(8, n - i), h, color8(value));
        else
          rect(x, y + i, w, std::min(8, n - i), color8(value));
      }
    } else {
      quality::GradientLut lut(stops, q.interpolation);
      if (full && !options.radial && !options.horizontal && !isPortrait(platform_.orientation())) {
        // Logical vertical gradients become physical horizontal scanlines after
        // rotation 3. Generate one (or eight fixed dither) packed rows, then
        // copy them in native PSRAM order rather than striding 1280 columns.
        const int repeat = quant && q.dithering && q.dither != quality::Dither::Off ? 8 : 1;
        for (int y = 0; y < h; ++y) {
          const auto c = lut.sample(float(y) / std::max(1, h - 1));
          for (int row = 0; row < repeat; ++row) {
            const int logicalX = platform_.orientation() == DisplayOrientation::Landscape0 ? w - 1 - row : row;
            if (quant)
              platform_.write565(logicalX, y, quality::packRgb565(c, logicalX, y, q));
            else
              platform_.writeRgb(logicalX, y, packed(c));
          }
        }
        auto* buffer = static_cast<uint8_t*>(platform_.framebuffer());
        const size_t stride = size_t(h) * platform_.bytesPerPixel();
        for (int row = repeat; row < w; ++row)
          memcpy(buffer + size_t(row) * stride, buffer + size_t(row % repeat) * stride, stride);
      } else if (!options.radial && !quant) {
        const int n = options.horizontal ? w : h;
        for (int i = 0; i < n; ++i) {
          Color c = color8(lut.sample(float(i) / std::max(1, n - 1)));
          if (options.horizontal)
            rect(x + i, y, 1, h, c);
          else
            rect(x, y + i, w, 1, c);
        }
      } else if (!options.radial && quant) {
        const int n = options.horizontal ? w : h;
        for (int i = 0; i < n; ++i) {
          auto color = lut.sample(float(i) / std::max(1, n - 1));
          uint16_t values[8];
          for (int j = 0; j < 8; ++j)
            values[j] =
                quality::packRgb565(color, options.horizontal ? x + i : j, options.horizontal ? j : y + i, q);
          for (int j = 0; j < (options.horizontal ? h : w); ++j) {
            const int xx = options.horizontal ? x + i : x + j, yy = options.horizontal ? y + j : y + i;
            platform_.write565(xx, yy, values[(options.horizontal ? yy : xx) & 7]);
          }
        }
      } else {
        const float cx = x + w * .5f, cy = y + h * .5f, radius = std::max(w, h) * .5f;
        for (int yy = y; yy < y + h; ++yy)
          for (int xx = x; xx < x + w; ++xx) {
            auto c = lut.sampleRadial(xx, yy, cx, cy, radius);
            if (quant)
              platform_.write565(xx, yy, quality::packRgb565(c, xx, yy, q));
            else
              platform_.writeRgb(xx, yy, packed(c));
          }
      }
    }
    if (full) {
      if (!resources_.gradient)
        resources_.gradient = static_cast<uint8_t*>(
            heap_caps_malloc(platform_.framebufferBytes(), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
      if (resources_.gradient) {
        memcpy(resources_.gradient, platform_.framebuffer(), platform_.framebufferBytes());
        resources_.gradientKey = key;
      }
    }
  }
  void text(int x, int y, int px, std::string_view value, Color c, bool right = false,
            bool center = false) override {
    drawText(x,y,px,value,c,right,center,false);
  }
  void gaugeNumber(int x,int y,int px,std::string_view value,Color c) override {
    drawText(x,y,px,value,c,false,true,true);
  }
  void drawText(int x,int y,int px,std::string_view value,Color c,bool right,bool center,bool numeral) {
    std::string str(value);
    const int span = right ? x - 24 : center ? 2 * std::min(x, width() - x) - 24 : width() - x - 24;
    if (span <= 0 || str.empty()) return;
    if (!performance()) {
      int source = numeral || px >= 100 ? aa::SmoothFont::kClockSize : aa::SmoothFont::kUiSize;
      auto metric = aa::SmoothFont::measureScaled(str, px, source);
      if (!metric.complete && source == aa::SmoothFont::kClockSize) {
        source = aa::SmoothFont::kUiSize;
        metric = aa::SmoothFont::measureScaled(str, px, source);
      }
      // Keep the existing complete IPA coverage as a fallback when the new JIS-1 atlas lacks a glyph.
      if (metric.complete || !ipaSupports(str)) {
        if (px >= 100 && metric.advance > span) {
          px = std::max(12, px * span / std::max(1, metric.advance));
          metric = aa::SmoothFont::measureScaled(str, px, source);
        }
        while (metric.advance > span && !str.empty()) {
          size_t cut = str.size() - 1;
          while (cut && (static_cast<unsigned char>(str[cut]) & 0xc0) == 0x80) --cut;
          str.resize(cut);
          metric = aa::SmoothFont::measureScaled(str, px, source);
        }
        const int left = right ? x - metric.advance : center ? x - metric.advance / 2 : x;
        const int baseline = numeral || px >= 100 ? y : y - std::max(2, px / 9);
        if (px == source)
          aa::SmoothFont::drawText(*this, left, baseline, str, source, {c.r, c.g, c.b});
        else
          aa::SmoothFont::drawScaled(*this, left, baseline, str, px, source, {c.r, c.g, c.b});
        return;
      }
    }
    // Native IPA sizes for fallback glyphs; large numeric text is upgraded separately.
    int native = 40;
    if (px <= 16) {
      native = 16;
      display_.setFont(&fonts::lgfxJapanGothic_16);
    } else if (px <= 24) {
      native = 24;
      display_.setFont(&fonts::lgfxJapanGothic_24);
    } else if (px <= 32) {
      native = 32;
      display_.setFont(&fonts::lgfxJapanGothic_32);
    } else
      display_.setFont(&fonts::lgfxJapanGothic_40);
    const float scale = std::max(.25f, float(px) / native);
    display_.setTextSize(scale, scale);
    display_.setTextColor(packed(c));
    display_.setTextDatum(right    ? lgfx::textdatum_t::bottom_right
                          : center ? lgfx::textdatum_t::bottom_center
                                   : lgfx::textdatum_t::bottom_left);
    while (display_.textWidth(str.c_str()) > span && !str.empty()) {
      size_t cut = str.size() - 1;
      while (cut && (static_cast<unsigned char>(str[cut]) & 0xc0) == 0x80) --cut;
      str.resize(cut);
    }
    display_.drawString(str.c_str(), x, y);
    display_.setTextSize(1);
  }
  bool captureStatusBackdrop(bool home = false, bool settingsHeader = false) {
    auto& r = resources_;
    r.statusValid = false;
    const auto rect = statusOverlayRect(width(), height(), home, settingsHeader);
    const size_t need = size_t(rect.w) * rect.h * platform_.bytesPerPixel();
    if (!need) return false;
    if (need > r.statusCapacity) {
      if (r.statusBase) heap_caps_free(r.statusBase);
      r.statusBase = static_cast<uint8_t*>(heap_caps_malloc(need, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
      r.statusCapacity = r.statusBase ? need : 0;
    }
    r.statusRect = rect;
    r.statusValid = captureFramebufferRegion(static_cast<const uint8_t*>(platform_.framebuffer()),
        width(), height(), platform_.bytesPerPixel(), rect.x, rect.y, rect.w, rect.h, r.statusBase, r.statusCapacity, platform_.orientation());
    return r.statusValid;
  }
  bool restoreStatusBackdrop(bool home = false, bool settingsHeader = false) {
    auto& r = resources_;
    const auto rect = statusOverlayRect(width(), height(), home, settingsHeader);
    if (!r.statusValid || rect.x != r.statusRect.x || rect.y != r.statusRect.y ||
        rect.w != r.statusRect.w || rect.h != r.statusRect.h) return false;
    return restoreFramebufferRegion(static_cast<uint8_t*>(platform_.framebuffer()),
        width(), height(), platform_.bytesPerPixel(), rect.x, rect.y, rect.w, rect.h, r.statusBase, r.statusCapacity, platform_.orientation());
  }
  void clockBackdrop() override {
    if (!cacheClock_) return;
    auto& r = resources_;
    const bool portrait=isPortrait(platform_.orientation());
    if(scene_==SceneId::Clock) {
      // The dial interior and digits repaint their own uniform backgrounds.
      // Never allocate a backdrop for the bounding box of both regions.
      const auto box=portrait?home::portraitClockTimeRect:home::landscapeClockTimeRect;
      r.patchX=box.x; r.patchY=box.y; r.patchW=box.w; r.patchH=box.h;
      r.clockValid=true;
      return;
    }
    const auto box=portrait?home::portraitNightTimeRect:home::Rect{(width()-720)/2,height()/2-180,720,320};
    r.patchX=box.x; r.patchY=box.y; r.patchW=box.w; r.patchH=box.h;
    const size_t need = size_t(r.patchW) * r.patchH * platform_.bytesPerPixel();
    if (need > r.clockCapacity) {
      if (r.clockBase) heap_caps_free(r.clockBase);
      r.clockBase = static_cast<uint8_t*>(heap_caps_malloc(need, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
      r.clockCapacity = r.clockBase ? need : 0;
    }
    r.clockValid = r.clockBase != nullptr;
    if (!r.clockValid) return;
    r.clockValid = captureFramebufferRegion(static_cast<const uint8_t*>(platform_.framebuffer()),
        width(), height(), platform_.bytesPerPixel(), r.patchX, r.patchY, r.patchW, r.patchH,
        r.clockBase, r.clockCapacity, platform_.orientation());
  }
  bool restoreClock() {
    const auto& r = resources_;
    if(scene_==SceneId::Clock)return r.clockValid;
    return r.clockValid && restoreFramebufferRegion(static_cast<uint8_t*>(platform_.framebuffer()),
        width(), height(), platform_.bytesPerPixel(), r.patchX, r.patchY, r.patchW, r.patchH,
        r.clockBase, r.clockCapacity, platform_.orientation());
  }
};
}  // namespace pixovue
