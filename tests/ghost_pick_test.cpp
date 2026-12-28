// When the variant preview is made, swapped and taken away (src/ghost_pick.h).
#include "../src/ghost_pick.h"
#include <cstdio>
using namespace ghost_pick;
static int failed = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failed; } } while (0)
int main() {
    Picker p;
    CHECK(p.step(1, 0, 0, false) == Do::Nothing);
    int made = 0;
    double t = 2;
    for (uint32_t row = 1; row <= 10; ++row, t += 0.1) made += p.step(t, row, 0, false) == Do::Make;  // scrolling by
    CHECK(made == 0);
    CHECK(p.step(t + 0.3, 10, 0, true) == Do::Nothing);   // the worker is busy
    CHECK(p.step(t + 0.3, 10, 0, false) == Do::Make);
    CHECK(p.step(t + 0.4, 10, 10, false) == Do::Nothing);  // it's there
    CHECK(p.step(t + 0.5, 11, 10, false) == Do::Nothing && p.step(t + 0.8, 11, 10, false) == Do::Make);
    p.failed = 11;                                         // the game wouldn't: the old one goes, no second try
    CHECK(p.step(t + 0.9, 11, 10, false) == Do::Remove && p.step(t + 5, 11, 0, false) == Do::Nothing);
    CHECK(p.step(t + 6, 12, 0, false) == Do::Nothing && p.step(t + 7, 11, 0, false) == Do::Nothing);
    CHECK(p.step(t + 8, 11, 0, false) == Do::Make);        // looked at again: tried again
    CHECK(p.step(t + 9, 0, 11, false) == Do::Remove);      // the page or the menu closed
    std::printf(failed ? "%d failed\n" : "PASS: one preview per row settled on, none left behind\n", failed);
    return failed != 0;
}
