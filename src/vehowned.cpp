// Kerosene - Owned Vehicles (Scooter Bros): spawn your owned cars from the Scooter Bros app straight from the menu.
//
// How it works:
//   - On GTA VI Xbox Series 1.0.2.1 (build 1794606036), the game holds every owned vehicle's saved configuration
//     (save key, mod kit, model hash, and full fitted part list: paint, wheels, rims, body mods, liveries, tint,
//     performance upgrades...) in its live vehicle save-record table (image + 0x0A4B9C2C / 0x0A4B9C30).
//   - Reading is strictly read-only through ReadProcessMemory with verified instruction signatures and torn-read
//     checks (scooter_owned.h): unsupported builds fail closed.
//   - Selecting an owned vehicle spawns it directly like a Scooter Bros delivery (ignoring Vehicle Spawner
//     overrides such as Despawn Previous, Spawn Limit, Placement, No Trackers, No Key Needed, and My License Plate),
//     restores its kit and every fitted part 1:1, and binds the spawned vehicle back to its existing Scooter Bros
//     garage entry (serial decorator 0x45EEBD7D, personal-vehicle decorator 0x05C88851, owned/not-stolen flags,
//     character personal-vehicle world blip group, and Story VM vehicle-manager tracking kVehicles:0x3A1A82) so
//     the game recognizes it as your real owned car without creating duplicate garage records.
//   - Like the app, one owned car per character is out: once the new one is there, the previous one goes (found by the
//     serial the story's vehicle manager tracked, or because this menu delivered it). A car somebody sits in goes when
//     it's empty. The old one fades out and the new one fades in: Kerosene's own effect, not the game's (the app's own
//     delivery script isn't identified in this build). With Spawn Inside off a Scooter Bros employee drives the car up and
//     leaves on a scooter (Courier).
//   - Right-arrow applies that owned car's exact look/mods to the vehicle you're currently sitting in (same model).
//   - "Copy to Saved Vehicles..." copies any owned Scooter Bros vehicle into a Kerosene Saved Vehicles slot.
#include "kerosene.h"
#include "scooter_focus.h"
#include "scooter_owned.h"
#include "story_vm.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <unordered_map>

namespace vowned {
namespace {

constexpr uint32_t kJason = 0x072B3FF4u, kLucia = 0xD058819Fu;
constexpr uint32_t kJasonShort = 0x257E5BACu, kLuciaShort = 0x2FE5AF54u;
constexpr uint32_t kJasonBlipGroup = 0x0D37D8C8u, kLuciaBlipGroup = 0xD283E361u;
constexpr int kSerialDecor = 0x45EEBD7D;
constexpr int kOwnedBoolDecor = 0x05C88851;
constexpr uint64_t kSetWorldBlipEntity = 0x65F45909812A5248ull;
constexpr uint64_t kClearWorldBlipFlag = 0xC663AE0D5D968A80ull;
constexpr uint64_t kSetWorldBlipEnabled = 0x480014E54CD33903ull;

struct OwnedCar {
    uint32_t saveKey = 0;
    uint32_t kit = 0;
    uint32_t model32 = 0;
    uint64_t modelKey = 0;
    std::string modelName;    // internal name (e.g. "ganado"), or "0x..." if unknown
    std::string displayName;  // human-readable name (e.g. "'70 Ganado")
    std::string paintName;    // primary paint name from vehicle_parts.txt, if found
    std::string liveryName;   // livery name from vehicle_parts.txt, if found
    std::vector<uint32_t> parts;
    scooter::GarageBinding garage;  // matched Story VM garage entry (owner, serial, ItemId), if found
};

scooter::ScanStatus g_status = scooter::ScanStatus::Empty;
std::vector<OwnedCar> g_cars;
double g_scannedAt = -1e9;
constexpr double kCountRefreshInterval = 2.0;

// Standalone Spawn Inside toggle for Owned Vehicles (off by default: spawns beside you like Scooter Bros).
bool g_spawnInside = false;

// Optional model & serial hints observed when the user browses Scooter Bros on the in-game phone (vpreview::drawPhone).
std::unordered_map<uint32_t, uint64_t> g_phoneModels;
std::unordered_map<uint32_t, uint32_t> g_phoneSerials;

// The car this menu last delivered for each character (by owner key).
struct Delivered {
    Vehicle v;
    uint64_t model = 0;
    uint32_t serial = 0;
};
std::unordered_map<uint32_t, Delivered> g_delivered;

// Cars on their way out (from `start` < 0 until nobody sits in them, then a fade), and the new one's fade in. tick() runs them.
constexpr double kFade = 0.7;
constexpr double kRevealAnyway = 8.0;  // a new car never stays invisible, whatever happened to its delivery
struct Leaving {
    Vehicle v;
    double start = -1;
    double giveUp = 0;  // the delete is tried again until then
};
struct Arriving {
    Vehicle v;
    double start = 0;
};
// The app's delivery, as Kerosene plays it with Spawn Inside off: a Scooter Bros employee drives the car up from a road
// nearby, gets out and leaves on a scooter. The app's own script isn't identified, so this is made from the game's own
// models and tasks. Whatever goes wrong, the car ends up on the spot next to you.
struct Courier {
    enum Step { Waiting, Starting, Driving, GettingOut, Mounting, Riding } step = Waiting;
    Vehicle car, scooter;
    Ped ped;
    Vector3 spot{};        // where the spawner put the car, next to you
    float heading = 0;
    double until = 0;      // when this step ends, whatever happened
    std::string name;
};
std::vector<Leaving> g_leaving;
std::vector<std::shared_ptr<Courier>> g_couriers;
std::vector<Arriving> g_arriving;

// Simulator / test injection (used by tests/sim/sim.cpp on Linux).
bool g_simActive = false;
scooter::ScanStatus g_simStatus = scooter::ScanStatus::Empty;
std::vector<scooter::OwnedRecord> g_simRecords;

int g_page = -1;
int g_savePage = -1;

uint32_t activeLeadKey() {
    switch (uint32_t(PLAYER::VI_GET_PLAYER_CHARACTER_HASH(0))) {
        case kJason:
        case kJasonShort:
            return kJason;
        case kLucia:
        case kLuciaShort:
            return kLucia;
        default:
            return 0;
    }
}

const char* leadName(uint32_t key) {
    if (key == kJason) return "Jason";
    if (key == kLucia) return "Lucia";
    return nullptr;
}

uint32_t serialOn(const Vehicle& v) {
    if (!DECORATOR::DECOR_EXIST_ON(v, kSerialDecor)) return 0;
    const uint32_t s = uint32_t(DECORATOR::DECOR_GET_INT(v, kSerialDecor));
    return scooter::realSerial(s) ? s : 0;
}

// A story mission's (ePopulationType 7, world.cpp). What Kerosene made counts as script-made too, so a car this menu
// delivered reads 7 as well: it's never a mission's.
bool missionCar(const Vehicle& v) { return ENTITY::GET_ENTITY_POPULATION_TYPE(v) == 7 && !game::spawnedByKerosene(v); }

bool occupied(const Vehicle& v) {
    if (game::vehicle() == v) return true;
    for (int seat = -1; seat < 8; ++seat)
        if (game::exists(VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, seat))) return true;
    return false;
}

// Puts the lead's previous owned car on its way out, now that `fresh` is there, and remembers `fresh` as the one out.
void replacePrevious(const Vehicle& fresh, const scooter::Order& order, const std::vector<scooter::GarageBinding>& garages) {
    if (!game::exists(fresh)) return;
    Delivered before;
    if (const auto it = g_delivered.find(order.lead); order.lead && it != g_delivered.end()) {
        const Delivered& d = it->second;
        // Still that car: its serial, or its model when it never had one.
        if (game::exists(d.v) && (d.serial ? serialOn(d.v) == d.serial : game::modelOf(d.v) == d.model)) before = d;
    }

    std::vector<Vehicle> look = game::nearbyVehicles(3000.f, 512);
    look.push_back(game::vehicle());
    look.push_back(PLAYER::GET_PLAYERS_LAST_VEHICLE());
    look.push_back(before.v);
    int going = 0, waiting = 0;
    for (const Vehicle& v : look) {
        if (!v.valid() || !game::exists(v)) continue;
        scooter::OutCar car;
        car.serial = serialOn(v);
        car.delivered = before.v.valid() && v == before.v;
        car.isNew = v == fresh;
        car.mission = missionCar(v);
        const bool goes = scooter::replacedByOrder(order, car, garages);
        if (!car.isNew && (car.serial || car.delivered))
            util::log("owned vehicles: also out: serial=%08X delivered=%d population=%d mission=%d: %s", car.serial,
                      car.delivered ? 1 : 0, int(ENTITY::GET_ENTITY_POPULATION_TYPE(v)), car.mission ? 1 : 0, goes ? "goes" : "stays");
        if (!goes) continue;
        if (std::any_of(g_leaving.begin(), g_leaving.end(), [&](const Leaving& l) { return l.v == v; })) continue;
        g_leaving.push_back({v, -1});
        ++going;
        waiting += occupied(v) ? 1 : 0;
    }
    if (order.owner) g_delivered[order.owner] = {fresh, game::modelOf(fresh), order.serial};
    util::log("owned vehicles: previous car: tracked=%08X delivered=%08X, %d going (%d once empty)",
              order.trackedBefore, before.serial, going, waiting);
}

void hideArriving(const Vehicle& v) {
    ENTITY::SET_ENTITY_ALPHA(v, 0, FALSE);
    g_arriving.push_back({v, util::now() + kRevealAnyway});
}
void revealArriving(const Vehicle& v) {
    for (Arriving& a : g_arriving)
        if (a.v == v) a.start = std::min(a.start, util::now());
}

const models::Model* modelNamed(models::Kind kind, const char* name) {
    for (const models::Model& m : models::list(kind))
        if (m.name == name && m.setup.empty()) return &m;
    return nullptr;
}

float flat(const Vector3& a, const Vector3& b) { return std::hypot(a.x - b.x, a.y - b.y); }

// A road point 35 to 95 m from you, on your level: the farthest one found, facing the way that road runs.
bool courierStart(const Vector3& at, Vector3* pos, float* heading) {
    if (!game::nativeOk(0x34DBCCABDC3002B3ull)) return false;  // GET_CLOSEST_VEHICLE_NODE_WITH_HEADING
    float best = 0;
    for (float reach : {80.f, 55.f})
        for (int k = 0; k < 8; ++k) {
            alignas(16) float p[8] = {};
            alignas(16) float h[4] = {};
            const Vector3 probe = game::vec(at.x + reach * std::cos(k * 0.785398f), at.y + reach * std::sin(k * 0.785398f), at.z);
            if (!PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(probe, reinterpret_cast<Any>(p), reinterpret_cast<Any>(h), 1, 3.0f, FALSE))
                continue;
            if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2]) || !std::isfinite(h[0])) continue;
            const Vector3 node = game::vec(p[0], p[1], p[2]);
            const float d = flat(node, at);
            if (d < 35.f || d > 95.f || std::fabs(node.z - at.z) > 8.f || d <= best) continue;
            bool blocked = false;
            for (const Vehicle& o : game::nearbyVehicles(110.f, 64)) blocked = blocked || game::dist(game::coords(o), node) < 6.f;
            if (blocked) continue;
            best = d;
            *pos = node;
            *heading = std::fabs(h[0]) > 6.3f ? h[0] * 0.0174533f : h[0];  // degrees, as in GTA V
        }
    return best > 0;
}

void placeCar(const Vehicle& v, const Vector3& at, float heading) {
    game::teleport(v, game::vec(at.x, at.y, at.z + 0.6f));
    ENTITY::SET_ENTITY_HEADING(v, heading);
    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(v, FALSE, 0, FALSE);
}

// Worker fiber: the courier at the wheel of the car, on a road nearby. False: nothing was moved.
bool startCourier(Courier& c) {
    const models::Model* who = modelNamed(models::PEDS, "s_m_x_aa_scooterbros_00");
    const Vector3 at = game::coords(game::me());
    Vector3 from{};
    float heading = 0;
    if (!who || !courierStart(at, &from, &heading) || !game::loadModel(who->key, 4000)) return false;
    const bool made = game::createHelperPed(who->key, game::vec(from.x, from.y, from.z + 1.0f), heading, &c.ped);
    game::releaseModel(who->key);
    if (!made || !game::exists(c.ped)) return false;
    if (!game::exists(c.car) || game::vehicle() == c.car) return false;
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(c.ped, TRUE, TRUE);
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(c.ped, TRUE);
    PED::SET_PED_KEEP_TASK(c.ped, TRUE);
    placeCar(c.car, from, heading);
    PED::SET_PED_INTO_VEHICLE(c.ped, c.car, -1);
    for (int i = 0; i < 20 && VEHICLE::GET_PED_IN_VEHICLE_SEAT(c.car, -1) != c.ped; ++i) WAIT(0);
    if (VEHICLE::GET_PED_IN_VEHICLE_SEAT(c.car, -1) != c.ped) {
        placeCar(c.car, c.spot, c.heading);
        return false;
    }
    VEHICLE::SET_VEHICLE_ENGINE_ON(c.car, TRUE, TRUE, FALSE);
    TASK::TASK_VEHICLE_DRIVE_TO_COORD(c.ped, c.car, c.spot, 13.f, 1, 0, 786468, 4.f, -1.f);  // autodrive.cpp's Fast (avoids traffic)
    util::log("owned vehicles: courier: bringing %s from %.0f m", c.name.c_str(), flat(from, at));
    return true;
}

// Worker fiber: the scooter next to the courier, and off they go.
bool startScooter(Courier& c) {
    const models::Model* ride = modelNamed(models::VEHICLES, "mobilityscooter");
    if (!ride || !game::exists(c.ped) || ENTITY::IS_ENTITY_DEAD(c.ped) || !game::loadModel(ride->key, 4000)) return false;
    const float h = game::heading(c.ped);
    const bool made = game::createVehicle(ride->key, game::offset(c.ped, 0.f, 1.8f, 0.2f), h, &c.scooter);
    game::releaseModel(ride->key);
    if (!made || !game::exists(c.scooter) || !game::exists(c.ped)) return false;
    vnokey::unlock(c.scooter);
    PED::SET_PED_INTO_VEHICLE(c.ped, c.scooter, -1);
    VEHICLE::SET_VEHICLE_ENGINE_ON(c.scooter, TRUE, TRUE, FALSE);
    TASK::TASK_VEHICLE_DRIVE_WANDER(c.ped, c.scooter, 9.f, Hash(786468), FALSE);
    return true;
}

#ifdef _WIN32
bool readProcessMem(uintptr_t addr, void* dst, size_t size) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(addr), dst, size, &got) && got == size;
}
#endif

// ---- Story VM Scooter Bros garage reader & personal-vehicle tracker (build 1794606036) --------------------------
#if defined(_WIN32) && defined(_MSC_VER)
namespace vmGarage {
constexpr uint32_t kVehicles = 0x0E8E47D1u;
constexpr uint32_t kLists = 0xB6CB0CEBu;
constexpr uint32_t kItems = 0x48391B87u;
constexpr uint32_t kEquippedBit = 1u << 11;

struct Session {
    uintptr_t image = 0;
    storyVm::Context script;

    bool call(uint32_t program, uint32_t offset, std::initializer_list<uint64_t> args,
              uint64_t* result = nullptr, uint32_t returns = 0) const {
        const auto owner = storyVm::importProgram(script.root, program);
        if (!owner) return false;
        storyVm::FunctionRef fn{offset, 0, owner};
        return storyVm::call(image, script, &fn, uint32_t(args.size()), args.begin(), returns, result,
                             "Owned Vehicles");
    }

    bool serves(uintptr_t mgr, uint32_t charKey) const {
        return storyVm::isType(mgr, kVehicles, 0x4D1u) && storyVm::read<uint32_t>(mgr + 0x124) == charKey;
    }

    uintptr_t managerFor(uint32_t charKey) const {
        const auto type = storyVm::typeRecord(storyVm::importProgram(script.root, storyVm::kSharedStory), 0x41Au,
                                              0xE9B5D96A49B84556ull);
        if (!type) return 0;
        const auto scan = storyVm::findObjects(image, {type});
        if (!scan.complete) return 0;
        uintptr_t found = 0;
        bool multiple = false;
        for (const auto services : scan.objects) {
            auto candidate = storyVm::read<uintptr_t>(services + 0x58);
            for (uintptr_t at = 8; !serves(candidate, charKey) && at < 0x200; at += 8) {
                candidate = storyVm::read<uintptr_t>(services + at);
            }
            if (!serves(candidate, charKey)) continue;
            if (found && found != candidate) multiple = true;
            found = candidate;
        }
        return multiple ? 0 : found;
    }

    bool listGarageFor(uint32_t charKey, std::vector<scooter::GarageBinding>& out) const {
        const uintptr_t mgr = managerFor(charKey);
        if (!mgr) return false;
        uint64_t garage = 0, open = 0;
        if (!call(kVehicles, 0x4C5B7u, {mgr, charKey, reinterpret_cast<uint64_t>(&garage), 0}, &open, 1) ||
            !uint32_t(open) || !garage) {
            return false;
        }
        uint64_t listed = 0, listObj = 0, size = 0;
        if (!call(storyVm::kShared, 0x612CD5u, {garage, reinterpret_cast<uint64_t>(&listObj)}, &listed, 1) ||
            !listObj) {
            return false;
        }
        if (!call(kLists, 0x81050u, {listObj}, &size, 1)) return false;
        const uint32_t count = uint32_t(size) > 256u ? 256u : uint32_t(size);
        for (uint32_t n = 0; n < count; ++n) {
            uint64_t cells[8]{};
            if (!call(kLists, 0x810A2u, {listObj, n}, cells, 8)) return false;
            if (!cells[0] && !cells[1]) continue;
            uint64_t entry = 0, known = 0;
            if (!call(storyVm::kShared, 0x6F19Fu,
                      {garage, cells[0], cells[1], reinterpret_cast<uint64_t>(&entry)}, &known, 1) ||
                !uint32_t(known) || !entry) {
                continue;
            }
            uint64_t vehObj = 0;
            if (!call(storyVm::kShared, 0x2756B9u, {entry}, &vehObj, 1) || !vehObj) continue;
            if (!storyVm::isType(vehObj, kItems, 0x972u)) continue;

            const uint32_t owner = storyVm::read<uint32_t>(vehObj + 0x10);
            const uint32_t serial = storyVm::read<uint32_t>(vehObj + 0x14);
            const uint32_t saveKey = storyVm::read<uint32_t>(vehObj + 0x20);
            const uint32_t flags = storyVm::read<uint32_t>(vehObj + 0x24);
            if (!serial || serial == UINT32_MAX) continue;

            scooter::GarageBinding b;
            b.owner = owner ? owner : charKey;
            b.serial = serial;
            b.saveKey = (saveKey && saveKey != UINT32_MAX) ? saveKey : 0;
            b.itemA = cells[0];
            b.itemB = cells[1];
            b.equipped = (flags & kEquippedBit) != 0;
            out.push_back(b);
        }
        return !storyVm::uncertain();
    }
};

bool storyFreeRoamReady() {
    if (!game::exists(game::me()) || ENTITY::IS_ENTITY_DEAD(game::me())) return false;
    if (STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS() || CAM::IS_SCREEN_FADED_OUT()) return false;
    return true;
}

std::vector<scooter::GarageBinding> readAllGarages() {
    std::vector<scooter::GarageBinding> out;
    if (storyVm::uncertain() || !storyFreeRoamReady()) return out;
    const uintptr_t image = reinterpret_cast<uintptr_t>(getGameBase());
    if (!storyVm::supported(image)) return out;
    Session s{image, storyVm::current()};
    if (!s.script.shared) return out;
    s.listGarageFor(kJason, out);
    if (!storyVm::uncertain()) {
        s.script = storyVm::current();
        if (s.script.shared) s.listGarageFor(kLucia, out);
    }
    return out;
}

// Binds an already-spawned owned vehicle `v` to its existing Story VM garage entry so GTA VI treats it
// identically to a car summoned through the Scooter Bros app (map blip, trunk, tracking, recovery).
// Never calls kVehicles:0x3B079C (grant), so existing garage slots are never duplicated or overwritten.
bool bindPersonalVehicle(const Vehicle& v, uint32_t saveKey, uint32_t phoneSerial,
                         uint32_t* outOwner, uint32_t* outSerial, bool* outTracked,
                         uint32_t* outTrackedBefore, std::vector<scooter::GarageBinding>* outGarages) {
    if (outTrackedBefore) *outTrackedBefore = 0;
    if (outOwner) *outOwner = 0;
    if (outSerial) *outSerial = 0;
    if (outTracked) *outTracked = false;
    if (!game::exists(v)) return false;

    const uint32_t lead = activeLeadKey();
    const std::vector<scooter::GarageBinding> all = readAllGarages();
    if (outGarages) *outGarages = all;
    const scooter::GarageBinding* match = scooter::matchGarageBinding(saveKey, phoneSerial, lead, all);

    const uint32_t serial = match ? match->serial : phoneSerial;
    const uint32_t owner = match ? match->owner : lead;
    if (outOwner) *outOwner = owner;
    if (outSerial) *outSerial = serial;

    // 1. Remove any stale duplicate world instance of this exact owned car (same serial decorator).
    if (serial) {
        const Vehicle playerVeh = game::vehicle();
        for (const Vehicle& other : game::nearbyVehicles(120.f, 64)) {
            if (!game::exists(other) || other == v || other == playerVeh) continue;
            const int otherSerial = DECORATOR::DECOR_GET_INT(other, kSerialDecor);
            if (otherSerial != -1 && uint32_t(otherSerial) == serial) {
                Vehicle del = other;
                game::deleteEntity(del);
            }
        }
    }

    // 2. Apply engine ownership flags & personal-vehicle decorators directly on the spawned car.
    VEHICLE::SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER(v, TRUE);
    VEHICLE::SET_VEHICLE_IS_STOLEN(v, FALSE);
    if (serial) {
        DECORATOR::DECOR_SET_INT(v, kSerialDecor, int(serial));
    }
    DECORATOR::DECOR_SET_BOOL(v, kOwnedBoolDecor, TRUE);

    // 3. Attach the active protagonist's personal-vehicle world blip group when this car is theirs.
    const bool mine = (lead != 0 && owner == lead);
    if (mine) {
        const uint32_t blipGroup = (lead == kJason) ? kJasonBlipGroup : kLuciaBlipGroup;
        if (game::nativeOk(kSetWorldBlipEntity)) {
            vh::invoke<void>(kSetWorldBlipEntity, uint64_t(blipGroup), v);
        }
        if (game::nativeOk(kClearWorldBlipFlag)) {
            vh::invoke<void>(kClearWorldBlipFlag, uint64_t(blipGroup), 9);
            vh::invoke<void>(kClearWorldBlipFlag, uint64_t(blipGroup), 7);
            vh::invoke<void>(kClearWorldBlipFlag, uint64_t(blipGroup), 8);
        }
        if (game::nativeOk(kSetWorldBlipEnabled)) {
            vh::invoke<void>(kSetWorldBlipEnabled, uint64_t(blipGroup), TRUE);
        }
    }

    // 4. Hand the spawned vehicle handle to the Story VM vehicle manager (kVehicles:0x3A1A82) so
    //    the story scripts track it as the active personal vehicle for this existing garage item.
    if (mine && match && match->valid() && !storyVm::uncertain() && storyFreeRoamReady()) {
        const uintptr_t image = reinterpret_cast<uintptr_t>(getGameBase());
        if (storyVm::supported(image)) {
            Session s{image, storyVm::current()};
            const uintptr_t mgr = s.script.shared ? s.managerFor(lead) : 0;
            if (mgr) {
                uint64_t prevRaw = UINT32_MAX;
                uint32_t prevTracked = 0;
                if (s.call(kVehicles, 0x2373F9u, {mgr, lead}, &prevRaw, 1) && uint32_t(prevRaw) != UINT32_MAX) {
                    prevTracked = uint32_t(prevRaw);
                    if (outTrackedBefore) *outTrackedBefore = prevTracked;
                }
                s.script = storyVm::current();
                const uintptr_t mgrNow = s.script.shared ? s.managerFor(lead) : 0;
                if (mgrNow && !storyVm::uncertain()) {
                    const bool ok = s.call(kVehicles, 0x3A1A82u,
                                           {mgrNow, v.a, v.b, 1u, match->serial, match->itemA, match->itemB,
                                            prevTracked, prevTracked ? 1u : 0u});
                    if (ok && !storyVm::uncertain()) {
                        WAIT(100);
                        s.script = storyVm::current();
                        const uintptr_t mgrVerify = s.script.shared ? s.managerFor(lead) : 0;
                        uint64_t trackedNow = UINT32_MAX;
                        if (mgrVerify && s.call(kVehicles, 0x2373F9u, {mgrVerify, lead}, &trackedNow, 1) &&
                            uint32_t(trackedNow) == match->serial) {
                            if (outTracked) *outTracked = true;
                        }
                    }
                }
            }
        }
    }

    util::log("owned vehicles: ownership bind saveKey=%08X serial=%08X owner=%08X lead=%08X garageMatch=%d tracked=%d",
              saveKey, serial, owner, lead, match ? 1 : 0, (outTracked && *outTracked) ? 1 : 0);
    return serial != 0;
}
}  // namespace vmGarage
#endif

// Resolves model key + names for a raw OwnedRecord using 4 independent fallbacks:
//   1. 64-bit key from the game's kit catalog (already in rec.modelKey)
//   2. 64-bit key observed when browsing Scooter Bros on the phone
//   3. Mod kit hash matched against data/vehicle_parts.txt (vshop::kitsOf)
//   4. 32-bit JOAAT hash matched against Kerosene's vehicle model list
OwnedCar enrichRecord(const scooter::OwnedRecord& rec,
                      const std::vector<scooter::GarageBinding>& garageItems,
                      uint32_t preferredOwner) {
    OwnedCar car;
    car.saveKey = rec.saveKey;
    car.kit = rec.kit;
    car.model32 = rec.model32;
    car.modelKey = rec.modelKey;
    car.parts = rec.parts;

    uint32_t phoneSerial = 0;
    if (const auto sit = g_phoneSerials.find(car.saveKey); sit != g_phoneSerials.end()) {
        phoneSerial = sit->second;
    }
    if (const scooter::GarageBinding* match =
            scooter::matchGarageBinding(car.saveKey, phoneSerial, preferredOwner, garageItems)) {
        car.garage = *match;
    }

    const models::Model* matched = nullptr;
    if (car.modelKey) matched = models::find(models::VEHICLES, car.modelKey);

    if (!matched) {
        const auto it = g_phoneModels.find(car.saveKey);
        if (it != g_phoneModels.end() && it->second) {
            car.modelKey = it->second;
            matched = models::find(models::VEHICLES, car.modelKey);
        }
    }

    if (!matched && car.kit) {
        for (const models::Model& m : models::list(models::VEHICLES)) {
            if (!m.setup.empty()) continue;
            for (const vshop::Kit& k : vshop::kitsOf(m.name)) {
                if (k.kit == car.kit) {
                    matched = &m;
                    break;
                }
            }
            if (matched) break;
        }
    }

    if (!matched && car.model32) {
        for (const models::Model& m : models::list(models::VEHICLES)) {
            if (!m.setup.empty()) continue;
            if (util::joaat(m.name.c_str()) == car.model32) {
                matched = &m;
                break;
            }
        }
    }

    if (matched) {
        car.modelKey = matched->key;
        car.modelName = matched->name;
        car.displayName = models::vehicleName(*matched);
    } else if (car.modelKey) {
        car.modelName = util::fmt("0x%016llX", (unsigned long long)car.modelKey);
        car.displayName = car.modelName;
    } else {
        car.modelName = util::fmt("#%08X", car.model32);
        car.displayName = util::fmt(i18n::tr("Unknown Vehicle (%08X)").c_str(), car.model32);
    }

    // Extract human-readable primary paint and livery names from vehicle_parts.txt to distinguish cars.
    for (uint32_t part : car.parts) {
        if (!part || !vshop::named(part)) continue;
        const uint32_t slot = vshop::slotOf(part);
        if (slot == scooter::kPrimaryPaintSlot && car.paintName.empty()) {
            car.paintName = vshop::partName(part);
        } else if (slot == scooter::kLiverySlot && car.liveryName.empty()) {
            car.liveryName = vshop::partName(part);
        }
        if (!car.paintName.empty() && !car.liveryName.empty()) break;
    }
    return car;
}

void scanNow(bool logDetails, bool readGarageVm = false) {
    g_scannedAt = util::now();
    g_cars.clear();

    scooter::ScanResult result;
    if (g_simActive) {
        result.status = g_simStatus;
        result.cars = g_simRecords;
        result.totalRows = uint32_t(g_simRecords.size());
    } else {
#ifdef _WIN32
        if (getGameVersion() != KEROSENE_GAME_BUILD) {
            result.status = scooter::ScanStatus::UnsupportedBuild;
        } else {
            const uintptr_t base = reinterpret_cast<uintptr_t>(getGameBase());
            result = scooter::scanOwnedRecords(readProcessMem, base, true);
        }
#else
        result.status = scooter::ScanStatus::UnsupportedBuild;
#endif
    }

    std::vector<scooter::GarageBinding> garageItems;
#if defined(_WIN32) && defined(_MSC_VER)
    if (readGarageVm && !g_simActive && result.status == scooter::ScanStatus::Ok && !result.cars.empty()) {
        garageItems = vmGarage::readAllGarages();
    }
#else
    (void)readGarageVm;
#endif

    const uint32_t lead = activeLeadKey();
    g_status = result.status;
    g_cars.reserve(result.cars.size());
    for (const scooter::OwnedRecord& rec : result.cars) {
        g_cars.push_back(enrichRecord(rec, garageItems, lead));
    }

    if (logDetails) {
        util::log("owned vehicles: scan status=%d found=%zu (raw=%u skipped=%u garageItems=%zu)",
                  int(g_status), g_cars.size(), result.totalRows, result.skippedRows, garageItems.size());
    }
}

void ensureFresh() {
    if (util::now() - g_scannedAt >= kCountRefreshInterval) scanNow(false, false);
}

// Worker fiber: applies an owned Scooter Bros car's kit and every part 1:1 onto `v`,
// and when `bindOwnership` is true, registers `v` as the player's live tracked Scooter Bros car.
void restoreOwned(const Vehicle& v, const OwnedCar& car, bool bindOwnership) {
    if (!game::exists(v)) return;
    if (bindOwnership) hideArriving(v);  // it fades in once it's whole
    for (int i = 0; i < 3 && game::exists(v); ++i) WAIT(0);
    if (!game::exists(v)) return;

    // 1. Switch to the owned car's mod kit if the spawned car came out on a different kit.
    vmods::Info in;
    const uint32_t kitNow = vmods::inspect(Entity(v), &in) ? vmods::kit(in) : 0;
    uint32_t preset = 0;
    if (car.kit && kitNow && kitNow != car.kit && !car.modelName.empty()) {
        for (const vshop::Kit& k : vshop::kitsOf(car.modelName)) {
            if (k.kit == car.kit && !k.presets.empty()) {
                preset = k.presets.front();
                break;
            }
        }
    }
    if (preset && vpresets::supported()) {
        vpresets::applyKeepingBody(v, preset);
        for (int i = 0; i < 5 && game::exists(v); ++i) WAIT(0);
        vshop::forgetCar();
    }
    if (!game::exists(v)) return;

    // 2. Read the spawned car's current slots and plan exact removals + fits.
    std::vector<uint32_t> slotHashes;
    const bool fromGame = vmods::inspect(Entity(v), &in) && in.ecs && vmods::slotList(in, &slotHashes) && !slotHashes.empty();
    if (!fromGame) slotHashes = vshop::knownSlots();

    std::vector<std::pair<uint32_t, uint32_t>> currentSlots;
    currentSlots.reserve(slotHashes.size());
    for (uint32_t slot : slotHashes) {
        const int64_t cur = vshop::readSlot(v, slot);
        if (cur < 0) continue;
        if (cur == 0 && !fromGame) continue;
        currentSlots.emplace_back(slot, uint32_t(cur));
    }

    // Restore exact Scooter Bros parts 1:1 (no Vehicle Spawner tracker overrides — any stock tracker on the
    // base spawn that isn't on the owned car is stripped automatically by the 1:1 slot diff).
    const scooter::RestorePlan plan =
        scooter::buildRestorePlan(car.parts, currentSlots, vshop::slotOf, false);

    vshop::beginBatch(car.displayName);
    for (const auto& kv : plan.slotChanges) {
        vshop::fit(v, kv.first, kv.second, false);
    }
    vshop::endBatch();

    // 3. Apply any loose/non-slot parts that weren't fitted via slots (e.g. special attachments or light bars).
    std::vector<vmods::Part> now;
    int looseAdded = 0;
    if (vmods::inspect(Entity(v), &in) && vmods::parts(in, &now)) {
        std::vector<uint32_t> missing;
        for (uint32_t p : car.parts) {
            if (!p) continue;
            bool on = false;
            for (const vmods::Part& q : now) on = on || q.hash == p;
            for (const auto& kv : plan.slotChanges) on = on || kv.second == p;
            if (!on) missing.push_back(p);
        }
        if (!missing.empty()) {
            std::vector<uint64_t> defs(missing.size());
            vmods::findItems(missing.data(), int(missing.size()), defs.data());
            for (uint64_t d : defs) looseAdded += d && vmods::addPart(in, d) ? 1 : 0;
        }
    }

    // 4. Bind real Scooter Bros ownership (personal-vehicle serial, blip, and Story VM vehicle manager)
    //    so GTA VI treats the delivered car as your actual owned personal vehicle.
    if (bindOwnership && game::exists(v)) {
        scooter::Order order;
        std::vector<scooter::GarageBinding> garages;
#if defined(_WIN32) && defined(_MSC_VER)
        uint32_t phoneSerial = car.garage.serial;
        if (!phoneSerial) {
            if (const auto sit = g_phoneSerials.find(car.saveKey); sit != g_phoneSerials.end()) {
                phoneSerial = sit->second;
            }
        }
        uint32_t boundOwner = 0, boundSerial = 0;
        bool tracked = false;
        vmGarage::bindPersonalVehicle(v, car.saveKey, phoneSerial, &boundOwner, &boundSerial, &tracked,
                                      &order.trackedBefore, &garages);
        order.serial = boundSerial;
        order.owner = boundOwner;
        if (tracked) {
            util::notify(i18n::tr("%s delivered as your personal vehicle").c_str(), car.displayName.c_str());
        } else if (const char* who = boundOwner && activeLeadKey() && boundOwner != activeLeadKey()
                                         ? leadName(boundOwner) : nullptr) {
            util::notify(i18n::tr("Spawned %s (%s's personal vehicle)").c_str(), car.displayName.c_str(), who);
        } else if (game::exists(v)) {
            util::notify(i18n::tr("Spawned %s, but couldn't confirm it as your personal vehicle").c_str(),
                         car.displayName.c_str());
        }
#else
        VEHICLE::SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER(v, TRUE);
        VEHICLE::SET_VEHICLE_IS_STOLEN(v, FALSE);
        order.owner = activeLeadKey();
#endif
        // 5. The previous owned car goes, as with the app, and the new one shows itself.
        order.lead = activeLeadKey();
        static std::vector<scooter::GarageBinding> s_garages;  // the last ones read, for an order whose read fails
        if (!garages.empty()) s_garages = garages;
        replacePrevious(v, order, s_garages);
        if (g_spawnInside || game::exists(game::vehicle())) {
            revealArriving(v);  // you get in, or you're driving: no courier
        } else {
            auto c = std::make_shared<Courier>();
            c->car = v;
            c->spot = game::coords(v);
            c->heading = game::heading(v);
            c->name = car.displayName;
            c->until = util::now() + 1.5;  // the spawner watches a new car's first second and would put it back
            g_couriers.push_back(c);
            for (Arriving& a : g_arriving)
                if (a.v == v) a.start = util::now() + 20.0;  // the courier shows it
        }
    }

    util::log("owned vehicles: %s restored (saveKey %08X, kit %08X -> %08X, %zu slot ops, %d loose parts, bind=%d)",
              car.displayName.c_str(), car.saveKey, kitNow, car.kit, plan.slotChanges.size(), looseAdded,
              bindOwnership ? 1 : 0);
}

void spawnCar(const OwnedCar& car) {
    if (!car.modelKey) {
        return util::notify("Can't spawn %s: its model key wasn't found in the catalog", car.displayName.c_str());
    }
    vehicles::spawnOwned(car.modelKey, car.displayName, g_spawnInside,
                         [car](const Vehicle& v) { restoreOwned(v, car, true); });
}

void putOnCurrent(const OwnedCar& car) {
    if (!car.modelKey) {
        return util::notify("Can't apply %s: its model key wasn't found in the catalog", car.displayName.c_str());
    }
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) return util::notify("Get in a vehicle first");
    if (game::modelOf(v) != car.modelKey) {
        return util::notify("%s is another model: spawn it instead", car.displayName.c_str());
    }
    jobs::post(i18n::tr("Applying owned vehicle parts").c_str(), [v, car] { restoreOwned(v, car, false); });
}

void copyToSaved(const OwnedCar& car) {
    if (!car.modelKey) {
        return util::notify("Can't save %s: its model key wasn't found in the catalog", car.displayName.c_str());
    }
    const std::string defaultName = car.paintName.empty()
                                        ? car.displayName
                                        : util::fmt("%s (%s)", car.displayName.c_str(), car.paintName.c_str());
    ui::textInput(i18n::tr("Name it:"), defaultName, [car](const std::string& typed) {
        const std::string name = util::trim(typed).empty() ? car.displayName : util::trim(typed);
        std::vector<std::pair<uint32_t, uint32_t>> slots;
        std::unordered_map<uint32_t, size_t> slotIdx;
        for (uint32_t p : car.parts) {
            if (!p) continue;
            const uint32_t slot = vshop::slotOf(p);
            if (!slot || slot == UINT32_MAX) continue;
            const auto it = slotIdx.find(slot);
            if (it == slotIdx.end()) {
                slotIdx[slot] = slots.size();
                slots.emplace_back(slot, p);
            } else {
                slots[it->second].second = p;
            }
        }
        int savedSlot = 0;
        if (!vsaved::saveSnapshot(name, car.modelName, car.modelKey, car.kit, slots, car.parts, &savedSlot)) return;
        util::notify(i18n::tr("Saved %s in slot %d: %zu parts, 1:1").c_str(), name.c_str(), savedSlot, car.parts.size());
        ui::refresh();
    });
}

std::string describeCar(const OwnedCar& car) {
    std::string detail = car.modelName;
    if (const char* who = leadName(car.garage.owner)) {
        detail += util::fmt(" · %s's garage", who);
    }
    if (car.garage.equipped) detail += " · Active";
    if (!car.paintName.empty()) detail += " · " + car.paintName;
    if (!car.liveryName.empty()) detail += " · " + car.liveryName;
    return util::fmt(i18n::tr("%s (%zu parts, key %08X). Select to summon as your personal vehicle; Right: put on the vehicle you're in (same model).").c_str(),
                     detail.c_str(), car.parts.size(), car.saveKey);
}

std::string rowValue(const OwnedCar& car) {
    if (car.garage.equipped) return i18n::tr("Active");
    if (!car.paintName.empty()) return car.paintName;
    if (const char* who = leadName(car.garage.owner)) return who;
    return util::fmt(i18n::tr("%zu parts").c_str(), car.parts.size());
}

void buildPage(ui::Menu& m) {
    scanNow(true, true);

    m.toggle("Spawn Inside", &g_spawnInside,
             "Puts you in the driver's seat as soon as your owned vehicle spawns. Off: a Scooter Bros courier drives it up to you and leaves on a scooter.")
        .saveAs("Owned Spawn Inside");

    m.action("Refresh List",
             "Re-reads your owned vehicles from the Scooter Bros garage data (use after registering or modding a car).",
             [] {
                 scanNow(true, true);
                 if (g_status == scooter::ScanStatus::Ok) {
                     util::notify(i18n::tr("Found %zu owned vehicle(s) in Scooter Bros").c_str(), g_cars.size());
                 } else if (g_status == scooter::ScanStatus::Empty) {
                     util::notify("No owned vehicles found in Scooter Bros");
                 } else if (g_status == scooter::ScanStatus::UnsupportedBuild ||
                            g_status == scooter::ScanStatus::SignatureMismatch) {
                     util::notify("Owned Vehicles (Scooter Bros): unsupported game build");
                 } else {
                     util::notify("Owned Vehicles (Scooter Bros): garage table couldn't be read");
                 }
                 ui::refresh();
             });

    if (g_status == scooter::ScanStatus::Ok && !g_cars.empty()) {
        std::vector<std::string> names;
        names.reserve(g_cars.size());
        for (const OwnedCar& car : g_cars) names.push_back(car.displayName);
        const std::vector<std::string> labels = scooter::formatOwnedLabels(names);

        for (size_t i = 0; i < g_cars.size(); ++i) {
            const OwnedCar car = g_cars[i];
            const std::string val = rowValue(car);
            m.action(labels[i], describeCar(car), [car] { spawnCar(car); })
                .val([val] { return val; })
                .right([car] { putOnCurrent(car); }, "Put On This Vehicle");
            if (car.modelKey) {
                m.thing("owned_vehicle", util::fmt("%016llX|", (unsigned long long)car.modelKey));
            } else {
                m.na();
            }
        }

        m.link("Copy to Saved Vehicles...", g_savePage,
               "Copy any of your Scooter Bros owned vehicles into a Kerosene Saved Vehicles slot.");
    } else if (g_status == scooter::ScanStatus::UnsupportedBuild || g_status == scooter::ScanStatus::SignatureMismatch) {
        m.info("Unsupported Game Build",
               "Reading Scooter Bros owned vehicles requires GTA VI Xbox Series 1.0.2.1 (build 1794606036).");
    } else if (g_status == scooter::ScanStatus::TableUnreadable) {
        m.info("Garage Data Unavailable",
               "The game's vehicle record table isn't ready yet. Load into story mode and press Refresh List.");
    } else {
        m.info("No Owned Vehicles Found",
               "Register a vehicle at Moses's garage or Pay 'n' Spray so it appears in the Scooter Bros app, then press Refresh List.");
    }

    m.info("Owned in Scooter Bros",
           "Read directly from the game's live vehicle records & garage. Summons as your real personal vehicle (independent of Vehicle Spawner settings).",
           [] { return util::fmt("%zu", g_cars.size()); });
}

void buildSavePicker(ui::Menu& m) {
    if (g_cars.empty()) {
        m.info("No Owned Vehicles Found", "Open Owned Vehicles (Scooter Bros) and press Refresh List first.");
        return;
    }
    std::vector<std::string> names;
    names.reserve(g_cars.size());
    for (const OwnedCar& car : g_cars) names.push_back(car.displayName);
    const std::vector<std::string> labels = scooter::formatOwnedLabels(names);
    for (size_t i = 0; i < g_cars.size(); ++i) {
        const OwnedCar car = g_cars[i];
        const std::string val = rowValue(car);
        m.action(labels[i],
                 "Saves this Scooter Bros vehicle's model, kit, and parts into the next free Saved Vehicles slot.",
                 [car] { copyToSaved(car); })
            .val([val] { return val; });
        if (car.modelKey) m.thing("owned_vehicle", util::fmt("%016llX|", (unsigned long long)car.modelKey));
        else m.na();
    }
}

}  // namespace

void notePhoneCar(uint32_t saveKey, uint64_t modelKey, uint32_t serial) {
    if (saveKey && saveKey != UINT32_MAX) {
        if (modelKey && modelKey != UINT64_MAX) g_phoneModels[saveKey] = modelKey;
        if (serial && serial != UINT32_MAX) g_phoneSerials[saveKey] = serial;
    }
}

// UI fiber: a delivery's steps. The worker makes what has to be waited for.
void tickCourier(const std::shared_ptr<Courier>& c, double now, bool* done) {
    const auto to = [&](Courier::Step s, double seconds) { c->step = s; c->until = now + seconds; };
    const auto leave = [&] {
        if (game::exists(c->ped)) TASK::TASK_LEAVE_ANY_VEHICLE(c->ped, 0, 0);
        to(Courier::GettingOut, 6.0);
    };
    switch (c->step) {
        case Courier::Waiting:
            if (now < c->until) return;
            to(Courier::Starting, 30.0);
            if (!jobs::post("Scooter Bros delivery", [c] {
                    const bool ok = startCourier(*c);
                    if (!ok) util::log("owned vehicles: courier: no road, driver or room here: the car is next to you");
                    revealArriving(c->car);
                    c->step = ok ? Courier::Driving : Courier::Riding;
                    c->until = util::now() + (ok ? 28.0 : 0.0);
                })) {
                revealArriving(c->car);
                *done = true;
            }
            return;
        case Courier::Starting:
        case Courier::Mounting:
            return;  // the worker moves it on
        case Courier::Driving: {
            if (!game::exists(c->car)) return to(Courier::Riding, 0);
            const Vector3 at = game::coords(c->car);
            const bool here = std::min(flat(at, c->spot), flat(at, game::coords(game::me()))) < 8.f;
            const bool lost = now >= c->until || !game::exists(c->ped) || ENTITY::IS_ENTITY_DEAD(c->ped) ||
                              VEHICLE::GET_PED_IN_VEHICLE_SEAT(c->car, -1) != c->ped;
            if (!here && !lost) return;
            if (!here && game::vehicle() != c->car) placeCar(c->car, c->spot, c->heading);
            if (game::vehicle() != c->car) VEHICLE::SET_VEHICLE_FORWARD_SPEED(c->car, 0.f, FALSE);
            util::log("owned vehicles: courier: %s", here ? "arrived" : "didn't get through: the car is put next to you");
            return leave();
        }
        case Courier::GettingOut:
            if (now < c->until && game::exists(c->ped) && PED::IS_PED_IN_ANY_VEHICLE(c->ped, FALSE, FALSE, FALSE)) return;
            to(Courier::Mounting, 0);
            if (!jobs::post("Scooter Bros delivery", [c] {
                    const bool ok = startScooter(*c);
                    if (!ok) util::log("owned vehicles: courier: no scooter: they just go");
                    c->step = Courier::Riding;
                    c->until = util::now() + (ok ? 25.0 : 1.0);
                }))
                to(Courier::Riding, 1.0);
            return;
        case Courier::Riding:
            if (now < c->until && game::exists(c->ped) && flat(game::coords(c->ped), game::coords(game::me())) < 90.f) return;
            if (game::exists(c->ped)) game::deleteEntity(c->ped);
            if (game::exists(c->scooter) && game::vehicle() != c->scooter) game::deleteEntity(c->scooter);
            *done = true;
            return;
    }
}

// UI fiber, every frame (vehicles::tick): the previous owned car fades out and goes, the new one fades in.
void tick(double now) {
    for (size_t i = 0; i < g_couriers.size();) {
        const std::shared_ptr<Courier> c = g_couriers[i];
        bool done = false;
        tickCourier(c, now, &done);
        if (done) g_couriers.erase(g_couriers.begin() + long(i));
        else ++i;
    }
    for (size_t i = 0; i < g_arriving.size();) {
        const Arriving a = g_arriving[i];
        bool done = !game::exists(a.v);
        if (!done && now >= a.start) {
            done = now >= a.start + kFade;
            if (done) ENTITY::RESET_ENTITY_ALPHA(a.v);
            else ENTITY::SET_ENTITY_ALPHA(a.v, scooter::fadeAlpha(now - a.start, kFade, true), FALSE);
        }
        if (done) g_arriving.erase(g_arriving.begin() + long(i));
        else ++i;
    }
    for (size_t i = 0; i < g_leaving.size();) {
        Leaving& l = g_leaving[i];
        bool done = !game::exists(l.v);
        if (!done && (occupied(l.v) || missionCar(l.v))) {  // never from under anyone, nor from a mission
            if (l.start >= 0) ENTITY::RESET_ENTITY_ALPHA(l.v);
            l.start = -1;
        } else if (!done) {
            if (l.start < 0) l.start = now;
            if (now < l.start + kFade) {
                ENTITY::SET_ENTITY_ALPHA(l.v, scooter::fadeAlpha(now - l.start, kFade, false), FALSE);
            } else {
                // A car another script owns can shrug off a delete for some frames: try until it's gone.
                if (!l.giveUp) l.giveUp = now + 5.0;
                Vehicle gone = l.v;
                done = game::deleteEntity(gone);
                if (!done && now >= l.giveUp) {
                    ENTITY::RESET_ENTITY_ALPHA(l.v);
                    util::log("owned vehicles: the previous car couldn't be removed");
                    done = true;
                }
            }
        }
        if (done) g_leaving.erase(g_leaving.begin() + long(i));
        else ++i;
    }
}

std::string countText() {
    ensureFresh();
    return g_cars.empty() ? std::string() : util::fmt("%zu", g_cars.size());
}

void setSimRecords(const std::vector<scooter::OwnedRecord>& records) {
    g_simActive = true;
    g_simRecords = records;
    g_simStatus = records.empty() ? scooter::ScanStatus::Empty : scooter::ScanStatus::Ok;
    g_scannedAt = -1e9;
}

void clearSimRecords() {
    g_simActive = false;
    g_simRecords.clear();
    g_simStatus = scooter::ScanStatus::Empty;
    g_scannedAt = -1e9;
}

int buildMenu() {
    if (g_page >= 0) return g_page;
    g_page = ui::create("Owned Vehicles (Scooter Bros)", "vehicle_owned");
    g_savePage = ui::create("Copy to Saved Vehicles...", "vehicle_owned");
    ui::get(g_page).remember = false;
    ui::get(g_savePage).remember = false;
    ui::get(g_page).rebuild = buildPage;
    ui::get(g_savePage).rebuild = buildSavePicker;
    return g_page;
}

}  // namespace vowned
