// The actions on the d-pad, out of a made-up table of the game's (src/control_actions.h).
#include "../src/control_actions.h"
#include <algorithm>
#include <cstdio>
#include <map>
#include <string>
using namespace control_actions;
static int failed = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failed; } } while (0)

struct Game {
    std::map<uint64_t, std::vector<uint8_t>> mem;
    template <class T> void put(uint64_t at, const T* p, size_t n) {
        const auto* b = reinterpret_cast<const uint8_t*>(p);
        mem[at].assign(b, b + n * sizeof(T));
    }
    bool operator()(uint64_t at, void* out, size_t n) const {
        auto it = mem.find(at);
        if (it == mem.end() || it->second.size() < n) return false;
        std::memcpy(out, it->second.data(), n);
        return true;
    }
};
int main() {
    const uint64_t image = 0x140000000, table = 0x20000000;
    const int field = 0x48;
    std::vector<std::vector<uint32_t>> acts = {
        {0x3003},                  // 1 radio: left
        {0x1056, 0x3001},          // 2 character switch: right, and a key
        {0x3006, 0x1020},          // 3 A
        {0x1025},                  // 4 the left arrow alone
        {0x1064, 0x3010},          // 5 flying: number pad 4 and a stick, stays
        {0x1041, 0x1044, 0x3012},  // 6 steering, stays
        {0x3000},                  // 7 sources that can't be read
    };
    while (acts.size() < 30) acts.push_back({0x3007});
    const uint32_t count = uint32_t(acts.size() + 1);
    std::vector<uint8_t> t(count * kStride);
    std::unordered_set<uint32_t> known;
    Game g;
    for (uint32_t i = 1; i < count; ++i) {
        uint8_t* r = &t[i * kStride];
        const uint32_t hash = 0xA0000000u + i, n = uint32_t(acts[i - 1].size());
        const uint64_t at = 0x30000000ull + i * 0x100;
        std::memcpy(r + field, &hash, 4), std::memcpy(r + kSourceCount, &n, 4), std::memcpy(r + kSources, &at, 8);
        if (i != 7) g.put(at, acts[i - 1].data(), n);
        if (i > 10) known.insert(hash);  // the names known aren't the d-pad's
    }
    g.put(image + kCountRva, &count, 1), g.put(image + kTableRva, &table, 1), g.put(table, t.data(), t.size());
    Result r = find(image, g, known);
    CHECK(r.actions == count && r.field == field);
    std::sort(r.hashes.begin(), r.hashes.end());
    CHECK((r.hashes == std::vector<uint32_t>{0xA0000001u, 0xA0000002u, 0xA0000004u}));
    // What shares a button with 3 (A, and a key): not what shares only a key, nor other buttons.
    {
        Game f = g;
        const uint32_t a10[] = {0x3009, 0x3006}, a11[] = {0x1020};
        f.put(0x30000000ull + 10 * 0x100, a10, 2), f.put(0x30000000ull + 11 * 0x100, a11, 1);
        std::vector<uint8_t> t3 = t;
        const uint32_t two = 2;
        std::memcpy(&t3[10 * kStride + kSourceCount], &two, 4);
        f.put(table, t3.data(), t3.size());
        auto s = sharing(image, f, known, {0xA0000003u});
        std::sort(s.begin(), s.end());
        CHECK((s == std::vector<uint32_t>{0xA0000003u, 0xA000000Au}));
        // 10 is on the button of 11.. too: sparing one of those spares 10, and 3 still goes.
        const uint32_t b10[] = {0x3007, 0x3006};
        f.put(0x30000000ull + 10 * 0x100, b10, 2);
        CHECK((sharing(image, f, known, {0xA0000003u}, -1, {0xA000000Cu}) == std::vector<uint32_t>{0xA0000003u}));
        CHECK(sharing(image, f, known, {0xA0000004u}).empty() && sharing(0, f, known, {0xA0000003u}).empty());
    }
    // Too few names known, or none: nothing is taken from the table.
    CHECK(find(image, g, {0xA0000001u, 0xA0000002u}).field == -1 && find(image, g, {}).hashes.empty());
    // The hash kept twice: either will do. Two different fields as likely as each other: neither.
    Game twice = g;
    std::vector<uint8_t> t2 = t;
    for (uint32_t i = 1; i < count; ++i) std::memcpy(&t2[i * kStride + 0x90], &t2[i * kStride + field], 4);
    twice.put(table, t2.data(), t2.size());
    CHECK(find(image, twice, known).hashes.size() == 3);
    for (uint32_t i = 1; i < count; ++i) {
        const uint32_t next = 0xA0000000u + i % (count - 1) + 1;
        std::memcpy(&t2[i * kStride + 0x90], &next, 4);
    }
    twice.put(table, t2.data(), t2.size());
    CHECK(find(image, twice, known).field == -1);
    // A table that isn't there, or a count that can't be.
    Game none = g;
    none.mem.erase(table);
    CHECK(find(image, none, known).actions == 0 && find(0, g, known).actions == 0);
    const uint32_t silly = 0x7FFFFFFF;
    none = g, none.put(image + kCountRva, &silly, 1);
    CHECK(find(image, none, known).actions == 0);
    std::printf(failed ? "%d failed\n" : "PASS: the d-pad's actions found, sticks left alone, unsure tables refused\n", failed);
    return failed != 0;
}
