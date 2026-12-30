// Kerosene - the game's own inventory requests, sent as its scripts send them (from the PS5 build, beta 10).
//
// Registering a vehicle at a shop is three of these: an item added at a place, an old one taken out, and the item's own data
// written (which stored vehicle it is, its garage and spot). Each is one call with a request object of the scripts': 8 bytes
// of its type's record, then the fields. The game reads the type's identity from that record (+0x10) and refuses any other.
//
// The records are looked up in the running scripts' own table, never made up: from the type of an item's data (an object the
// game hands out) to the program that has the requests, and there the "remove" request's record, checked by its identity.
// Its name's place in that record then gives the other two by name. Nothing is sent unless all of them are found, each once.
// Layouts: type records (0x88 bytes; identity +0x10, index +0x1C, program +0x50; a program's types at +0x30, name +0x10,
// imports +0x144/+0x148) and the remove request as ViceHook has them (MIT, src/flow.cpp); the others as the scripts fill them.
#include "kerosene.h"

#include <algorithm>
#include <cstring>

namespace itemreq {
namespace {
constexpr uint64_t kAdd = 0x33A0BCDC3D828DE9ull, kRemove = 0x57630A15EAAA0AC4ull, kSetData = 0x14CF9C31606769B5ull;  // (inventory, request) -> its number, 0: refused
constexpr uint64_t kState = 0x370F26D5ED02CF31ull;  // (inventory, number): 5 done, 6 failed
constexpr uint64_t kPointer = 0x00FFFFFFFFFFFFFFull;  // the top byte is the collector's
constexpr uint64_t kRemoveIdentity = 0x5C1D1191FBC36CF7ull;
constexpr uint32_t kProgram = 0x48391B87, kRemoveIndex = 1466;  // where the scripts keep these requests, and the remove one's number there
constexpr uint32_t kRecSize = 0x88, kMostTypes = 60000;
constexpr uint32_t kRemoveName = 0xBF28708Fu, kAddName = 0xE9C2FAE6u, kSetName = 0x43AC7580u;
constexpr uint32_t kDefault = 0xE4DF46D5u;

uint64_t g_remove = 0, g_add = 0, g_set = 0;
std::string g_said;
bool g_written = false;

template <typename T> T at(uint64_t p) { T v; memcpy(&v, reinterpret_cast<const void*>(p), sizeof v); return v; }
bool ok(uint64_t p, size_t n) { return p > 0x10000 && p < (1ull << 47) && p % 4 == 0 && vpresets::readable(p, n); }
void say(const std::string& s) { if (s != g_said) util::log("garage: %s", (g_said = s).c_str()); }

// A program's types: how many records in a row say they're this program's, each with its own number; no more than most.
uint32_t typesOf(uint64_t prog, uint32_t most, uint64_t* first) {
    const uint64_t t = *first = at<uint64_t>(prog + 0x30);
    uint32_t n = 0;
    uint64_t looked = 0;  // up to where it's known to be readable
    for (; n < most; ++n) {
        const uint64_t r = t + uint64_t(n) * kRecSize;
        if (r + kRecSize > looked && !ok(r, kRecSize)) break;
        looked = ((r + kRecSize - 1) | 0xFFF) + 1;
        if (at<uint32_t>(r + 0x1C) != n || at<uint64_t>(r + 0x50) != prog) break;
    }
    return n;
}
uint64_t named(uint64_t first, uint32_t n, uint32_t where, uint32_t name) {
    uint64_t found = 0;
    for (uint32_t i = 0; i < n; ++i) {
        const uint64_t r = first + uint64_t(i) * kRecSize;
        if (at<uint32_t>(r + where) != name) continue;
        if (found) return 0;
        found = r;
    }
    return found;
}
std::string words(uint64_t p, uint32_t n) {
    std::string s;
    for (uint32_t o = 0; o < n; o += 4) s += util::fmt("%08X ", at<uint32_t>(p + o));
    return s;
}
struct alignas(16) Request {
    uint8_t b[0x60] = {};
    template <typename T> void put(int o, T v) { memcpy(b + o, &v, sizeof v); }
};
// What's sent stays in memory, unchanged, long after the call: the game does a request some frames later, and nothing says it
// has its own copy by then (until beta 11 these were on the stack).
constexpr int kKept = 64;
Request& fresh() {
    static Request kept[kKept];
    static int next = 0;
    return kept[next++ % kKept] = Request();
}
uint32_t* keepData(const uint32_t data[16]) {
    struct alignas(16) Data { uint32_t d[32]; };  // room behind the fields
    static Data kept[kKept];
    static int next = 0;
    Data& k = kept[next++ % kKept] = Data();
    memcpy(k.d, data, 16 * sizeof(uint32_t));
    return k.d;
}
uint32_t send(uint64_t native, int inventory, Request& r, const char* what) {
    const uint32_t id = uint32_t(vh::invoke<int>(native, inventory, Any(reinterpret_cast<uint64_t>(r.b))));
    util::log("garage: %s: %08X", what, id);
    return id == 0xFFFFFFFFu ? 0 : id;
}
}  // namespace

// object: an item's data, as _INVENTORY_GET_FULL_INVENTORY_ITEM_DATA gives it.
bool ready(uint64_t object) {
    if (g_remove && g_add && g_set) return true;
    for (uint64_t n : {kAdd, kRemove, kSetData, kState})
        if (!game::nativeOk(n)) return say(util::fmt("the game has no native %016llX", (unsigned long long)n)), false;
    if (!ok(object, 0x40)) return say("no item data to go by"), false;
    const uint64_t rec = at<uint64_t>(object) & kPointer;
    if (!ok(rec, kRecSize)) return say(util::fmt("the data's type can't be read (%016llX)", (unsigned long long)rec)), false;
    const uint64_t own = at<uint64_t>(rec + 0x50);
    if (!ok(own, 0x150) || at<uint64_t>(own + 0x30) + uint64_t(at<uint32_t>(rec + 0x1C)) * kRecSize != rec)
        return say("the data's type isn't laid out as expected: " + words(rec, kRecSize)), false;
    // The program's ranges: which programs its types come from, 24 bytes each {program, ?, first, end}
    struct Range { uint64_t prog, x; uint32_t first, end; };
    uint64_t prog = at<uint32_t>(own + 0x10) == kProgram ? own : 0;
    uint32_t most = kMostTypes;
    const uint32_t n = at<uint32_t>(own + 0x144);
    const uint64_t ranges = at<uint64_t>(own + 0x148);
    std::string seen = util::fmt("%08X", at<uint32_t>(own + 0x10));
    if (n && n <= 256 && ok(ranges, size_t(n) * sizeof(Range)))
        for (uint32_t i = 0; i < n; ++i) {
            const Range r = at<Range>(ranges + i * sizeof(Range));
            if (r.end <= r.first || !ok(r.prog, 0x150)) continue;
            const uint32_t name = at<uint32_t>(r.prog + 0x10);
            seen += util::fmt(" %08X", name);
            if (name == kProgram) prog = r.prog, most = std::min(r.end - r.first, kMostTypes);
        }
    if (!prog) return say("the requests' program isn't among " + seen + ". Data: " + words(rec, kRecSize)), false;
    uint64_t first = 0;
    const uint32_t types = typesOf(prog, most, &first);
    const uint64_t remove = types > kRemoveIndex ? first + uint64_t(kRemoveIndex) * kRecSize : 0;
    if (!remove || at<uint64_t>(remove + 0x10) != kRemoveIdentity)
        return say(util::fmt("the remove request isn't where it should be (%u types of %u). ", types, most) + (remove ? words(remove, kRecSize) : "Data: " + words(rec, kRecSize))), false;
    for (uint32_t o = 0; o < kRecSize; o += 4) {
        if (at<uint32_t>(remove + o) != kRemoveName) continue;
        const uint64_t add = named(first, types, o, kAddName), set = named(first, types, o, kSetName);
        if (!add || !set) continue;
        g_remove = remove, g_add = add, g_set = set;
        util::log("garage: the game's requests found: %u types, names at +%02X; remove %u, add %u, set %u", types, o, at<uint32_t>(remove + 0x1C), at<uint32_t>(add + 0x1C),
                  at<uint32_t>(set + 0x1C));
        return true;
    }
    // Not by name: the program's own table of types, for finding another way (0x88 bytes each, no save or player data in it)
    if (!g_written) g_written = util::writeFile(util::dataDir() + L"garage_types.bin", std::string(reinterpret_cast<const char*>(first), size_t(types) * kRecSize));
    say(util::fmt("the requests' names aren't in their records (%u types). Remove: ", types) + words(remove, kRecSize) + "/ data: " + words(rec, kRecSize));
    return false;
}
uint32_t remove(int inventory, const uint64_t guid[2], uint32_t item) {
    if (!g_remove) return 0;
    Request& r = fresh();
    r.put(0x00, g_remove), r.put(0x08, util::joaat("removed")), r.put(0x10, util::joaat("Vehicles")), r.put(0x14, item), r.put(0x18, guid[0]), r.put(0x20, guid[1]), r.put(0x28, uint64_t(1));
    return send(kRemove, inventory, r, "take the old entry out");
}
uint32_t add(int inventory, uint32_t item, const uint64_t parent[2], uint32_t slot) {
    if (!g_add) return 0;
    Request& r = fresh();
    r.put(0x00, g_add), r.put(0x08, kDefault), r.put(0x10, 0xECEB95A9u), r.put(0x14, item), r.put(0x18, parent[0]), r.put(0x20, parent[1]);
    r.put(0x28, slot), r.put(0x2C, 1), r.put(0x30, 0x82F1E033u), r.put(0x34, -1);
    return send(kAdd, inventory, r, "add the new entry");
}
uint32_t setData(int inventory, const uint64_t guid[2], uint32_t item, const uint32_t data[16]) {
    if (!g_set) return 0;
    uint32_t* const d = keepData(data);
    d[1] &= 0x00FFFFFFu;  // the type alone, without the collector's marks
    Request& r = fresh();
    r.put(0x00, g_set), r.put(0x08, 0x5FC0CEBBu), r.put(0x10, util::joaat("Vehicles")), r.put(0x14, guid[0]), r.put(0x1C, guid[1]), r.put(0x24, item);
    r.put(0x28, uint64_t(reinterpret_cast<uintptr_t>(d)));
    return send(kSetData, inventory, r, "write the entry's data");
}
bool typesWritten() { return g_written && !g_set; }
int state(int inventory, uint32_t request) { return request ? vh::invoke<int>(kState, inventory, int(request)) : 6; }
}  // namespace itemreq
