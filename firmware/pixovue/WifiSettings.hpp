#pragma once

#include <M5GFX.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "BoardIcons.hpp"
#include "HomeRender.hpp"
#include "PortraitWifiSettings.hpp"
#include "WifiLandscapeSettings.hpp"
#include "generated/Layout.hpp"

namespace miruba {

class WifiSettings {
 public:
  enum class Page { Closed, List, Password, Connecting };
  enum class Action { None, Back, Scan, Select, Submit, UseSaved };

  struct Input {
    Action action = Action::None;
    unsigned index = 0;
  };

  static constexpr tab5::Rect Entry{752, 640, 232, 64};
  static constexpr unsigned MaxNetworks = 24;

  Page page = Page::Closed;
  WifiAccessPoint networks[MaxNetworks]{};
  unsigned count = 0;
  unsigned selected = 0;
  bool scanning = false;
  const char* notice = nullptr;
  char password[64]{};

  void setScreen(tab5::ScreenLayout screen, bool keyboardReady) {
    screen_ = screen;
    keyboardReady_ = keyboardReady;
  }

  void clearPassword() {
    volatile char* bytes = password;
    for (size_t i = 0; i < sizeof(password); ++i) bytes[i] = 0;
    passwordLength_ = 0;
  }

  void open() {
    page = Page::List;
    firstVisible_ = 0;
    keyboardIndex_ = 0;
    scanning = false;
    notice = nullptr;
    clearPassword();
  }

  void choose(unsigned index) {
    if (index >= count || !networks[index].supported) return;
    selected = index;
    symbolLayer_ = false;
    shifted_ = false;
    notice = nullptr;
    clearPassword();
    page = Page::Password;
  }

  void showList() {
    page = Page::List;
    notice = nullptr;
    clearPassword();
  }

  Input tap(int x, int y) {
    switch (page) {
      case Page::Closed:
        return {};
      case Page::List:
        return tapList(x, y);
      case Page::Password:
        return tapPassword(x, y);
      case Page::Connecting:
        return {};
    }
    return {};
  }

  // USB HID keyboard fallback for onboarding when the touch panel is unavailable.
  // HID usages are the USB HID Keyboard/Keypad page; modifier bit 1 is either Shift.
  Input keyEvent(uint8_t code, uint8_t modifier) {
    const bool shift = (modifier & 0x22) != 0;
    if (page == Page::List) {
      if (code == 0x29) return {Action::Back, 0};  // Escape
      if (code == 0x15) return {Action::Scan, 0};  // R
      if (code == 0x28) {                         // Enter
        const unsigned index = keyboardIndex_ < count && networks[keyboardIndex_].supported
                                   ? keyboardIndex_ : firstSupported(0);
        keyboardIndex_ = index;
        return index < count ? Input{Action::Select, index} : Input{};
      }
      if (code == 0x52 || code == 0x51) moveKeyboardSelection(code == 0x52);
      return {};
    }
    if (page != Page::Password) return {};
    if (code == 0x29) {
      clearPassword();
      return {Action::Back, selected};
    }
    if (code == 0x28)
      return passwordLength_ >= 8 ? Input{Action::Submit, selected} : Input{};
    if (code == 0x2a) { erasePassword(); return {}; }
    const char value = hidAscii(code, shift);
    if (value) appendPassword(value);
    return {};
  }

  void draw(lgfx::LGFXBase& display,pixovue::Canvas& canvas) const {
    (void)display;
    if (page == Page::Closed) return;
    if (portrait()) {
      if (page == Page::List) {
        const unsigned highlight=keyboardIndex_ < count && networks[keyboardIndex_].supported
            ? keyboardIndex_ : firstSupported(0);
        portrait_wifi::list(canvas,networks,count,firstVisible_,highlight,scanning,notice,keyboardReady_);
      } else if (page == Page::Password) {
        portrait_wifi::password(canvas,networks[selected],passwordLength_,symbolLayer_,shifted_,notice,keyboardReady_);
      } else {
        portrait_wifi::connecting(canvas,networks[selected],notice);
      }
      return;
    }
    if (page == Page::List) {
      const unsigned highlight=keyboardIndex_ < count && networks[keyboardIndex_].supported
          ? keyboardIndex_ : firstSupported(0);
      landscape_wifi::list(canvas,networks,count,firstVisible_,highlight,scanning,notice,keyboardReady_);
      return;
    }
    if (page == Page::Password) {
      landscape_wifi::password(canvas,networks[selected],passwordLength_,symbolLayer_,shifted_,notice,
                               networks[selected].saved,keyboardReady_);
      return;
    }
    landscape_wifi::connecting(canvas,networks[selected],notice);
  }

 private:
  bool portrait() const { return screen_.width < screen_.height; }
  unsigned visibleNetworks() const {
    return portrait() ? portrait_wifi::kVisibleNetworks : landscape_wifi::kVisibleNetworks;
  }
  static constexpr tab5::Rect wifiRect(pixovue::home::Rect box) {
    return {int16_t(box.x),int16_t(box.y),int16_t(box.w),int16_t(box.h)};
  }
  tab5::Rect footer(landscape_wifi::Rect button,portrait_wifi::Rect portraitButton) const {
    return wifiRect(portrait()?portraitButton:button);
  }
  tab5::ScreenLayout screen_ = tab5::tab5Screen;
  bool keyboardReady_ = false;
  static constexpr auto& AlphaTop = portrait_wifi::kAlphaTop;
  static constexpr auto& AlphaHome = portrait_wifi::kAlphaHome;
  static constexpr auto& AlphaBottom = portrait_wifi::kAlphaBottom;
  static constexpr auto& Symbols = portrait_wifi::kSymbols;

  unsigned firstVisible_ = 0;
  unsigned keyboardIndex_ = 0;
  size_t passwordLength_ = 0;
  bool symbolLayer_ = false;
  bool shifted_ = false;

  tab5::Rect listRow(unsigned row) const {
    if (portrait()) return wifiRect(portrait_wifi::listRow(row));
    return wifiRect(landscape_wifi::listRow(row));
  }

  tab5::Rect key(unsigned row, unsigned column, unsigned columns = 10) const {
    if (portrait()) return wifiRect(portrait_wifi::key(row,column,columns));
    return wifiRect(landscape_wifi::key(row,column,columns));
  }

  tab5::Rect wideKey(unsigned row, unsigned column, unsigned span) const {
    const auto first = key(row, column);
    const auto last = key(row, column + span - 1);
    return {first.x, first.y, static_cast<int16_t>(last.x + last.w - first.x), first.h};
  }

  Input tapList(int x, int y) {
    if (footer(landscape_wifi::kBack,portrait_wifi::kBack).has(x, y)) return {Action::Back, 0};
    if (footer(landscape_wifi::kRescan,portrait_wifi::kScan).has(x, y)) {
      firstVisible_ = 0;
      keyboardIndex_ = firstSupported(0);
      return {Action::Scan, 0};
    }
    if (footer(landscape_wifi::kPrevious,portrait_wifi::kPrevious).has(x, y) && firstVisible_ > 0) {
      firstVisible_ -= std::min(firstVisible_,visibleNetworks());
      if (keyboardIndex_ >= firstVisible_ + visibleNetworks()) {
        keyboardIndex_ = firstVisible_;
        skipUnsupported(true);
      }
      return {};
    }
    if (footer(landscape_wifi::kNext,portrait_wifi::kNext).has(x, y) && firstVisible_ + visibleNetworks() < count) {
      firstVisible_ += visibleNetworks();
      if (keyboardIndex_ < firstVisible_) {
        keyboardIndex_ = firstVisible_;
        skipUnsupported(true);
      }
      return {};
    }
    for (unsigned row = 0; row < visibleNetworks(); ++row) {
      if (!listRow(row).has(x, y)) continue;
      const unsigned index = firstVisible_ + row;
      if (index >= count || !networks[index].supported) return {};
      keyboardIndex_ = index;
      return {Action::Select, index};
    }
    return {};
  }

  Input tapPassword(int x, int y) {
    if (footer(landscape_wifi::kBack,portrait_wifi::kBack).has(x, y)) {
      clearPassword();
      return {Action::Back, selected};
    }
    if (networks[selected].saved && footer(landscape_wifi::kSaved,portrait_wifi::kSaved).has(x, y)) return {Action::UseSaved, selected};
    if (hitKey(x, y, symbolLayer_)) return {};
    if (wideKey(4, 8, 2).has(x, y)) {
      return passwordLength_ >= 8 ? Input{Action::Submit, selected} : Input{};
    }
    return {};
  }

  bool hitKey(int x, int y, bool symbols) {
    if (!symbols) {
      if (wideKey(3, 0, 1).has(x, y)) { shifted_ = !shifted_; return true; }
      if (wideKey(4, 0, 2).has(x, y)) { symbolLayer_ = true; return true; }
      if (wideKey(3, 8, 2).has(x, y)) { erasePassword(); return true; }
      if (wideKey(4, 2, 6).has(x, y)) { appendPassword(' '); return true; }
      for (unsigned column = 0; column < 10; ++column) {
        if (key(0, column).has(x, y)) {
          appendPassword(column == 9 ? '0' : static_cast<char>('1' + column));
          return true;
        }
        if (key(1, column).has(x, y)) {
          appendPassword(withShift(AlphaTop[column]));
          return true;
        }
      }
      for (unsigned column = 0; column < 9; ++column) {
        if (key(2, column, 9).has(x, y)) {
          appendPassword(withShift(AlphaHome[column]));
          return true;
        }
      }
      for (unsigned column = 0; column < 7; ++column) {
        if (wideKey(3, column + 1, 1).has(x, y)) {
          appendPassword(withShift(AlphaBottom[column]));
          return true;
        }
      }
      return false;
    }

    if (wideKey(4, 0, 2).has(x, y)) {
      symbolLayer_ = false;
      return true;
    }
    if (wideKey(3, 2, 6).has(x, y)) {
      appendPassword(' ');
      return true;
    }
    if (wideKey(3, 8, 2).has(x, y)) { erasePassword(); return true; }
    if (key(3, 0).has(x, y)) { appendPassword('`'); return true; }
    if (key(3, 1).has(x, y)) { appendPassword('~'); return true; }
    for (unsigned row = 0; row < 3; ++row) {
      for (unsigned column = 0; column < 10; ++column) {
        if (key(row, column).has(x, y)) {
          appendPassword(Symbols[row][column]);
          return true;
        }
      }
    }
    return false;
  }

  char withShift(char letter) const {
    return shifted_ ? static_cast<char>(letter - 'a' + 'A') : letter;
  }

  unsigned firstSupported(unsigned start) const {
    for (unsigned i = start; i < count; ++i) if (networks[i].supported) return i;
    return count;
  }

  void skipUnsupported(bool forward) {
    if (keyboardIndex_ >= count) return;
    for (unsigned n = 0; n < count; ++n) {
      if (keyboardIndex_ < count && networks[keyboardIndex_].supported) break;
      if (forward) ++keyboardIndex_;
      else if (keyboardIndex_) --keyboardIndex_;
    }
    if (keyboardIndex_ >= firstVisible_ + visibleNetworks()) firstVisible_ = keyboardIndex_;
    if (keyboardIndex_ < firstVisible_) firstVisible_ = keyboardIndex_;
  }

  void moveKeyboardSelection(bool up) {
    if (count == 0) return;
    if (keyboardIndex_ >= count) keyboardIndex_ = firstSupported(0);
    if (keyboardIndex_ >= count) return;
    for (unsigned n = 0; n < count; ++n) {
      if (up) {
        if (keyboardIndex_ == 0) return;
        --keyboardIndex_;
      } else {
        if (keyboardIndex_ + 1 >= count) return;
        ++keyboardIndex_;
      }
      if (networks[keyboardIndex_].supported) break;
    }
    if (keyboardIndex_ < firstVisible_) firstVisible_ = keyboardIndex_;
    if (keyboardIndex_ >= firstVisible_ + visibleNetworks())
      firstVisible_ = keyboardIndex_ - visibleNetworks() + 1;
  }

  static char hidAscii(uint8_t code, bool shift) {
    if (code >= 0x04 && code <= 0x1d) {
      const char c = static_cast<char>('a' + code - 0x04);
      return shift ? static_cast<char>(c - 'a' + 'A') : c;
    }
    if (code >= 0x1e && code <= 0x27) {
      static constexpr char plain[] = "1234567890";
      static constexpr char shifted[] = "!@#$%^&*()";
      return (shift ? shifted : plain)[code - 0x1e];
    }
    if (code == 0x2c) return ' ';
    static constexpr char plain[] = "-=[]\\;'`,./";
    static constexpr char shifted[] = "_+{}|:\"~<>?";
    static constexpr uint8_t usages[] = {0x2d,0x2e,0x2f,0x30,0x31,0x33,0x34,0x35,0x36,0x37,0x38};
    for (unsigned i = 0; i < sizeof(usages); ++i)
      if (code == usages[i]) return (shift ? shifted : plain)[i];
    return 0;
  }

  void appendPassword(char value) {
    if (passwordLength_ >= sizeof(password) - 1 || value < 0x20 || value > 0x7e) return;
    password[passwordLength_++] = value;
    password[passwordLength_] = 0;
    if (value >= 'A' && value <= 'Z') shifted_ = false;
  }

  void erasePassword() {
    if (passwordLength_ == 0) return;
    password[--passwordLength_] = 0;
  }
};

}  // namespace miruba
