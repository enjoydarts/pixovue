#pragma once

#include <M5GFX.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "BoardIcons.hpp"
#include "HomeRender.hpp"
#include "PortraitWifiSettings.hpp"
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
    canvas.fill(pixovue::rgb(0x0b1112));
    canvas.rect(32,30,3,34,pixovue::rgb(0xd4b887));
    canvas.text(52,62,34,page==Page::List?"Wi-Fi ネットワーク":page==Page::Password?"Wi-Fi パスワード":"Wi-Fi 接続中",pixovue::rgb(0xf1f0e9));
    canvas.rect(32,82,1216,1,pixovue::rgb(0x344540));
    display.setTextDatum(lgfx::textdatum_t::top_left);
    display.setTextColor(White);
    display.setFont(&fonts::lgfxJapanGothic_32);
    if (page == Page::List) {
      drawList(display);
      return;
    }
    if (page == Page::Password) {
      drawPassword(display);
      return;
    }
    display.setFont(&fonts::lgfxJapanGothic_20);
    display.setTextColor(Muted);
    char label[80];
    snprintf(label, sizeof(label), "%s への接続を確認しています", networks[selected].ssid);
    display.drawString(label, 32, 140);
    if (notice) display.drawString(notice, 32, 205);
  }

 private:
  static constexpr uint16_t Background = 0x08A2;
  static constexpr uint16_t Panel = 0x1103;
  static constexpr uint16_t White = 0xF7DD;
  static constexpr uint16_t Muted = 0xBE78;
  static constexpr uint16_t Green = 0xD5B1;
  static constexpr uint16_t Disabled = 0x9D54;
  static constexpr tab5::Rect Back{1000, 640, 248, 64};
  static constexpr tab5::Rect Rescan{32, 640, 168, 64};
  static constexpr tab5::Rect Previous{216, 640, 104, 64};
  static constexpr tab5::Rect Next{328, 640, 104, 64};
  static constexpr tab5::Rect Saved{752, 640, 232, 64};
  static constexpr tab5::Rect PasswordBox{32, 132, 1216, 68};
  static constexpr int ListTop = 138;
  static constexpr int ListRowHeight = 76;
  bool portrait() const { return screen_.width < screen_.height; }
  unsigned visibleNetworks() const {
    return portrait() ? portrait_wifi::kVisibleNetworks : (screen_.height - 264) / ListRowHeight;
  }
  static constexpr tab5::Rect wifiRect(portrait_wifi::Rect box) {
    return {int16_t(box.x),int16_t(box.y),int16_t(box.w),int16_t(box.h)};
  }
  tab5::Rect footer(tab5::Rect button,portrait_wifi::Rect portraitButton) const {
    return portrait() ? wifiRect(portraitButton) : screen_.footer(button);
  }
  tab5::ScreenLayout screen_ = tab5::tab5Screen;
  bool keyboardReady_ = false;
  static constexpr int KeyTop = 246;
  static constexpr int KeyHeight = 58;
  static constexpr int KeyGap = 8;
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
    return {32, static_cast<int16_t>(ListTop + int(row) * ListRowHeight), 1216, 68};
  }

  tab5::Rect key(unsigned row, unsigned column, unsigned columns = 10) const {
    if (portrait()) return wifiRect(portrait_wifi::key(row,column,columns));
    const int width = 114;
    const int gap = 8;
    const int total = int(columns) * width + int(columns - 1) * gap;
    const int left = (1280 - total) / 2;
    return {static_cast<int16_t>(left + int(column) * (width + gap)),
            static_cast<int16_t>(KeyTop + int(row) * (KeyHeight + KeyGap + (screen_.height - 720) / 5)), width, KeyHeight};
  }

  tab5::Rect wideKey(unsigned row, unsigned column, unsigned span) const {
    const auto first = key(row, column);
    const auto last = key(row, column + span - 1);
    return {first.x, first.y, static_cast<int16_t>(last.x + last.w - first.x), first.h};
  }

  static void drawButton(lgfx::LGFXBase& display, tab5::Rect rect, const char* label,
                         BoardIcon icon = BoardIcon::None) {
    display.fillRect(rect.x, rect.y, rect.w, rect.h, Panel);
    display.drawRect(rect.x, rect.y, rect.w, rect.h, 0x3448);
    display.setFont(&fonts::lgfxJapanGothic_20);
    display.setTextColor(White);
    display.setTextDatum(lgfx::textdatum_t::middle_center);
    if (icon != BoardIcon::None)
      drawBoardIcon(display, icon, rect.x + 14, rect.y + rect.h / 2 - 10, White);
    display.drawString(label, rect.x + rect.w / 2 + (icon == BoardIcon::None ? 0 : 12), rect.y + rect.h / 2);
    display.setTextDatum(lgfx::textdatum_t::top_left);
  }

  static void drawKey(lgfx::LGFXBase& display, tab5::Rect rect, const char* label,
                      bool enabled = true, BoardIcon icon = BoardIcon::None) {
    display.fillRect(rect.x, rect.y, rect.w, rect.h, enabled ? Panel : Background);
    display.drawRect(rect.x, rect.y, rect.w, rect.h, enabled ? 0x3448 : Background);

    display.setFont(&fonts::lgfxJapanGothic_20);
    display.setTextColor(enabled ? White : Disabled, enabled ? Panel : Background);
    display.setTextDatum(lgfx::textdatum_t::middle_center);
    if (icon != BoardIcon::None)
      drawBoardIcon(display, icon, rect.x + 12, rect.y + rect.h / 2 - 10, enabled ? White : Disabled);
    display.drawString(label, rect.x + rect.w / 2 + (icon == BoardIcon::None ? 0 : 12), rect.y + rect.h / 2);
    display.setTextDatum(lgfx::textdatum_t::top_left);
  }

  void drawList(lgfx::LGFXBase& display) const {
    display.setFont(&fonts::lgfxJapanGothic_20);
    display.setTextColor(Muted);
    if (scanning) display.drawString("近くのネットワークを検索中", 32, 92);
    else if (notice) display.drawString(notice, 32, 92);
    else if (count == 0) display.drawString("見つかったネットワークはありません", 32, 92);
    else display.drawString(keyboardReady_ ? "タップで選択 / キーボード: ↑↓ 選択・Enter 決定・R 再検索・Esc 戻る" : "タップで選択", 32, 92);
    const unsigned highlighted = keyboardIndex_ < count && networks[keyboardIndex_].supported
                                     ? keyboardIndex_ : firstSupported(0);

    for (unsigned row = 0; row < visibleNetworks() && firstVisible_ + row < count; ++row) {
      const auto& network = networks[firstVisible_ + row];
      const auto rect = listRow(row);
      const uint16_t color = network.supported ? White : Disabled;
      display.fillRect(rect.x, rect.y, rect.w, rect.h, Panel);
      display.drawFastHLine(rect.x,rect.y+rect.h-1,rect.w,0x3448);
      const unsigned index = firstVisible_ + row;
      if (index == highlighted && network.supported)
        display.fillRect(rect.x, rect.y + 8, 5, rect.h - 16, Green);
      display.setTextDatum(lgfx::textdatum_t::top_left);
      display.setFont(&fonts::lgfxJapanGothic_20);
      display.setTextColor(color, Panel);
      display.setFont(&fonts::lgfxJapanGothic_24);
      display.drawString(network.ssid, rect.x + 18, rect.y + 8);
      char detail[64];
      snprintf(detail, sizeof(detail), "%d dBm   %s", int(network.rssi),
               network.supported ? "タップ/Enterで選択" : "非対応");
      display.setFont(&fonts::lgfxJapanGothic_16);
      display.setTextColor(network.supported ? Muted : Disabled, Panel);
      display.drawString(detail, rect.x + 18, rect.y + 42);
      if (network.saved) {
        display.setTextDatum(lgfx::textdatum_t::top_right);
        display.setTextColor(Green, Panel);
        display.drawString("保存済み", rect.x + rect.w - 18, rect.y + 22);
        display.setTextDatum(lgfx::textdatum_t::top_left);
      }
    }
    if (count) {
      char range[32];
      snprintf(range, sizeof(range), "%u - %u / %u", firstVisible_ + 1,
               std::min(count, firstVisible_ + visibleNetworks()), count);
      display.setTextDatum(lgfx::textdatum_t::middle_center);
      display.setTextColor(Muted);
      display.setFont(&fonts::lgfxJapanGothic_20);
      display.drawString(range, 640, screen_.footer(Back).y + 32);
      display.setTextDatum(lgfx::textdatum_t::top_left);
    }
    drawButton(display, screen_.footer(Rescan), scanning ? "検索中" : "再検索", BoardIcon::Refresh);
    if (firstVisible_ > 0) drawButton(display, screen_.footer(Previous), "前へ");
    if (firstVisible_ + visibleNetworks() < count) drawButton(display, screen_.footer(Next), "次へ");
    drawButton(display, screen_.footer(Back), "戻る", BoardIcon::Back);
  }

  void drawPassword(lgfx::LGFXBase& display) const {
    display.setFont(&fonts::lgfxJapanGothic_20);
    display.drawString(networks[selected].ssid, 32, 86);
    display.fillRect(PasswordBox.x, PasswordBox.y, PasswordBox.w, PasswordBox.h, Panel);
    display.drawRect(PasswordBox.x, PasswordBox.y, PasswordBox.w, PasswordBox.h, 0x3448);
    display.setFont(&fonts::lgfxJapanGothic_24);
    display.setTextColor(White, Panel);
    char masked[64]{};
    const size_t visible = std::min(passwordLength_, sizeof(masked) - 1);
    std::memset(masked, '*', visible);
    display.drawString(masked, PasswordBox.x + 18, PasswordBox.y + 17);

    display.setTextColor(Muted);
    display.setFont(&fonts::lgfxJapanGothic_16);
    display.drawString(notice ? notice : "ASCII 文字を入力してください", 32, 210);
    if (keyboardReady_) display.drawString("A164: 入力 / Backspace: 削除 / Enter: 接続 / Esc: 戻る", 650, 210);
    if (symbolLayer_) {
      drawSymbolKeys(display);
    } else {
      drawAlphaKeys(display);
    }
    drawButton(display, screen_.footer(Back), "戻る", BoardIcon::Back);
    if (networks[selected].saved) drawButton(display, screen_.footer(Saved), "保存済みで接続", BoardIcon::Wifi);
  }

  void drawAlphaKeys(lgfx::LGFXBase& display) const {
    for (unsigned column = 0; column < 10; ++column) {
      char label[2]{static_cast<char>('1' + column), 0};
      if (column == 9) label[0] = '0';
      drawKey(display, key(0, column), label);
      label[0] = withShift(AlphaTop[column]);
      drawKey(display, key(1, column), label);
    }
    for (unsigned column = 0; column < 9; ++column) {
      char label[2]{withShift(AlphaHome[column]), 0};
      drawKey(display, key(2, column, 9), label);
    }
    drawKey(display, wideKey(3, 0, 1), shifted_ ? "SHIFT ON" : "Shift");
    for (unsigned column = 0; column < 7; ++column) {
      char label[2]{withShift(AlphaBottom[column]), 0};
      drawKey(display, wideKey(3, column + 1, 1), label);
    }
    drawKey(display, wideKey(3, 8, 2), "削除", true, BoardIcon::Erase);
    drawKey(display, wideKey(4, 0, 2), "記号");
    drawKey(display, wideKey(4, 2, 6), "Space");
    drawKey(display, wideKey(4, 8, 2), "完了", passwordLength_ >= 8);
  }

  void drawSymbolKeys(lgfx::LGFXBase& display) const {
    for (unsigned row = 0; row < 3; ++row) {
      for (unsigned column = 0; column < 10; ++column) {
        const char label[2]{Symbols[row][column], 0};
        drawKey(display, key(row, column), label);
      }
    }
    drawKey(display, key(3, 0), "`");
    drawKey(display, key(3, 1), "~");
    drawKey(display, wideKey(3, 2, 6), "Space");
    drawKey(display, wideKey(3, 8, 2), "削除", true, BoardIcon::Erase);
    drawKey(display, wideKey(4, 0, 2), "英字");
    drawKey(display, wideKey(4, 8, 2), "完了", passwordLength_ >= 8);
  }

  Input tapList(int x, int y) {
    if (footer(Back,portrait_wifi::kBack).has(x, y)) return {Action::Back, 0};
    if (footer(Rescan,portrait_wifi::kScan).has(x, y)) {
      firstVisible_ = 0;
      keyboardIndex_ = firstSupported(0);
      return {Action::Scan, 0};
    }
    if (footer(Previous,portrait_wifi::kPrevious).has(x, y) && firstVisible_ > 0) {
      firstVisible_ -= std::min(firstVisible_,visibleNetworks());
      if (keyboardIndex_ >= firstVisible_ + visibleNetworks()) {
        keyboardIndex_ = firstVisible_;
        skipUnsupported(true);
      }
      return {};
    }
    if (footer(Next,portrait_wifi::kNext).has(x, y) && firstVisible_ + visibleNetworks() < count) {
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
    if (footer(Back,portrait_wifi::kBack).has(x, y)) {
      clearPassword();
      return {Action::Back, selected};
    }
    if (networks[selected].saved && footer(Saved,portrait_wifi::kSaved).has(x, y)) return {Action::UseSaved, selected};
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
