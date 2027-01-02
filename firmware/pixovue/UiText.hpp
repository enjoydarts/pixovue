#pragma once

#include "SmoothFont.hpp"

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pixovue::uitext {

struct FittedText {
  std::string value;
  int size = 22;
};

inline size_t utf8ScalarLength(unsigned char lead) {
  return lead < 0x80 ? 1 : lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
}

inline int conservativeTextAdvance(std::string_view value, int size) {
  int advance = 0;
  for (size_t at = 0; at < value.size();) {
    const auto lead = static_cast<unsigned char>(value[at]);
    const size_t bytes = std::min(utf8ScalarLength(lead), value.size() - at);
    advance += bytes == 1 ? size : bytes == 4 ? size * 2 : size;
    at += bytes;
  }
  return advance;
}

inline FittedText fitText(std::string_view label, int width, int preferred = 22,
                          int minimum = 16, int horizontalPadding = 20) {
  const int available = std::max(0, width - horizontalPadding);
  for (int size = preferred; size >= minimum; --size) {
    const auto metrics = aa::SmoothFont::measureScaled(label, size, aa::SmoothFont::kUiSize);
    if (metrics.complete && metrics.advance <= available) return {std::string(label), size};
    if (!metrics.complete && conservativeTextAdvance(label, size) <= available) return {std::string(label), size};
  }

  constexpr std::string_view ellipsis = "…";
  std::string fitted;
  int used = 0;
  const int ellipsisWidth = aa::SmoothFont::measureScaled(ellipsis, minimum, aa::SmoothFont::kUiSize).advance;
  for (size_t at = 0; at < label.size();) {
    const auto lead = static_cast<unsigned char>(label[at]);
    const size_t bytes = std::min(utf8ScalarLength(lead), label.size() - at);
    const auto next = label.substr(at, bytes);
    const auto metrics = aa::SmoothFont::measureScaled(next, minimum, aa::SmoothFont::kUiSize);
    const int advance = metrics.complete ? metrics.advance : conservativeTextAdvance(next, minimum);
    if (used + advance + ellipsisWidth > available) break;
    fitted.append(next);
    used += advance;
    at += bytes;
  }
  if (!label.empty() && fitted.size() < label.size() && ellipsisWidth <= available) fitted += ellipsis;
  return {std::move(fitted), minimum};
}

// Use the same glyph advances as the display. Reserve fallback width for
// unrepresented glyphs, keeping every line boundary on a complete scalar.
inline size_t lineEnd(std::string_view text,size_t start,int width,int size) {
  size_t at=start;
  int used=0;
  while(at<text.size() && text[at]!='\n') {
    auto glyph=text.substr(at,utf8ScalarLength(static_cast<unsigned char>(text[at])));
    const auto m=aa::SmoothFont::measureScaled(glyph,size,aa::SmoothFont::kUiSize);
    const int advance=m.complete?m.advance:conservativeTextAdvance(glyph,size);
    if(at>start && used+advance>width)break;
    at+=glyph.size();
    used+=advance;
  }
  return at;
}

inline std::vector<std::string> wrapPixels(std::string_view text,int width,int size,int limit) {
  std::vector<std::string> lines;
  if(width<=0 || size<=0 || limit<=0)return lines;
  size_t at=0;
  while(at<text.size() && int(lines.size())<limit) {
    const size_t start=at;
    at=lineEnd(text,start,width,size);
    const auto line=text.substr(start,at-start);
    if(at<text.size() && text[at]=='\n')++at;
    if(at<text.size() && int(lines.size())+1==limit) {
      lines.push_back(fitText(std::string(line)+"…",width,size,size,0).value);
    } else lines.emplace_back(line);
  }
  return lines;
}

}  // namespace pixovue::uitext
