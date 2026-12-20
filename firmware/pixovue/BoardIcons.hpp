#pragma once

#include <M5GFX.h>

namespace miruba {

enum class BoardIcon { None, Auto, Range, Refresh, Compare, Info, Pin, Unpin, Back, Wifi, Erase, Star, Search,
                       Market, Weather, Traffic, Alert, Jam, Accident, Restriction };

// Draw a font-independent 20x20 board icon. Coordinates are the box's top-left.
inline void drawBoardIcon(lgfx::LGFXBase& d, BoardIcon icon, int x, int y, uint16_t color) {
  const auto line = [&](int x1, int y1, int x2, int y2) {
    d.drawLine(x + x1, y + y1, x + x2, y + y2, color);
  };
  const auto rect = [&](int x1, int y1, int w, int h) {
    d.drawRect(x + x1, y + y1, w, h, color);
  };
  const auto circle = [&](int cx, int cy, int r) {
    d.drawCircle(x + cx, y + cy, r, color);
  };
  switch (icon) {
    case BoardIcon::None:
      break;
    case BoardIcon::Auto: // A in a small dial, with a pointer
      circle(10, 10, 8);
      line(6, 14, 10, 5); line(10, 5, 14, 14); line(8, 11, 12, 11);
      break;
    case BoardIcon::Range: // Calendar / date range
      rect(3, 5, 14, 12); line(3, 9, 16, 9);
      line(7, 3, 7, 7); line(13, 3, 13, 7);
      line(6, 12, 8, 12); line(11, 12, 13, 12); line(6, 15, 8, 15);
      break;
    case BoardIcon::Refresh: // Circular refresh arrows
      line(5, 7, 7, 4); line(7, 4, 12, 3); line(12, 3, 16, 6);
      line(16, 6, 16, 3); line(16, 6, 13, 6);
      line(15, 13, 13, 16); line(13, 16, 8, 17); line(8, 17, 4, 14);
      line(4, 14, 4, 17); line(4, 14, 7, 14);
      break;
    case BoardIcon::Compare: // Two side-by-side panels
      rect(2, 4, 7, 12); rect(11, 4, 7, 12);
      line(4, 7, 7, 7); line(13, 7, 16, 7);
      line(4, 10, 7, 10); line(13, 10, 16, 10);
      break;
    case BoardIcon::Info:
      circle(10, 10, 8); circle(10, 6, 1);
      line(10, 9, 10, 15); line(9, 9, 11, 9);
      break;
    case BoardIcon::Pin: // Map pin
      circle(10, 7, 5); circle(10, 7, 1);
      line(6, 10, 10, 17); line(14, 10, 10, 17);
      break;
    case BoardIcon::Unpin: // Map pin with a clear slash
      circle(10, 7, 5); circle(10, 7, 1);
      line(6, 10, 10, 17); line(14, 10, 10, 17);
      line(3, 17, 17, 3);
      break;
    case BoardIcon::Back:
      line(16, 10, 4, 10); line(4, 10, 10, 4); line(4, 10, 10, 16);
      break;
    case BoardIcon::Wifi: // Three radiating bands and a dot
      line(3, 7, 5, 5); line(5, 5, 10, 3); line(10, 3, 15, 5); line(15, 5, 17, 7);
      line(6, 10, 8, 8); line(8, 8, 10, 7); line(10, 7, 12, 8); line(12, 8, 14, 10);
      line(9, 12, 10, 11); line(10, 11, 11, 12);
      d.fillCircle(x + 10, y + 16, 1, color);
      break;
    case BoardIcon::Erase:
      line(2, 10, 7, 5); line(2, 10, 7, 15);
      line(7, 5, 18, 5); line(18, 5, 18, 15); line(18, 15, 7, 15);
      line(10, 8, 14, 12); line(14, 8, 10, 12);
      break;
    case BoardIcon::Star:
      line(10, 2, 12, 8); line(12, 8, 18, 8); line(18, 8, 13, 12);
      line(13, 12, 15, 18); line(15, 18, 10, 14); line(10, 14, 5, 18);
      line(5, 18, 7, 12); line(7, 12, 2, 8); line(2, 8, 8, 8);
      line(8, 8, 10, 2);
      break;
    case BoardIcon::Search:
      circle(8, 8, 5); line(12, 12, 18, 18);
      break;
    case BoardIcon::Market:
      line(2, 17, 2, 3); line(2, 17, 18, 17);
      line(4, 13, 8, 9); line(8, 9, 11, 12); line(11, 12, 17, 5);
      line(13, 5, 17, 5); line(17, 5, 17, 9);
      break;
    case BoardIcon::Weather:
      circle(10, 10, 5);
      line(10, 1, 10, 3); line(10, 17, 10, 19);
      line(1, 10, 3, 10); line(17, 10, 19, 10);
      line(3, 3, 5, 5); line(15, 15, 17, 17);
      line(15, 5, 17, 3); line(3, 17, 5, 15);
      break;
    case BoardIcon::Traffic:
      line(6, 2, 2, 18); line(14, 2, 18, 18);
      line(10, 2, 10, 5); line(10, 8, 10, 11); line(10, 14, 10, 18);
      break;
    case BoardIcon::Alert:
      line(10, 2, 2, 17); line(2, 17, 18, 17); line(18, 17, 10, 2);
      line(10, 7, 10, 12); d.fillCircle(x + 10, y + 14, 1, color);
      break;
    case BoardIcon::Jam: // stopped traffic
      rect(2, 5, 16, 12); line(6, 5, 6, 17); line(14, 5, 14, 17);
      line(9, 8, 11, 8); line(9, 11, 11, 11); line(9, 14, 11, 14);
      break;
    case BoardIcon::Accident: // impact mark
      line(10, 2, 10, 7); line(10, 13, 10, 18); line(2, 10, 7, 10); line(13, 10, 18, 10);
      line(4, 4, 8, 8); line(12, 12, 16, 16); line(16, 4, 12, 8); line(8, 12, 4, 16);
      break;
    case BoardIcon::Restriction: // road barrier
      line(3, 4, 17, 4); line(3, 16, 17, 16); line(5, 4, 5, 16); line(15, 4, 15, 16);
      line(6, 10, 9, 7); line(9, 7, 12, 10); line(12, 10, 14, 8);
      break;
  }
}

}  // namespace miruba
