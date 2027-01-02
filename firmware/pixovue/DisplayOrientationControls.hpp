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

constexpr Rect entryRect(bool portrait) { return portrait ? Rect{36,864,728,64} : settings_style::settingRow(1,3); }

constexpr Rect choiceRect(bool portrait,unsigned index) {
  return portrait?Rect{48,414+int(index)*73,704,70}
                 :Rect{650,164+int(index)*73,582,70};
}

constexpr Rect footerRect(bool portrait,unsigned index) {
  const int width=(portrait?704:1184)/5;
  return {48+int(index)*width,portrait?1120:698,width,66};
}

constexpr Rect shortcutRect(bool portrait) { return footerRect(portrait,0); }

constexpr Action actionAt(bool portrait,int x,int y) {
  constexpr Action choices[]={Action::Automatic,Action::Landscape0,Action::Portrait90,Action::Landscape180,Action::Portrait270};
  constexpr Action actions[]={Action::FixCurrent,Action::Automatic,Action::Save,Action::Revert,Action::Back};
  for(unsigned i=0;i<std::size(choices);++i)
    if(choiceRect(portrait,i).contains(x,y)) return choices[i];
  for(unsigned i=0;i<std::size(actions);++i)
    if(footerRect(portrait,i).contains(x,y)) return actions[i];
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
  settings_style::flatRow(canvas,box,"画面の向き",label(mode),false,true);
}

inline void draw(Canvas& canvas,bool portrait,DisplayOrientation draft,DisplayOrientation effective,
                 bool sensorAvailable,const Preview& preview,uint32_t now,const char* notice) {
  using namespace settings_style;
  sectionHeader(canvas,"設定","画面の向き");
  home::label(canvas,48,196,530,"現在の設定",24,muted);
  home::label(canvas,48,portrait?276:266,530,label(draft),58,ink);
  home::label(canvas,48,portrait?330:321,530,sensorAvailable?
      std::string("現在の表示　")+label(effective):"姿勢センサー未検出",24,sensorAvailable?secondary:warning);
  constexpr DisplayOrientation modes[]={DisplayOrientation::Auto,DisplayOrientation::Landscape0,
      DisplayOrientation::Portrait90,DisplayOrientation::Landscape180,DisplayOrientation::Portrait270};
  for(unsigned i=0;i<std::size(modes);++i) {
    const auto box=choiceRect(portrait,i);
    const bool chosen=modes[i]==draft;
    canvas.rect(box.x,box.y,box.w,1,rule);
    canvas.circle({box.x+18,box.y+35},7,chosen?accent:rule);
    canvas.text(box.x+44,box.y+44,28,label(modes[i]),chosen?ink:muted);
    canvas.text(box.x+box.w-10,box.y+43,24,chosen?"選択中":"選択",chosen?accent:faint,true);
  }
  const int width=canvas.width()-96;
  const unsigned remaining=preview.secondsLeft(now);
  home::label(canvas,48,portrait?906:598,width,remaining?
      std::string("試用：あと")+std::to_string(remaining)+"秒で復元":
      "向きの試用は15秒。未保存なら元の向きへ復元。",26,remaining?warning:muted);
  if(notice&&*notice)home::label(canvas,48,portrait?1065:660,width,notice,23,warning);
  const auto first=footerRect(portrait,0);
  canvas.rect(48,first.y-8,width,1,rule);
  constexpr const char* labels[]={"向き固定","自動へ戻す","保存","復元","戻る"};
  for(unsigned i=0;i<std::size(labels);++i){
    const bool enabled=i!=3||remaining>0;
    control(canvas,footerRect(portrait,i),labels[i],enabled?accent:faint,i>0);
  }
  home::label(canvas,48,portrait?1239:784,width,"ほかの未保存の変更は維持されます",18,faint);
}
}  // namespace pixovue::display_orientation_controls
