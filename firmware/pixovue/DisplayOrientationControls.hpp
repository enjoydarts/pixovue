#pragma once

#include <cstdint>

#include "DisplayOrientation.hpp"
#include "SettingsStyle.hpp"

namespace pixovue::display_orientation_controls {
inline constexpr int kPage = 17;
inline constexpr uint32_t kPreviewMs = 15000;

class Preview {
 public:
  bool active() const { return active_; }
  DisplayOrientation previousEffective() const { return before_; }

  bool select(DisplayOrientation& draft, DisplayOrientation saved, DisplayOrientation requested,
              DisplayOrientation effective, uint32_t now) {
    if (requested == draft) return false;
    if (!active_) before_ = effective;
    draft = requested;
    active_ = draft != saved;
    started_ = now;
    return true;
  }

  bool revert(DisplayOrientation& draft, DisplayOrientation saved) {
    if (!active_) return false;
    draft = saved;
    confirm();
    return true;
  }

  bool expire(DisplayOrientation& draft, DisplayOrientation saved, uint32_t now) {
    return active_ && now - started_ >= kPreviewMs && revert(draft, saved);
  }

  unsigned secondsLeft(uint32_t now) const {
    if (!active_ || now - started_ >= kPreviewMs) return 0;
    return (kPreviewMs - (now - started_) + 999) / 1000;
  }

  void confirm() { active_ = false; }

 private:
  bool active_ = false;
  DisplayOrientation before_ = DisplayOrientation::Landscape0;
  uint32_t started_ = 0;
};

enum class Action { None, Automatic, Landscape0, Portrait90, Landscape180, Portrait270, FixCurrent, Save, Revert, Back };
using Rect = home::Rect;

constexpr Rect entryRect(bool portrait) { return portrait ? Rect{36,145,728,64} : Rect{640,610,560,68}; }

constexpr Rect choiceRect(bool portrait, unsigned index) {
  return portrait ? Rect{48,262 + int(index) * 108,704,76}
                  : Rect{56 + int(index % 2) * 592,172 + int(index / 2) * 92,576,76};
}

constexpr Rect shortcutRect(bool portrait) { return portrait ? Rect{48,848,704,72} : Rect{648,356,576,76}; }

constexpr Rect footerRect(bool portrait, unsigned index) {
  return portrait ? Rect{48 + int(index) * 238,1148,228,68}
                  : Rect{56 + int(index) * 394,720,380,60};
}

constexpr Action actionAt(bool portrait, int x, int y) {
  constexpr Action choices[] = {Action::Automatic, Action::Landscape0, Action::Portrait90, Action::Landscape180, Action::Portrait270};
  constexpr Action actions[] = {Action::Save, Action::Revert, Action::Back};
  for (unsigned i = 0; i < std::size(choices); ++i)
    if (choiceRect(portrait, i).contains(x, y)) return choices[i];
  if (shortcutRect(portrait).contains(x, y)) return Action::FixCurrent;
  for (unsigned i = 0; i < std::size(actions); ++i)
    if (footerRect(portrait, i).contains(x, y)) return actions[i];
  return Action::None;
}

constexpr DisplayOrientation selection(Action action, DisplayOrientation effective) {
  switch (action) {
    case Action::Automatic: return DisplayOrientation::Auto;
    case Action::Portrait90: return DisplayOrientation::Portrait90;
    case Action::Landscape180: return DisplayOrientation::Landscape180;
    case Action::Portrait270: return DisplayOrientation::Portrait270;
    case Action::FixCurrent: return effective;
    default: return DisplayOrientation::Landscape0;
  }
}

constexpr const char* label(DisplayOrientation mode) {
  switch (mode) {
    case DisplayOrientation::Auto: return "自動";
    case DisplayOrientation::Portrait90: return "縦 90°";
    case DisplayOrientation::Landscape180: return "横 180°";
    case DisplayOrientation::Portrait270: return "縦 270°";
    default: return "横 0°";
  }
}

inline void drawEntry(Canvas& canvas, bool portrait, DisplayOrientation mode) {
  const auto box = entryRect(portrait);
  settings_style::panel(canvas,box.x,box.y,box.w,box.h,settings_style::surface);
  canvas.text(box.x+24,box.y+42,28,"画面の向き",home::ink);
  canvas.text(box.x+box.w-24,box.y+42,26,label(mode),settings_style::accent,true);
}

inline void draw(Canvas& canvas, bool portrait, DisplayOrientation draft, DisplayOrientation effective,
                 bool sensorAvailable, const Preview& preview, uint32_t now, const char* notice) {
  if (portrait) canvas.fill(rgb(0x172b40));
  else home::background(canvas,home::Tone::Blue);
  const int left = portrait ? 48 : 56;
  if (portrait) {
    canvas.text(left,85,39,"画面の向き",home::ink);
    canvas.rect(left,122,704,2,rgb(0x34495b));
  } else {
    canvas.rect(left,40,5,36,settings_style::accent);
    canvas.text(left+24,75,38,"画面の向き",home::ink);
  }
  canvas.text(left,portrait?191:130,25,std::string("現在の向き　")+label(effective),home::muted);
  if (!sensorAvailable)
    canvas.text(left,portrait?232:160,21,"姿勢センサーを確認できません。固定の向きは選べます。",home::muted);

  constexpr DisplayOrientation modes[] = {DisplayOrientation::Auto, DisplayOrientation::Landscape0,
      DisplayOrientation::Portrait90, DisplayOrientation::Landscape180, DisplayOrientation::Portrait270};
  for (unsigned i = 0; i < std::size(modes); ++i) {
    const auto box = choiceRect(portrait,i);
    const bool chosen = modes[i] == draft;
    settings_style::panel(canvas,box.x,box.y,box.w,box.h,chosen?settings_style::selected:settings_style::surface);
    if (chosen) canvas.rect(box.x+12,box.y+14,4,box.h-28,settings_style::accent);
    canvas.text(box.x+30,box.y+46,30,label(modes[i]),home::ink);
    if (chosen) canvas.text(box.x+box.w-24,box.y+46,24,"選択中",settings_style::accent,true);
  }

  const auto shortcut = shortcutRect(portrait);
  settings_style::panel(canvas,shortcut.x,shortcut.y,shortcut.w,shortcut.h,settings_style::surface);
  canvas.text(shortcut.x+shortcut.w/2,shortcut.y+46,26,draft==DisplayOrientation::Auto?
      "現在の向きで固定":"自動に戻す",settings_style::accent,false,true);

  if (preview.active()) {
    if (portrait) {
      canvas.text(left,1005,32,"試用中　残り " + std::to_string(preview.secondsLeft(now)) + " 秒",settings_style::accent);
      canvas.text(left,1054,24,"保存しない場合は向きだけ元に戻ります。",home::muted);
    } else
      canvas.text(left,504,24,"向きを試用中。保存しない場合は15秒で元に戻ります。",home::muted);
  }
  if (notice && *notice) {
    const auto fitted = uitext::fitText(notice,portrait?704:1168,24,18,0);
    canvas.text(left,portrait?1110:688,fitted.size,fitted.value,settings_style::accent);
  }
  constexpr const char* labels[] = {"保存","元に戻す","戻る"};
  for (unsigned i = 0; i < std::size(labels); ++i) {
    const auto box = footerRect(portrait,i);
    const bool canRevert = i!=1 || preview.active();
    settings_style::panel(canvas,box.x,box.y,box.w,box.h,i==0?settings_style::accent:
                         canRevert?settings_style::surface:rgb(0x203044));
    canvas.text(box.x+box.w/2,box.y+43,26,labels[i],i==0?rgb(0x112d31):canRevert?home::ink:home::muted,false,true);
  }
}
}  // namespace pixovue::display_orientation_controls
