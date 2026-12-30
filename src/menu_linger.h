// Kerosene - the moment after the menu closes: the button that closed it stays the menu's until it's let go, and never
// longer than kMost. A release that never arrives (a missed key-up) used to keep the menu's buttons from the game until
// the menu was next opened. No Windows here: tests/menu_linger_test.cpp runs it.
#pragma once

namespace menu_linger {

constexpr double kMost = 0.8;           // seconds the menu's own buttons are kept after it closes (a held d-pad: ui.cpp, until it's let go)
constexpr double kActionsMost = 0.3;    // ... and the game's actions on them switched off

class Linger {
    bool on = false, fresh = false;
    double from = 0;

  public:
    void closed() { on = fresh = true; }
    void opened() { on = false; }
    // Every frame with the menu closed: are its buttons still kept? *stuck: given up on with one still read as held.
    bool keep(double now, bool held, bool* stuck) {
        *stuck = false;
        if (!on) return false;
        if (fresh) fresh = false, from = now;
        if (!held) return on = false;
        if (now - from < kMost) return true;
        *stuck = true;
        return on = false;
    }
};

}  // namespace menu_linger
