// Kerosene - which of the game's actions sit on the d-pad (the open menu's own buttons), read from the game's table of
// actions, so all of them can be switched off while the menu is open whatever their names are. No Windows or natives
// here: tests/control_actions_test.cpp runs it.
//
// The table (game build 1.0.2.1; its place, stride, source fields and the pad's source numbers as published by
// larp-more-better, prompted.rs): one record per action, each with a list of what it's bound to. A source is 0x1000 + a
// virtual-key code for a key, 0x3000.. for the pad: up, right, down, left, Y, B, A, X, ...
// Where a record keeps its action's hash isn't published: it's found by looking for the hashes of names that are known.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <unordered_set>
#include <utility>
#include <vector>

namespace control_actions {

constexpr uint64_t kCountRva = 0x0ab77bd4, kTableRva = 0x0ab77bd8;
constexpr size_t kStride = 0x160, kSourceCount = 0x1c, kSources = 0x20;
constexpr uint32_t kMaxActions = 8192, kMaxSources = 64;
constexpr int kEnoughNames = 12;  // known names found in one field before it's taken for the hash

inline bool dpad(uint32_t s) { return s >= 0x3000 && s <= 0x3003; }
// The arrows and the number pad's 2 4 6 8: the menu's directions on a keyboard.
inline bool arrow(uint32_t s) {
    return (s >= 0x1025 && s <= 0x1028) || s == 0x1062 || s == 0x1064 || s == 0x1066 || s == 0x1068;
}
// An action on the d-pad goes. One on the arrows goes only if nothing but keys and the d-pad works it: steering or flying
// that has a stick too stays.
inline bool menuDirection(const std::vector<uint32_t>& sources) {
    bool onArrow = false, other = false;
    for (uint32_t s : sources) {
        if (dpad(s)) return true;
        if (arrow(s)) onArrow = true;
        else if ((s & ~0xFFu) != 0x1000) other = true;
    }
    return onArrow && !other;
}

// Do two fields hold the same value in (nearly) every record? Then it's no matter which one is read.
inline bool sameField(const std::vector<uint8_t>& table, int a, int b) {
    size_t n = 0, same = 0;
    for (size_t at = kStride; at + kStride <= table.size(); at += kStride, ++n)
        same += std::memcmp(&table[at + size_t(a)], &table[at + size_t(b)], 4) == 0;
    return n && same * 10 >= n * 9;
}
// The field of a record that holds the action's hash, or -1 when no field clearly does.
inline int hashField(const std::vector<uint8_t>& table, const std::unordered_set<uint32_t>& known) {
    int best = -1, bestHits = 0;
    std::vector<int> hits(kStride / 4);
    for (size_t f = 0; f + 4 <= kStride; f += 4) {
        std::unordered_set<uint32_t> hit;
        for (size_t at = f; at + 4 <= table.size(); at += kStride) {
            uint32_t v;
            std::memcpy(&v, &table[at], 4);
            if (known.count(v)) hit.insert(v);
        }
        hits[f / 4] = int(hit.size());
        if (hits[f / 4] > bestHits) bestHits = hits[f / 4], best = int(f);
    }
    if (bestHits < kEnoughNames) return -1;
    for (size_t i = 0; i < hits.size(); ++i)
        if (int(i * 4) != best && hits[i] * 2 >= bestHits && !sameField(table, best, int(i * 4))) return -1;
    return best;
}

struct Result {
    uint32_t actions = 0;           // records in the table (0: it couldn't be read)
    int field = -1;                 // where a record keeps its hash (-1: not found, nothing is taken from the table)
    std::vector<uint32_t> hashes;   // the actions on the menu's directions
    std::unordered_set<uint32_t> bound;  // every action something is bound to: one that isn't here can't be set off by a button
};

// Every action with what it's bound to: visit(hash, sources). read(address, destination, size) -> bool, false for memory
// that isn't there. field: where the hash is, from an earlier read of the same game (it doesn't move, and finding it is the slow part).
template <class Read, class Visit>
Result each(uint64_t image, Read read, const std::unordered_set<uint32_t>& known, Visit visit, int field = -1) {
    Result r;
    uint32_t count = 0;
    uint64_t table = 0;
    if (!image || !read(image + kCountRva, &count, sizeof(count)) || !read(image + kTableRva, &table, sizeof(table)) ||
        !table || count < 2 || count > kMaxActions)
        return r;
    std::vector<uint8_t> all(size_t(count) * kStride);
    if (!read(table, all.data(), all.size())) return r;
    r.actions = count;
    r.field = field >= 0 && field + 4 <= int(kStride) ? field : hashField(all, known);
    if (r.field < 0) return r;
    std::vector<uint32_t> sources;
    for (uint32_t i = 1; i < count; ++i) {  // 0 is no action
        const uint8_t* rec = &all[size_t(i) * kStride];
        uint32_t n = 0, hash = 0;
        uint64_t at = 0;
        std::memcpy(&n, rec + kSourceCount, 4);
        std::memcpy(&at, rec + kSources, 8);
        std::memcpy(&hash, rec + r.field, 4);
        if (!hash || !n || !at) continue;
        r.bound.insert(hash);
        if (n > kMaxSources) continue;
        sources.assign(n, 0);
        if (!read(at, sources.data(), size_t(n) * 4)) continue;
        visit(hash, sources);
    }
    return r;
}

// The actions on the menu's directions.
template <class Read>
Result find(uint64_t image, Read read, const std::unordered_set<uint32_t>& known, int field = -1) {
    std::unordered_set<uint32_t> have;
    std::vector<uint32_t> hashes;
    Result r = each(image, read, known, [&](uint32_t hash, const std::vector<uint32_t>& sources) {
        if (menuDirection(sources) && have.insert(hash).second) hashes.push_back(hash);
    }, field);
    r.hashes = std::move(hashes);
    return r;
}

// The actions on any button (not a key: those are all kept from the game in flight) that one of `like` is on, those included.
// `spare`: these stay, and so does whatever shares a button or a stick with one of them.
template <class Read>
std::vector<uint32_t> sharing(uint64_t image, Read read, const std::unordered_set<uint32_t>& known, const std::unordered_set<uint32_t>& like,
                              int field = -1, const std::unordered_set<uint32_t>& spare = {}) {
    std::unordered_set<uint32_t> on, off, have;
    std::vector<uint32_t> hashes;
    auto key = [](uint32_t s) { return (s & ~0xFFu) == 0x1000; };
    std::vector<std::pair<uint32_t, uint32_t>> all;  // action, source
    each(image, read, known, [&](uint32_t hash, const std::vector<uint32_t>& sources) {
        for (uint32_t s : sources) {
            if (!s || key(s)) continue;
            all.push_back({hash, s});
            if (like.count(hash)) on.insert(s);
            if (spare.count(hash)) off.insert(s);
        }
    }, field);
    for (const auto& a : all) if (off.count(a.second)) have.insert(a.first);
    for (const auto& a : all)
        if (on.count(a.second) && have.insert(a.first).second) hashes.push_back(a.first);
    return hashes;
}

}  // namespace control_actions
