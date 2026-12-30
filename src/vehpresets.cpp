// Kerosene - vehicle presets: police, taxi and news versions, and the factory presets (0.9.2).
//
// In GTA VI a police Lowline isn't a model of its own: it's model `lowline` on its police mod kit (0x5542604E, the
// plain one is 0xA547B790), with a lightbar, sirens, push bar, police rims and livery. The game builds it from a
// preset: applying one of the police kit's presets to a plain Lowline turns it into the police car, kit and parts
// (tested in game 2026-12-06). The presets of every model and which are police / taxi / news come from the game files
// (research\vehicles\NOTES.md) and are listed in vehicles.txt under "Police & Emergency".
//
// Natives (letilav0/VISE's reading of build 1.0.2.1; the first three checked in game):
//   0xC16C62D9131B10A7 _GET_POSSIBLE_PRESETS_FOR_VEHICLE (vehicle, out*): the presets of the car's current kit, as the
//                      game's managed array (a pointer to it lands in the first cell): {.., count at +0x08, the size of
//                      an element (4) at +0x10, .., 4-byte hashes from +0x28}
//   0x6641A3E95C5A9BCF _APPLY_VEHICLE_PRESET_BY_HASH (vehicle, preset): kit, parts and livery of that preset
//   0xA94B764BC661FD57 _GET_MOD_ITEMS_ON_VEHICLE (vehicle, out*): the parts fitted now (same array layout)
// Every call is checked with nativeExists first; arrays are read only after VirtualQuery says the memory is there.
//
// Presets that leave the car without a body (0.10.0): every preset of two police kits, Stockade's 0x9E5792E8 (0x526BC3A0
// police, 0x6459677B harpoons) and Tempesta's 0xBADBDC96 (0x691E2C3B, and the standout
// Valiant Tempesta 0x1F500350: in game 2026-12-28). In GTA VI the body is a part too (the plain
// Stockade's D4F4F125), and applying a preset takes off every part the preset doesn't list (0x03815BE0); these presets
// don't list the body, so only the wheels, lights and their own parts were left (in game 2026-12-07: a plain Stockade
// has D4F4F125 9ECDD611 D055CA61 240DEA09, after 0x526BC3A0 9ECDD611 D055CA61 240DEA09 A47C7007). applyKeepingBody puts
// the parts it took off back on with the game's own add routine (vmods::addPart). The tracker-free fallback never
// picks one of these for a plain car (trackers.cpp).
#include "kerosene.h"

#include "preset_find.h"

#include <algorithm>
#include <cstddef>
#include <cstring>

namespace vpresets {
namespace {
constexpr uint64_t kPossible = 0xC16C62D9131B10A7ull;
constexpr uint64_t kPossibleForItem = 0x5E7295BC62A9C0D7ull;
constexpr uint64_t kPreloadModItem = 0x813BB26FB97959B2ull;
constexpr uint64_t kApply = 0x6641A3E95C5A9BCFull;
constexpr uint64_t kItemsOn = 0xA94B764BC661FD57ull;
constexpr uint32_t kBodyless[] = {0x1F500350u, 0x526BC3A0u, 0x6459677Bu, 0x691E2C3Bu};  // sorted (binary search)
// What each of them must keep: the parts of the model's plain kit that its police kit doesn't have at all (each kit's
// item list in vehicleinfo.zmt, research/vehicles/NOTES.md). Everything else the preset takes off (the plain livery
// and trim: D7D5E0F2 C4DEF766 4C36BF72 on a Stockade) is meant to go, and putting it back gave a Gruppe Sechs van.
// Stockade: its plain kit DE7B4163 has 11 items the police kit 9E5792E8 lacks; a spawned Stockade carries D4F4F125,
// the body. Tempesta: of the four parts that brought its body back in game, 5CB36189 and F4594156 are plain-kit
// parts (the police kit BADBDC96 has 7 items, none of them); EBB4160E and 0F25DCF9 aren't kit parts.
struct Keep { uint32_t preset; uint32_t items[11]; };
constexpr Keep kKeep[] = {
    {0x526BC3A0u, {0xD4F4F125u, 0x88201601u, 0xF4E59FE4u, 0x44FD5428u, 0x41158B4Cu, 0x720D918Du, 0xF53E76ADu, 0xBE101AADu,
                   0xE2FFD230u, 0x004DED54u, 0x7633AF9Du}},
    {0x6459677Bu, {0xD4F4F125u, 0x88201601u, 0xF4E59FE4u, 0x44FD5428u, 0x41158B4Cu, 0x720D918Du, 0xF53E76ADu, 0xBE101AADu,
                   0xE2FFD230u, 0x004DED54u, 0x7633AF9Du}},
    {0x691E2C3Bu, {0x5CB36189u, 0xF4594156u}},
    {0x1F500350u, {0x5CB36189u, 0xF4594156u}},
};
bool keeps(uint32_t preset, uint32_t item) {
    for (const Keep& k : kKeep)
        if (k.preset == preset)
            for (uint32_t i : k.items) if (i && i == item) return true;
    return false;
}

bool readablePtr(uint64_t p, size_t n) {
    if (p < 0x10000 || p + n < p) return false;
#ifdef _WIN32
    MEMORY_BASIC_INFORMATION mi;
    for (uint64_t q = p & ~0xFFFull; q < p + n; q += 0x1000)
        if (!VirtualQuery(reinterpret_cast<void*>(q), &mi, sizeof(mi)) || mi.State != MEM_COMMIT ||
            (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mi.Protect & 0xEE))
            return false;
#endif
    return true;
}

// The game's managed array of 32-bit hashes (seen in game: 4-byte elements from +0x28, the count at +0x08,
// an element's size at +0x10). That size was taken for the count before: only the first 4 were ever read.
std::vector<uint32_t> readHashes(uint64_t arr) {
    std::vector<uint32_t> out;
    if (!readablePtr(arr, 0x28)) return out;
    const uint32_t* head = reinterpret_cast<const uint32_t*>(arr);
    const uint64_t count = head[2];
    if (head[4] != 4 || count == 0 || count > 1024 || !readablePtr(arr + 0x28, size_t(count) * 4)) return out;
    const uint32_t* d = reinterpret_cast<const uint32_t*>(arr + 0x28);
    for (uint64_t i = 0; i < count; ++i)
        if (d[i]) out.push_back(d[i]);
    return out;
}

std::vector<uint32_t> arrayCall(uint64_t native, const Vehicle& v) {
    if (!game::exists(v) || !game::nativeOk(native)) return {};
    alignas(16) uint64_t buf[8] = {};
    vh::invoke<void>(native, v, reinterpret_cast<Any>(buf));
    return readHashes(buf[0]);
}

// How many of A are in B.
size_t shared(const std::vector<uint32_t>& a, const std::vector<uint32_t>& b) {
    size_t n = 0;
    for (uint32_t h : a) n += std::find(b.begin(), b.end(), h) != b.end();
    return n;
}

#if defined(_WIN32) && defined(_MSC_VER)
// Build 1794606036 (Xbox Series 1.0.2.1): internal vehicle-create submit (RVA 0x04ABE250).
// Setting flags[+0x46 - 0x38] = 1 and putting the 32-bit preset hash at +0x00 tells the game
// to build the vehicle whole from the preset (resolving model, mod kit, body, lights, and
// turret/weapon seats at creation time, instead of patching an existing vehicle).
constexpr uint64_t kCreateSubmitRva = 0x04ABE250u;
constexpr int32_t kCreateStatusTaken = 5;
constexpr int32_t kCreateStatusBusy = 1;
constexpr uint32_t kCreateNoRequest = 0xFFFFFFFFu;
constexpr uint8_t kCreateSubmitSig[] = {
    0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x68, 0x08, 0x00, 0x00,
    0xC5, 0x78, 0x29, 0xBC, 0x24, 0x50, 0x08, 0x00, 0x00};

struct alignas(16) CreateVec4 {
    float x = 0.0f, y = 0.0f, z = 0.0f, w = 0.0f;
};
struct alignas(16) PresetCreateRequest {
    uint64_t modelOrPreset = 0;       // +0x00: preset hash when flags[+0x46 - 0x38] == 1
    uint32_t randomType = 0;          // +0x08
    uint32_t reserved0 = 0;           // +0x0C
    void* variation = nullptr;        // +0x10
    uint32_t variationHash = 0;       // +0x18
    int32_t region = -1;              // +0x1C
    CreateVec4 position{};            // +0x20
    float heading = 0.0f;             // +0x30 (radians)
    float groundOffset = 0.0f;        // +0x34
    uint8_t flags[0x18]{};            // +0x38 (+0x3A=1, +0x45=1, +0x46=1 for preset create)
    float tuning = 0.0f;              // +0x50
    float placementRadius = 3.0f;     // +0x54
    uint64_t reserved1 = 0;           // +0x58
    uint32_t modCapacity = 9;         // +0x60
    uint32_t modCount = 0;            // +0x64
    uint32_t* mods = nullptr;         // +0x68
    uint32_t inlineMods[9]{};         // +0x70
    uint32_t reserved2[3]{};          // +0x94
    CreateVec4 rotation{};            // +0xA0
    uint32_t scriptHash = 0;          // +0xB0
    int32_t sourceIndex = -1;         // +0xB4
    float extraTuning = 0.0f;         // +0xB8
    uint32_t reserved3 = 0;           // +0xBC
};
static_assert(sizeof(PresetCreateRequest) == 0xC0);
static_assert(offsetof(PresetCreateRequest, position) == 0x20);
static_assert(offsetof(PresetCreateRequest, heading) == 0x30);
static_assert(offsetof(PresetCreateRequest, flags) == 0x38);
static_assert(offsetof(PresetCreateRequest, placementRadius) == 0x54);
static_assert(offsetof(PresetCreateRequest, modCapacity) == 0x60);
static_assert(offsetof(PresetCreateRequest, mods) == 0x68);
static_assert(offsetof(PresetCreateRequest, inlineMods) == 0x70);
static_assert(offsetof(PresetCreateRequest, sourceIndex) == 0xB4);

using CreateSubmitFn = uint32_t(__fastcall*)(PresetCreateRequest*, const void*, int32_t*);
int g_presetSpawnState = 0;  // 0 unchecked, 1 ready, -1 unavailable or faulted
uint64_t g_createSubmitAddr = 0;

bool checkPresetSpawn() {
    if (g_presetSpawnState) return g_presetSpawnState > 0;
    g_presetSpawnState = -1;
    if (getGameVersion() != KEROSENE_GAME_BUILD) return false;
    const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
    if (!base || !readablePtr(base + kCreateSubmitRva, sizeof(kCreateSubmitSig))) return false;
    if (std::memcmp(reinterpret_cast<const void*>(base + kCreateSubmitRva),
                    kCreateSubmitSig, sizeof(kCreateSubmitSig)) != 0) {
        util::log("presets: vehicle-create submit bytes at RVA %08llX don't match; preset rebuild disabled",
                  (unsigned long long)kCreateSubmitRva);
        return false;
    }
    g_createSubmitAddr = base + kCreateSubmitRva;
    g_presetSpawnState = 1;
    return true;
}

bool guardedSubmitPreset(PresetCreateRequest* req, uint32_t* outId, int32_t* outStatus) {
    *outId = kCreateNoRequest;
    *outStatus = 0;
    alignas(16) uintptr_t callbacks[12] = {};
    __try {
        *outId = reinterpret_cast<CreateSubmitFn>(g_createSubmitAddr)(req, callbacks, outStatus);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_presetSpawnState = -1;
        util::log("presets: vehicle-create submit faulted; preset rebuild disabled for this session");
        return false;
    }
}
#endif
}  // namespace
bool readable(uint64_t p, size_t n) { return readablePtr(p, n); }
std::vector<uint32_t> hashList(uint64_t arr) { return readHashes(arr); }

bool supported() { return game::nativeOk(kPossible) && game::nativeOk(kApply); }

bool bodyless(uint32_t preset) { return std::binary_search(std::begin(kBodyless), std::end(kBodyless), preset); }

std::vector<uint32_t> possible(const Vehicle& v) { return arrayCall(kPossible, v); }

std::vector<uint32_t> possibleForItem(uint32_t itemHash) {
    if (!itemHash || !game::nativeOk(kPossibleForItem)) return {};
    alignas(16) uint64_t buf[8] = {};
    vh::invoke<void>(kPossibleForItem, uint64_t(itemHash), uint64_t(0), reinterpret_cast<Any>(buf));
    return readHashes(buf[0]);
}

std::vector<uint32_t> items(const Vehicle& v) { return arrayCall(kItemsOn, v); }

// 0.15.5 (#492): a vehicle needs the game's mod component to hold parts. kItemsOn looks for it first and hands a list over
// only when it's there (one without parts too). The natives that fit a part (0xF8D9720AB9633C40), take one off
// (0xBAF45734DD937C4E) and put a preset on (kApply) don't look (read in 1.0.2.1's code): without the component they fault
// inside the lock every native takes. ViceHook gives that lock back since 0.14.0; before, the game froze. False when this
// build doesn't have kItemsOn: it can't be told then.
bool unmoddable(const Vehicle& v) {
    if (!game::exists(v) || !game::nativeOk(kItemsOn)) return false;
    alignas(16) uint64_t buf[8] = {};
    vh::invoke<void>(kItemsOn, v, reinterpret_cast<Any>(buf));
    return buf[0] == 0;
}

bool apply(const Vehicle& v, uint32_t preset) {
    if (!game::exists(v) || !preset || !game::nativeOk(kApply) || unmoddable(v)) return false;
    vh::invoke<void>(kApply, v, uint64_t(preset));
    return true;
}

bool applyKeepingBody(const Vehicle& v, uint32_t preset) {
    if (!bodyless(preset)) return apply(v, preset);
    // The game's own list (vmods::parts) holds every item of the car, paint and livery included (a Stockade has ~110).
    // Only the parts in kKeep go back (the body): put back more and the plain livery returns (a Gruppe Sechs van).
    vmods::Info in;
    std::vector<vmods::Part> before, now;
    const std::vector<uint32_t> modsBefore = items(v);
    const bool readable = vmods::inspect(v, &in) && vmods::parts(in, &before) && !before.empty();
    if (!apply(v, preset)) return false;
    if (!readable) {
        util::log("presets: 0x%08X applied; this build can't read the car's parts, so its body can't be put back", preset);
        return true;
    }
    auto has = [](const std::vector<vmods::Part>& l, uint32_t h) {
        for (const vmods::Part& p : l) if (p.hash == h) return true;
        return false;
    };
    auto list = [](const std::vector<uint32_t>& l) {
        std::string s;
        for (uint32_t h : l) s += util::fmt(" %08X", h);
        return s.empty() ? std::string(" none") : s;
    };
    // The game swaps the parts over the next frames: wait until the list changes (at most ~1 s).
    bool changed = false;
    for (int f = 0; f < 30 && game::exists(v); ++f) {
        WAIT(0);
        if (!vmods::inspect(v, &in) || !vmods::parts(in, &now)) continue;
        for (const vmods::Part& p : before) changed = changed || !has(now, p.hash);
        for (const vmods::Part& p : now) changed = changed || !has(before, p.hash);
        if (changed) break;
    }
    if (!changed) {
        util::log("presets: 0x%08X: the parts didn't change (%zu), nothing to put back", preset, before.size());
        return true;
    }
    std::vector<uint32_t> back;
    for (const vmods::Part& p : before)
        if (!has(now, p.hash) && keeps(preset, p.hash) && vmods::addPart(in, p.def))
            back.push_back(p.hash);
    for (int f = 0; f < 5 && game::exists(v); ++f) WAIT(0);
    util::log("presets: 0x%08X keeps the body: mod items before%s | put back%s | now%s (%zu -> %zu items in all)", preset,
              list(modsBefore).c_str(), list(back).c_str(), list(items(v)).c_str(), before.size(), now.size());
    return true;
}

#if !(defined(_WIN32) && defined(_MSC_VER))
bool (*g_testWhole)(uint32_t preset, uint64_t model, Vector3 pos, float heading, Vehicle* out) = nullptr;  // the simulator's create
#endif
bool canSpawnFromPreset() {
#if defined(_WIN32) && defined(_MSC_VER)
    return checkPresetSpawn();
#else
    return g_testWhole != nullptr;
#endif
}

// A preview also has the other way: the plain model with the preset put on.
bool canPreview() { return canSpawnFromPreset() || supported(); }

#if defined(_WIN32) && defined(_MSC_VER)
namespace {
// One that was asked for and hadn't turned up when the wait ended. It may still come, and then nobody has it: a real vehicle,
// overhead (in game, previews in a helicopter or plane).
struct Asked {
    uint32_t preset = 0;
    uint64_t model = 0;
    preset_find::At at{};
    bool overhead = false;
    double since = 0;
    std::vector<Vehicle> before;  // there already
};
std::vector<Asked> g_late;

Vehicle findAsked(const Asked& a, bool late, float* howFar) {
    const Vector3 me = game::coords(game::mover());
    const double since = util::now() - a.since;
    Vehicle best;
    *howFar = 1e9f;
    for (const Vehicle& c : game::nearbyVehicles(preset_find::reach({me.x, me.y, me.z}, a.at, since), 256)) {
        if (!game::exists(c) || std::find(a.before.begin(), a.before.end(), c) != a.before.end()) continue;
        if (a.model && game::modelOf(c) != a.model) continue;
        vmods::Info in;
        const Vector3 p = game::coords(c);
        const preset_find::Seen seen{{p.x, p.y, p.z}, vmods::inspect(c, &in) ? vmods::preset(in) : 0,
                                     !Entity(VEHICLE::GET_PED_IN_VEHICLE_SEAT(c, -1)).valid()};
        if (late && !preset_find::lateOne(seen, a.preset, a.at, a.overhead, since)) continue;
        const float d = preset_find::distance(seen, a.preset, a.at, a.overhead, since);
        if (d >= 0.f && d < *howFar) *howFar = d, best = c;
    }
    return best;
}
}  // namespace
#endif

// One that came too late, once: whoever asked has given up on it.
bool cameLate(Vehicle* out, const std::function<bool(const Vehicle&)>& ours) {
#if defined(_WIN32) && defined(_MSC_VER)
    for (size_t i = 0; i < g_late.size(); ++i) {
        if (util::now() - g_late[i].since > 12.0) {
            g_late.erase(g_late.begin() + long(i--));
            continue;
        }
        float d = 0.f;
        const Vehicle v = findAsked(g_late[i], true, &d);
        if (!v.valid()) continue;
        if (ours(v)) {  // made for a later request
            g_late[i].before.push_back(v);
            continue;
        }
        util::log("presets: 0x%08X came late, %.1f s after it was asked for: taken away", g_late[i].preset, util::now() - g_late[i].since);
        g_late.erase(g_late.begin() + long(i));
        *out = v;
        return true;
    }
#else
    (void)out, (void)ours;
#endif
    return false;
}

bool spawnFromPreset(uint32_t preset, uint64_t expectedModelKey, Vector3 pos, float headingRad,
                     const Vehicle& ignoreVeh, Vehicle* out) {
    if (out) *out = Vehicle{};
#if defined(_WIN32) && defined(_MSC_VER)
    if (!preset || !out || !checkPresetSpawn()) return false;
    if (expectedModelKey) game::loadModel(expectedModelKey, 3000);
    if (game::nativeOk(kPreloadModItem)) {
        vh::invoke<void>(kPreloadModItem, uint64_t(preset));
    }

    Asked asked;
    asked.preset = preset, asked.model = expectedModelKey, asked.at = {pos.x, pos.y, pos.z};
    asked.overhead = pos.z - game::coords(game::me()).z > 10.f;
    asked.before = game::nearbyVehicles(110.f, 256);
    asked.before.push_back(ignoreVeh);

    PresetCreateRequest req{};
    req.modelOrPreset = uint64_t(preset);
    req.region = -1;
    req.position = {pos.x, pos.y, pos.z, 0.0f};
    req.heading = headingRad;
    req.flags[0x3Au - 0x38u] = 1u;
    req.flags[0x45u - 0x38u] = 1u;
    req.flags[0x46u - 0x38u] = 1u;  // build vehicle whole from preset hash
    req.placementRadius = 3.0f;
    req.modCapacity = 9u;
    req.mods = req.inlineMods;
    req.sourceIndex = -1;

    uint32_t reqId = kCreateNoRequest;
    int32_t status = 0;
    bool submitted = false;
    for (int attempt = 0; attempt < 12; ++attempt) {
        if (!guardedSubmitPreset(&req, &reqId, &status)) {
            if (expectedModelKey) game::releaseModel(expectedModelKey);
            return false;
        }
        if (status == kCreateStatusTaken && reqId != kCreateNoRequest) {
            submitted = true;
            break;
        }
        if (status != kCreateStatusBusy) break;
        WAIT(50);
    }
    if (expectedModelKey) game::releaseModel(expectedModelKey);
    if (!submitted) {
        util::log("presets: preset-create 0x%08X refused (status=%d id=%08X)", preset, status, reqId);
        return false;
    }

    // Poll for the freshly created vehicle near pos for up to ~2.5 seconds. Near there, not near you: in a plane that's behind
    // you by the next frame.
    asked.since = util::now();
    const double deadline = asked.since + 2.5;
    for (int f = 0; f < 150 || util::now() < deadline; ++f) {
        WAIT(0);
        float bestDist = 0.f;
        const Vehicle best = findAsked(asked, false, &bestDist);
        if (best.valid()) {
            ENTITY::SET_ENTITY_AS_MISSION_ENTITY(best, TRUE, TRUE);
            ENTITY::SET_ENTITY_VISIBLE(best, TRUE);
            vnokey::unlock(best);
            *out = best;
            util::log("presets: spawned preset 0x%08X whole in %d frame(s) (dist=%.1fm, kit=%08X)",
                      preset, f + 1, bestDist, kitOf(best));
            return true;
        }
    }
    util::log("presets: preset-create 0x%08X timed out waiting for entity", preset);
    if (asked.overhead && g_late.size() < 16) g_late.push_back(std::move(asked));
    return false;
#else
    (void)ignoreVeh;
    return preset && out && g_testWhole && g_testWhole(preset, expectedModelKey, pos, headingRad, out);
#endif
}

uint32_t kitOf(const Vehicle& v) {
    vmods::Info info;
    return vmods::inspect(v, &info) ? vmods::kit(info) : 0;
}

// The preset that gives a captured vehicle's parts: every one of them, else the one with the most of them (its paint or a
// part was changed since), at least half. Older captures have only 4 parts: all 4 must be there.
uint32_t matchParts(const Vehicle& v, const std::vector<uint32_t>& candidates, const std::vector<uint32_t>& parts) {
    uint32_t best = 0;
    size_t most = parts.size() <= 4 ? parts.size() - 1 : parts.size() / 2;
    if (parts.empty()) return 0;
    for (uint32_t p : candidates) {
        if (!apply(v, p)) continue;
        const size_t n = shared(parts, items(v));
        if (n > most) most = n, best = p;
        if (n == parts.size()) break;
    }
    return best;
}

// "name=Police Lowline;preset=0x..;presets=0x..,0x..;items=0x..,0x.." (vehicles.txt's 4th column) and back.
std::string encode(const Setup& s) {
    std::string out;
    auto sep = [&] { if (!out.empty()) out += ";"; };
    auto list = [&](const char* key, const std::vector<uint32_t>& v) {
        if (v.empty()) return;
        sep();
        out += key;
        for (size_t i = 0; i < v.size(); ++i) out += util::fmt(i ? ",0x%08X" : "0x%08X", v[i]);
    };
    if (!s.name.empty()) {
        std::string n = s.name;
        for (char& c : n) if (c == ';' || c == '|' || c == '=') c = ' ';
        out += "name=" + util::trim(n);
    }
    if (s.preset) { sep(); out += util::fmt("preset=0x%08X", s.preset); }
    list("presets=", s.presets);
    list("items=", s.items);
    return out;
}

Setup decode(const std::string& text) {
    Setup s;
    auto list = [](const std::string& val, std::vector<uint32_t>* v) {
        for (const std::string& it : util::split(val, ','))
            if (uint32_t h = uint32_t(strtoull(util::trim(it).c_str(), nullptr, 0))) v->push_back(h);
    };
    for (const std::string& part : util::split(text, ';')) {
        const std::string p = util::trim(part);
        const size_t eq = p.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = util::lower(util::trim(p.substr(0, eq))), val = util::trim(p.substr(eq + 1));
        if (k == "preset") s.preset = uint32_t(strtoull(val.c_str(), nullptr, 0));
        else if (k == "name") s.name = val;
        else if (k == "presets") list(val, &s.presets);
        else if (k == "items") list(val, &s.items);
    }
    return s;
}
}  // namespace vpresets
