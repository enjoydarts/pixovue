#pragma once
#include <stdint.h>
// No dependence on Arduino. One instance per screen owner. Never use wall-clock time for the timeout.
namespace tab5 {
enum class Symbol : uint8_t { N225, TOPX, GSPC, IXIC, SOX, VIX, USDJPY, DJI, NDX, NYFANG };
enum class Mode : uint8_t { Auto, Peek, Pin };
class Selection {
  Symbol automatic_ = Symbol::GSPC, shown_ = Symbol::GSPC;
  Mode mode_ = Mode::Auto;
  uint32_t touched_ = 0;
public:
  Symbol current() const {return shown_;}
  Mode mode() const {return mode_;}
  uint32_t peekRemainingMs(uint32_t now) const {
    const uint32_t elapsed = now - touched_;
    return mode_ == Mode::Peek && elapsed < 60000u ? 60000u - elapsed : 0;
  }
  void market(Symbol f) { automatic_=f; if(mode_==Mode::Auto) shown_=f; }
  void choose(Symbol s, uint32_t now) {
    shown_=s; touched_=now; if(mode_!=Mode::Pin) mode_=Mode::Peek;
  }
  void interact(uint32_t now) {if(mode_==Mode::Peek) touched_=now;}
  void reset() {mode_=Mode::Auto; shown_=automatic_;}
  void toggle() {if(mode_==Mode::Pin) reset(); else mode_=Mode::Pin;}
  void tick(uint32_t now) {
    if(mode_==Mode::Peek && static_cast<uint32_t>(now-touched_)>=60000u) reset();
  }
};
}
