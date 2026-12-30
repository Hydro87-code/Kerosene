// The menu's buttons after it closes (src/menu_linger.h): given back when let go, and always within kMost.
#include "../src/menu_linger.h"
#include <cstdio>
static int failed = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failed; } } while (0)
int main() {
    menu_linger::Linger l;
    bool stuck = false;
    CHECK(!l.keep(1, true, &stuck) && !stuck);  // never opened: the game's
    l.closed();                                 // let go after 0.1 s; pressed again: the game's
    CHECK(l.keep(10, true, &stuck) && l.keep(10.1, true, &stuck));
    CHECK(!l.keep(10.15, false, &stuck) && !stuck && !l.keep(10.2, true, &stuck));
    l.closed();                                 // a release that never comes
    double freeAt = 0;
    int gaveUp = 0;
    for (int f = 0; f < 6000; ++f) {
        const double now = 20 + f / 60.0;
        if (!l.keep(now, true, &stuck) && freeAt == 0) freeAt = now;
        gaveUp += stuck;
    }
    CHECK(freeAt > 20.7 && freeAt < 20.9 && gaveUp == 1);
    l.closed();                                 // opened again before it ended: nothing left over
    CHECK(l.keep(200, true, &stuck));
    l.opened();
    CHECK(!l.keep(200.1, true, &stuck) && !stuck);
    std::printf(failed ? "%d failed\n" : "PASS: closed menu gives every button back, a stuck one included\n", failed);
    return failed != 0;
}
