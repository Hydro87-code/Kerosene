// The vehicle the game made for us, picked out of those around you (src/preset_find.h).
#include "../src/preset_find.h"

#include <cstdio>

using namespace preset_find;
static int failed = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failed; } } while (0)

int main() {
    const At asked{0, 0, 500};
    CHECK(distance({{0, 0, 500}, 7, true}, 7, asked, true, 0) == 0.f);
    CHECK(distance({{0, 0, 500}, 8, true}, 7, asked, true, 0) < 0.f);              // made from another
    CHECK(distance({{0, 0, 481}, 7, true}, 7, asked, true, 2) == 0.f);             // fallen for two seconds
    CHECK(distance({{0, 0, 481}, 0, true}, 7, asked, true, 2) < 0.f);              // doesn't say: not from below
    CHECK(distance({{0, 5, 500}, 0, true}, 7, asked, true, 0) == 5.f);
    CHECK(distance({{0, 20, 500}, 0, true}, 7, asked, true, 0) < 0.f && distance({{0, 20, 500}, 0, true}, 7, asked, false, 0) == 20.f);
    CHECK(distance({{0, 70, 500}, 7, true}, 7, asked, true, 0) < 0.f);             // somebody else's of the same version
    CHECK(distance({{0, 0, 500}, 7, false}, 7, asked, true, 0) < 0.f);       // somebody drives it
    CHECK(lateOne({{0, 0, 440}, 7, true}, 7, asked, true, 5));                // came late, fallen
    CHECK(!lateOne({{0, 0, 440}, 7, false}, 7, asked, true, 5) && !lateOne({{0, 0, 440}, 0, true}, 7, asked, true, 5));
    CHECK(!lateOne({{0, 12, 440}, 7, true}, 7, asked, true, 5) && !lateOne({{0, 0, 499}, 7, true}, 7, asked, false, 5));
    CHECK(!lateOne({{0, 0, 300}, 7, true}, 7, asked, true, 5));               // it can't have fallen that far
    CHECK(reach({0, 0, 482}, asked, 0) > 50.f && reach({150, 0, 482}, asked, 0) > 180.f && reach({9000, 0, 0}, asked, 0) == 400.f);
    std::printf(failed ? "%d failed\n" : "PASS: ours found behind a plane and while it falls, traffic left alone\n", failed);
    return failed != 0;
}
