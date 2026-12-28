// Kerosene - the see-through vehicle preview: what to do with it this frame. One is made only once a row has been
// highlighted for a moment (scrolling past ten rows makes one, not ten), and one the game wouldn't build isn't asked for
// again until another row was looked at. No natives here: tests/ghost_pick_test.cpp runs it.
#pragma once
#include <cstdint>

namespace ghost_pick {

constexpr double kSettle = 0.25;  // seconds a row stays highlighted before its preview is made

enum class Do { Nothing, Make, Remove };

struct Picker {
    uint64_t row = 0;     // what the highlighted row stands for, 0 none
    double since = 0;
    uint64_t failed = 0;
    double settle = kSettle;

    // shown: the row the preview there now is of (0: there is none). busy: the worker has something to do.
    Do step(double now, uint64_t highlighted, uint64_t shown, bool busy) {
        if (highlighted != row) {
            row = highlighted, since = now;
            failed = 0;
        }
        if (busy || row == shown) return Do::Nothing;
        if (!row || row == failed) return shown ? Do::Remove : Do::Nothing;
        return now - since >= settle ? Do::Make : Do::Nothing;  // the old one stays until the new one is there
    }
};

}  // namespace ghost_pick
