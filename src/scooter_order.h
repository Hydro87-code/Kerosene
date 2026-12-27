// Works the game's own ScooterBros app for Owned Vehicles: opens the phone, goes to the app's tile, opens it, finds the car
// in its list and opens that car's request screen. It never presses anything there: what orders a car is left to the player.
// One button at a time, and nothing is pressed again before the phone was given time to show what the last press did. No game
// calls in here: vehowned.cpp hands it what the phone shows, and presses what it says.
#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <utility>
#include <vector>

#include "scooter_focus.h"

namespace scooter {

enum class Button { None, OpenPhone, Up, Down, Left, Right, Select };
constexpr int kInputFamilies = 3;  // the game has three sets of inputs that could be the phone's; moving the focus tells which is

struct PhoneState {
    bool up = false;               // the phone is out
    uint32_t tile = 0;             // the home screen's tile with focus (it stays while an app is open)
    std::vector<uint32_t> home;    // the home screen's tiles
    View app;                      // ScooterBros, when it's what's open
};

struct PhonePress {
    Button button = Button::None;
    int family = 0;
};

class PhoneOrder {
  public:
    enum class Step { Idle, Opening, Home, Launching, AskPlayer, List, Requesting, Ready, Failed };
    enum class Why { None, NoPhone, NoTile, Closed, NotListed, NoSelect, TimedOut };
    using Press = PhonePress;
    static constexpr double kHold = 0.10, kSettle = 0.30, kNoEffect = 0.80, kLaunch = 8.0, kOpen = 3.0;
    static constexpr double kPlayer = 45.0, kLimit = 90.0, kClosed = 1.5;

    void start(uint32_t car, uint32_t knownTile, double now) {
        *this = PhoneOrder();
        saveKey_ = car, tile_ = knownTile, began_ = now;
        to(Step::Opening, now);
    }
    void stop() { step_ = Step::Idle; }
    bool running() const { return step_ != Step::Idle && step_ != Step::Ready && step_ != Step::Failed; }
    Step step() const { return step_; }
    Why why() const { return why_; }
    int family() const { return family_; }

    // Once a frame. What to hold down in this frame.
    Press tick(const PhoneState& s, double now) {
        if (!running()) return {};
        if (now - began_ > kLimit) return fail(Why::TimedOut);
        const bool there = s.up || s.app.open();
        if (there) seen_ = true, goneAt_ = 0;
        else if (seen_ && step_ != Step::AskPlayer) {
            if (!goneAt_) goneAt_ = now;
            else if (now - goneAt_ > kClosed) return fail(Why::Closed);
        }
        if (pressed_ != Button::None) {  // one is under way
            const Look look = lookOf(s);
            if (!(look == before_)) {
                moved_ = pressed_, pressed_ = Button::None, settled_ = now + kSettle;
                if (moved_ != Button::Select && moved_ != Button::OpenPhone) {
                    if (!sure_) ways_.clear();  // what didn't move before then says nothing about the grid
                    family_ = tried_, sure_ = true;
                }
                if (step_ == Step::Home || step_ == Step::List) steps_++;
                return {};
            }
            if (now - pressedAt_ < kHold) return {pressed_, tried_};
            if (now - pressedAt_ < wait(pressed_)) return {};
            // Nothing happened. A direction is tried with the next set of inputs until one has worked; Select never is.
            const bool direction = pressed_ != Button::Select && pressed_ != Button::OpenPhone;
            if (direction && !sure_ && tried_ + 1 < kInputFamilies) return press(pressed_, tried_ + 1, s, now);
            moved_ = Button::None, stuck_ = pressed_, pressed_ = Button::None, settled_ = now;
        }
        if (now < settled_) return {};
        // ScooterBros being open settles where we are, however the player got there.
        if (s.app.open() && step_ != Step::List && step_ != Step::Requesting) {
            to(Step::List, now);
            settled_ = now + kSettle;
            return {};
        }
        switch (step_) {
        case Step::Opening:
            if (there) {
                to(Step::Home, now);
                settled_ = now + 0.7;  // it's still coming up
                return Press();
            }
            if (stuck_ == Button::OpenPhone) return ask(Why::NoPhone, now);
            return press(Button::OpenPhone, 0, s, now);
        case Step::Home: return home(s, now);
        case Step::Launching:
            // The app is recognized by its list. Nothing else is pressed: we don't know what's on the screen.
            if (now - since_ > kLaunch) return ask(Why::NoSelect, now);
            return {};
        case Step::AskPlayer:
            if (now - since_ > kPlayer) return fail(why_);
            return {};
        case Step::List: return list(s, now);
        case Step::Requesting:
            if (s.app.page == View::Page::Service && s.app.car.saveKey == saveKey_) return ready(s);
            return now - since_ > kLaunch ? fail(Why::NoSelect) : Press();  // never a second press: this may be the next screen
        default: return {};
        }
    }

  private:
    struct Look {
        bool up = false;
        uint32_t tile = 0, area = 0, row = 0;
        View::Page page = View::Page::None;
        uint32_t id = 0;
        bool operator==(const Look& o) const {
            return id == o.id && up == o.up && tile == o.tile && area == o.area && row == o.row && page == o.page;
        }
    };
    static Look lookOf(const PhoneState& s) { return {s.up || s.app.open(), s.tile, s.app.area, s.app.row, s.app.page, s.app.id}; }
    static double wait(Button b) { return b == Button::OpenPhone ? kOpen : b == Button::Select ? kLaunch : kNoEffect; }

    void to(Step step, double now) {
        step_ = step, since_ = now, steps_ = 0, moved_ = stuck_ = Button::None;
        ways_.clear(), rows_.clear(), turned_ = 0, down_ = Button::Down;
    }
    // (Plain statements here: MSVC gave an internal error on "return a, b, Press{};".)
    Press fail(Why w) {
        step_ = Step::Failed;
        why_ = w;
        pressed_ = Button::None;
        return Press();
    }
    // The player opens it, and we go on from there.
    Press ask(Why w, double now) {
        to(Step::AskPlayer, now);
        why_ = w;
        return Press();
    }
    Press ready(const PhoneState& s) {
        if (s.app.car.saveKey != saveKey_) return fail(Why::NotListed);
        step_ = Step::Ready;
        return Press();
    }
    Press press(Button b, int family, const PhoneState& s, double now) {
        pressed_ = b, tried_ = family, pressedAt_ = now, before_ = lookOf(s), moved_ = stuck_ = Button::None;
        return {b, family};
    }
    Press direction(Button b, const PhoneState& s, double now) { return press(b, sure_ ? family_ : 0, s, now); }

    // The home screen is a grid whose width isn't known. Where each direction led from each tile is kept, and the way to the
    // app's tile, or to the nearest direction not tried yet, is worked out from that.
    Press home(const PhoneState& s, double now) {
        if (!s.tile) return now - since_ > kOpen ? ask(Why::NoTile, now) : Press();
        if (!tile_ || std::find(s.home.begin(), s.home.end(), tile_) == s.home.end())
            return now - since_ > 1.0 ? ask(Why::NoTile, now) : Press();  // the home list can come a moment late
        const Button moved = std::exchange(moved_, Button::None), stuck = std::exchange(stuck_, Button::None);
        if (isDirection(moved) && before_.tile) {
            ways_[before_.tile][at(moved)] = s.tile;
            uint32_t& back = ways_[s.tile][at(opposite(moved))];
            if (!back) back = before_.tile;
        } else if (isDirection(stuck)) ways_[s.tile][at(stuck)] = s.tile;
        if (s.tile == tile_ && sure_) {
            to(Step::Launching, now);
            return press(Button::Select, family_, s, now);
        }
        // On the tile with the phone's inputs still unknown: any step off it and back tells which they are, and does nothing else.
        if (steps_ > 120) return ask(Why::NoTile, now);
        const Button next = wayTo(s.tile);
        return next == Button::None ? ask(sure_ ? Why::NoTile : Why::NoSelect, now) : direction(next, s, now);
    }
    static constexpr Button kWays[4] = {Button::Right, Button::Down, Button::Left, Button::Up};
    static bool isDirection(Button b) { return b == Button::Up || b == Button::Down || b == Button::Left || b == Button::Right; }
    static size_t at(Button b) { return size_t(std::find(kWays, kWays + 4, b) - kWays); }
    static Button opposite(Button b) { return kWays[(at(b) + 2) % 4]; }
    Button wayTo(uint32_t from) {
        std::vector<std::pair<uint32_t, Button>> reach{{from, Button::None}};  // a tile, and the first press on the way there
        std::set<uint32_t> known{from};
        Button untried = Button::None;
        for (size_t i = 0; i < reach.size(); ++i) {
            const auto [tile, first] = reach[i];
            if (tile == tile_ && i) return first;
            for (size_t k = 0; k < 4; ++k) {
                const uint32_t next = ways_[tile][k];
                const Button step = first == Button::None ? kWays[k] : first;
                if (!next && untried == Button::None) untried = step;
                if (next && known.insert(next).second) reach.push_back({next, step});
            }
        }
        return untried;
    }

    Press list(const PhoneState& s, double now) {
        if (s.app.page == View::Page::Service) return ready(s);  // the player opened a car's own screen
        if (!s.app.open()) return now - since_ > kLaunch ? fail(Why::Closed) : Press();
        if (s.app.car.saveKey == saveKey_) {
            if (!sure_) {  // as on the home screen: a step off the row and back tells which inputs are the phone's
                if (stuck_ != Button::None && ++turned_ >= 2) return fail(Why::NoSelect);
                return direction(turned_ ? Button::Up : Button::Down, s, now);
            }
            to(Step::Requesting, now);
            return press(Button::Select, family_, s, now);
        }
        if (area_ != s.app.area) {
            area_ = s.app.area, areaAt_ = now, rows_.clear(), down_ = Button::Down, stuck_ = Button::None;
            if (areas_.count(area_)) return fail(Why::NotListed);  // round again
        }
        if (!s.app.count && now - areaAt_ < 2.0) return {};  // it may still be filling
        rows_.insert(s.app.row);
        const Button stuck = std::exchange(stuck_, Button::None);
        if (stuck == Button::Right) return fail(Why::NotListed);  // no other part of the list
        bool ended = rows_.size() >= s.app.count;
        if (!ended && stuck == down_) {
            if (down_ == Button::Up) ended = true;
            else down_ = Button::Up;
        }
        if (!ended) return direction(down_, s, now);
        areas_.insert(area_);
        return direction(Button::Right, s, now);
    }

    Step step_ = Step::Idle;
    Why why_ = Why::None;
    uint32_t saveKey_ = 0, tile_ = 0, area_ = UINT32_MAX;
    double began_ = 0, since_ = 0, pressedAt_ = 0, settled_ = 0, goneAt_ = 0, areaAt_ = 0;
    bool seen_ = false, sure_ = false;
    int family_ = 0, tried_ = 0, steps_ = 0, turned_ = 0;
    Button pressed_ = Button::None, moved_ = Button::None, stuck_ = Button::None, down_ = Button::Down;
    Look before_;
    std::map<uint32_t, std::array<uint32_t, 4>> ways_;  // Right, Down, Left, Up of a tile: 0 not tried, itself: no way
    std::set<uint32_t> rows_, areas_;
};

}  // namespace scooter
