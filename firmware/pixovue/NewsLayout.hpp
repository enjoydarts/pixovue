#pragma once

#include "UiText.hpp"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace pixovue::news_layout {

// Preserve every scalar and explicit line break. A glyph wider than the
// available space occupies a line by itself so layout always makes progress.
inline std::vector<std::string> lines(std::string_view text, int width, int size) {
  std::vector<std::string> result;
  if (text.empty() || width <= 0 || size <= 0) return result;
  size_t at = 0;
  while (at < text.size()) {
    const size_t start = at;
    int used = 0;
    while (at < text.size() && text[at] != '\n') {
      const auto bytes = std::min(uitext::utf8ScalarLength(static_cast<unsigned char>(text[at])), text.size() - at);
      const auto glyph = text.substr(at, bytes);
      const auto metrics = aa::SmoothFont::measureScaled(glyph, size, aa::SmoothFont::kUiSize);
      const int advance = metrics.complete ? metrics.advance : uitext::conservativeTextAdvance(glyph, size);
      if (at > start && advance > width - used) break;
      at += bytes;
      used += advance;
      if (used >= width) break;
    }
    result.emplace_back(text.substr(start, at - start));
    if (at < text.size() && text[at] == '\n') {
      ++at;
      if (at == text.size()) result.emplace_back();
    }
  }
  return result;
}

}  // namespace pixovue::news_layout
