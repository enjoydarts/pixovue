#include "ObservatoryClassic.hpp"
#include <cassert>

namespace {
using namespace pixovue;

class MoonCanvas final : public Canvas {
 public:
  explicit MoonCanvas(bool portrait)
      : width_(portrait ? 800 : 1280), height_(portrait ? 1280 : 800),
        pixels_(size_t(width_) * height_) {}

  int width() const override { return width_; }
  int height() const override { return height_; }
  void fill(Color color) override {
    background = color;
    std::fill(pixels_.begin(), pixels_.end(), color);
    labels.clear();
  }
  void rect(int x, int y, int w, int h, Color color) override {
    assert(x >= 0 && y >= 0 && x + w <= width_ && y + h <= height_);
    for (int row = y; row < y + h; ++row)
      std::fill_n(pixels_.begin() + size_t(row) * width_ + x, w, color);
  }
  void line(Point, Point, Color, int) override {}
  void circle(Point, int, Color) override {}
  void text(int, int y, int, std::string_view value, Color, bool, bool) override {
    assert(y >= 0 && y < height_);
    labels.emplace_back(value);
  }
  bool has(std::string_view value) const {
    return std::find(labels.begin(), labels.end(), value) != labels.end();
  }
  int brightness(int x, int y) const {
    const auto c = pixels_[size_t(y) * width_ + x];
    return c.r + c.g + c.b;
  }
  Color background{};
  std::vector<std::string> labels;

 private:
  int width_, height_;
  std::vector<Color> pixels_;
};

void exerciseScreen(bool portrait) {
  MoonCanvas canvas(portrait);
  Data data{};
  data.astroValid = true;
  data.sunrise = "06:47";
  data.sunset = "16:30";
  const int left = portrait ? 185 : 98, top = portrait ? 174 : 172;
  const int radius = portrait ? 215 : 225;
  const int centerX = left + radius, centerY = top + radius;

  data.moonAge = "7.4";
  observatory::astronomy(canvas, data, portrait, false);
  assert(canvas.has("7.4") && canvas.has("06:47") && canvas.has("16:30"));
  assert(canvas.has("月の出") && canvas.has("月の入"));
  assert(std::count(canvas.labels.begin(), canvas.labels.end(), "--") == 2);
  const int waxingRight = canvas.brightness(centerX + 110, centerY);
  const int waxingLeft = canvas.brightness(centerX - 110, centerY);
  assert(waxingRight > waxingLeft + 100);
  const int background = canvas.background.r + canvas.background.g + canvas.background.b;
  assert(canvas.brightness(left, top) == background);

  data.moonAge = "22.1";
  observatory::astronomy(canvas, data, portrait, false);
  assert(canvas.brightness(centerX - 110, centerY) > waxingLeft + 100);
  assert(canvas.brightness(centerX + 110, centerY) + 100 < waxingRight);

  data.moonAge = "14.8";
  observatory::astronomy(canvas, data, portrait, false);
  const int full = canvas.brightness(centerX, centerY);
  // Equal radial distance from the center isolates the LROC surface detail.
  assert(std::abs(canvas.brightness(centerX - 43, centerY) -
                  canvas.brightness(centerX + 42, centerY)) > 5);

  data.moonAge = "0";
  observatory::astronomy(canvas, data, portrait, false);
  assert(canvas.has("0"));
  assert(canvas.brightness(centerX, centerY) + 100 < full);

  data.moonrise = "13:15";
  data.moonset = "02:36";
  observatory::astronomy(canvas, data, portrait, false);
  assert(canvas.has("13:15") && canvas.has("02:36"));
  assert(std::count(canvas.labels.begin(), canvas.labels.end(), "--") == 0);
  data.moonrise.clear();
  observatory::astronomy(canvas, data, portrait, false);
  assert(!canvas.has("13:15") && canvas.has("02:36"));
  assert(std::count(canvas.labels.begin(), canvas.labels.end(), "--") == 1);

  data.moonset.clear();
  data.moonAge.clear();
  data.sunset.clear();
  observatory::astronomy(canvas, data, portrait, false);
  assert(canvas.has("月齢未取得") && canvas.has("06:47"));
  assert(std::count(canvas.labels.begin(), canvas.labels.end(), "--") == 4);
  assert(canvas.brightness(centerX, centerY) == background);
  assert(!canvas.has("NASA / LROC 月面テクスチャ　月齢から位相を計算"));
}
}

int main() {
  exerciseScreen(false);
  exerciseScreen(true);
}
