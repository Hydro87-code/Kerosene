// Kerosene for PS5: what the PS5 build (KEROSENE_PS5, "build.bat ps5") changes, in one place.
//
// The same source builds both. The PC build doesn't define KEROSENE_PS5 and is unchanged; the PS5 build is the same
// Kerosene.asi for VIModLoader (flashierpeak), which runs PC mods on a PS5 and stands in for ViceHook there. On it:
//   - there is a pad and no keyboard or mouse, so nothing in the menu speaks of keys (ps5_text.cpp) and whatever needed one
//     has a button (ui.cpp: Square, Triangle);
//   - every thread runs on the game's own script tick, so the ones that only serve Windows aren't started;
//   - every item drawn is copied, compared and placed each frame, so the menu draws far fewer of them and keeps its
//     picture between changes (ps5_draw.inl);
//   - every native goes through a lookup, so the ones that can't change anything here aren't called.
#pragma once

#ifdef KEROSENE_PS5
// The PS5 build's own version text: the version it's made from (version.h, checked in main.cpp), then which beta. Bump the
// last number with every build handed out. A literal, as Kerosene.rc reads it too.
#undef KEROSENE_VERSION_STRING
#undef KEROSENE_VERSION_TAG
#define KEROSENE_VERSION_TAG "beta"
#define KEROSENE_VERSION_STRING "0.15.0-ps5-beta.13"
// What people read: the banner, the start notification, Settings > About.
#define KEROSENE_VERSION_LABEL "v0.15.0 BETA 13"
#define KEROSENE_EDITION_LABEL "PS5 ONLY"
#undef KEROSENE_GAME_BUILD_STR
#define KEROSENE_GAME_BUILD_STR "1.0.2.1"
#endif

#ifndef RC_INVOKED
#include <string_view>
namespace ps5 {
#ifdef KEROSENE_PS5
constexpr bool kOn = true;
std::string_view text(std::string_view english);  // the PS5 wording of a text (ps5_text.cpp); itself when it has none

// VIModLoader answers the PC game's functions one by one. A row whose functions it doesn't have says so, N/A (Menu::notOnPs5).
inline const char* const kNotYet = "VIModLoader can't do this on a PS5 yet";
constexpr int kMenuRoom = 360;  // the shapes the loader shows in a frame (ps5_draw.inl)

bool hidden(std::string_view label);  // a row with nothing to do here (Windows, emulators, a keyboard): left off its page

// ps5_pad.cpp: the controller while the menu is open, and while you fly.
void menuActionsOff();          // the open menu: what the game does with the buttons the loader can't keep from it
void keepPad(bool rightStick);  // this frame the game gets none of the pad (rightStick: nor its camera)
void drivingOff(unsigned buttons);  // in a car: what the game does with these (GameInput's bits), this frame
void padTick(double now);       // after the modules: what they asked for
struct Flight {
    float fast = 1.f;   // R1 held: four times the speed. L1: a quarter
    int step = 0;       // d-pad up / down: the speed setting, a step
    float zoom = 0.f;   // d-pad left / right: 1 wider, -1 closer
    bool leave = false; // Circle, held
};
class Flying {
public:
    void begin();             // the flight starts: what's held now doesn't count
    Flight read(double now);  // once a frame while it lasts
private:
    unsigned short swallow_ = 0, was_ = 0;
    int dir_ = 0;
    bool menu_ = false;
    double next_ = 0, leaveAt_ = 0;
};
#else
constexpr bool kOn = false;
#endif
}  // namespace ps5
#endif
