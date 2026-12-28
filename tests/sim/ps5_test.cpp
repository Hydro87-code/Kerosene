// The PS5 build's run (KEROSENE_SIM_PS5=<what>): Kerosene as VIModLoader hosts it on a PS5, with only the pad and the
// loader's drawing calls. "bench" prints what a frame costs (natives called, cells pushed, overlay items drawn) with the
// menu closed and open, for comparing two builds; it checks nothing. The checks are in ps5Checks (KEROSENE_PS5 builds).
#include "kerosene.h"
#include "ps5_harness.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>

namespace ps5sim {
Tally g_tally;

// A polygon as the overlay takes it: one strip per run of pixel rows with the same edges (half a pixel apart or less).
void poly(const float* xy, int n, uint32_t c) {
    if ((c & 0xFFu) == 0) return;
    ++g_tally.polys;
    float y0 = 1e9f, y1 = -1e9f;
    for (int i = 0; i < n; ++i) y0 = std::min(y0, xy[2 * i + 1] * 1080.f), y1 = std::max(y1, xy[2 * i + 1] * 1080.f);
    float l0 = -1e9f, r0 = -1e9f;
    for (float y = std::floor(y0 + .5f) + .5f; y < y1; y += 1.f) {
        float l = 1e9f, r = -1e9f;
        for (int i = 0; i < n; ++i) {
            const float ax = xy[2 * i] * 1920.f, ay = xy[2 * i + 1] * 1080.f;
            const float bx = xy[2 * ((i + 1) % n)] * 1920.f, by = xy[2 * ((i + 1) % n) + 1] * 1080.f;
            if ((ay <= y) == (by <= y)) continue;
            const float x = ax + (y - ay) * (bx - ax) / (by - ay);
            l = std::min(l, x), r = std::max(r, x);
        }
        ++g_tally.polyRows;
        if (r > l && (std::fabs(l - l0) >= .5f || std::fabs(r - r0) >= .5f)) ++g_tally.items, l0 = l, r0 = r;
    }
}
void maskOn(const uint8_t*, int, int) { ++g_tally.masks; }
void maskOff() {}
int padKind() { return 2; }
const char* layerName() { return "VicePort (eboot.bin; game image PS5 1.0.2.1)"; }
int textWidth(const char*, float) { return 0; }

struct Mark { size_t calls, cells; Tally t; std::chrono::steady_clock::time_point at; };

void measure(Harness& h, const char* what, int n) {
    std::map<std::string, int> before;
    h.callCounts(before);
    const size_t c0 = h.calls(), k0 = h.cells();
    const Tally t0 = g_tally;
    const auto w0 = std::chrono::steady_clock::now();
    h.frames(n);
    const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - w0).count();
    std::map<std::string, int> after;
    h.callCounts(after);
    const double f = n;
    printf("BENCH %-34s natives %6.1f  cells %6.1f  items %6.1f  (polys %5.1f, mask %4.1f)  cpu %7.1f us\n", what,
           double(h.calls() - c0) / f, double(h.cells() - k0) / f, double(g_tally.items - t0.items) / f, double(g_tally.polys - t0.polys) / f,
           double(g_tally.masks - t0.masks) / f, us / f);
    std::vector<std::pair<int, std::string>> top;
    for (auto& p : after) if (const int d = p.second - before[p.first]) top.push_back({d, p.first});
    std::sort(top.rbegin(), top.rend());
    for (size_t i = 0; i < top.size() && i < 14; ++i) printf("        %6.2f  %s\n", top[i].first / f, top[i].second.c_str());
}
}  // namespace ps5sim

bool ps5Checks(ps5sim::Harness& h);

bool ps5Test(const std::string& what, ps5sim::Harness& h) {
    using namespace ps5sim;
    if (what != "bench") return ps5Checks(h);
    h.frames(600);
    measure(h, "closed, on foot", 600);
    h.vehicle(true);
    h.frames(300);
    measure(h, "closed, in a car", 600);
    h.vehicle(false);
    h.frames(60);
    h.toggleMenu();
    h.frames(60);
    measure(h, "open, main menu", 300);
    h.pad(0x0002), h.frames(1);
    measure(h, "open, holding d-pad down", 120);
    h.pad(0), h.frames(30);
    h.select("Player");
    h.pad(0x1000), h.frames(2), h.pad(0), h.frames(40);
    measure(h, "open, Player page", 300);
    return true;
}

#ifndef KEROSENE_PS5
bool ps5Checks(ps5sim::Harness&) { printf("not a PS5 build\n"); return false; }
#endif
