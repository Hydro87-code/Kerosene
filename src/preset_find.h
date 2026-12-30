// Kerosene - which vehicle near you is the one the game just made for us (vpresets::spawnFromPreset). The game takes a request
// and the vehicle turns up some frames later, with nothing that says it's ours. No natives here: tests/preset_find_test.cpp runs it.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace preset_find {

struct At { float x, y, z; };
struct Seen {
    At at;
    uint32_t preset;  // the one it was made from, 0: not known
    bool empty;       // nobody in it: the game makes ours without a driver
};

inline float fallen(double since) { return 0.5f * 9.81f * float(since * since) + 1.f; }

constexpr float kKnown = 25.f;    // one made from our preset: this far from where it was asked for, besides its fall
constexpr float kGround = 25.f;   // one that doesn't say, asked for on the ground
constexpr float kInAir = 12.f;    // ... and overhead: never the traffic below

// How far it is from where it was asked for, less what it can have fallen since; -1: it isn't ours.
inline float distance(const Seen& s, uint32_t preset, const At& asked, bool overhead, double since) {
    if (!s.empty || (s.preset && s.preset != preset)) return -1.f;
    const float fall = fallen(since);
    const float down = asked.z - s.at.z;
    const float dz = down > 0.f ? std::max(0.f, down - (s.preset ? fall : 0.f)) : -down;
    const float d = std::sqrt((s.at.x - asked.x) * (s.at.x - asked.x) + (s.at.y - asked.y) * (s.at.y - asked.y) + dz * dz);
    return d < (s.preset ? kKnown : overhead ? kInAir : kGround) ? d : -1.f;
}

// One that came after the wait ended is taken away, so this is stricter: made overhead, surely from our preset, and straight below
// where it was asked for. A parked or driven one of the same version stays.
constexpr float kLateAcross = 8.f;
inline bool lateOne(const Seen& s, uint32_t preset, const At& asked, bool overhead, double since) {
    return overhead && s.preset && std::hypot(s.at.x - asked.x, s.at.y - asked.y) < kLateAcross &&
           distance(s, preset, asked, overhead, since) >= 0.f;
}

// How far around you to look: where it was asked for may be well behind you by now (a plane), and it falls.
inline float reach(const At& you, const At& asked, double since) {
    const float dx = you.x - asked.x, dy = you.y - asked.y, dz = you.z - asked.z;
    return std::min(400.f, std::sqrt(dx * dx + dy * dy + dz * dz) + kKnown + 10.f + fallen(since));
}

}  // namespace preset_find
