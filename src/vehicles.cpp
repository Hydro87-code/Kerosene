// Kerosene - Vehicle spawner and vehicle options.
//
// Spawning goes through ViceHook's spawnVehicle (the game's async creation task, pinned until it
// completes: tried in game 2026-12-01). Model keys are 64-bit, built from model names
// (util::modelKey), and the list only shows models the game accepts (models::validateSome).
//
// Translations (0.10.0): vehicle, version and category names in the selected language, by xuanwoa (github.com/xuanwoa,
// pull request #15).
#include "kerosene.h"
#include "drivetrain.h"
#include "surface_grip.h"
#include "hit_watch.h"
#include "plane_boost.h"
#include "search_text.h"
#include "handling_tune.h"
#include "vehvariants.h"
#include "ghost_pick.h"
#include "standout_sets.h"
#include "vhx.h"

#include <map>
#include <set>

namespace nativeWardrobe { void modShopHere(); }  // here_modshop.cpp
namespace personalVehicle { void replace(); }
namespace vehicles {
namespace {
// ---- spawner state ----
bool g_spawnInside = true, g_despawnPrev = true, g_showRejected = false;
enum Place { kBeside, kRoad, kAtPreview };  // Kerosene's own clearance search, the game's road nodes, where the preview is
int g_place = kBeside;
int g_limit = 20;       // Despawn Previous off: the most spawned vehicles kept (the oldest goes first)
Vehicle g_last;
std::vector<Vehicle> g_spawned;  // what this spawner made that may still exist, oldest first
int g_catMenu = -1, g_searchMenu = -1, g_versionsMenu = -1;
constexpr int kAnySet = -2;
std::string g_standoutClass;    // Standout Vehicles > Class: empty for all
int g_standoutSet = kAnySet;    // its Category: one of standout::kSets, -1 for in none
uint64_t g_versionsKey = 0;  // the model the Versions page lists
int g_cat = 0;
std::string g_lastName;
double g_nextPrune = 0;

// Spawn requests wait here for the worker. One job takes them all, in order; with Despawn Previous on only the
// newest is kept, so a second click while the first car is still coming makes one car, not two.
struct Spot { Vector3 pos; float heading = 0.f; float ground = 0.f; bool level = false; };
struct Request {
    uint64_t key;
    std::string label;
    std::string setup;                           // vehicles.txt's 4th column (vpresets)
    std::function<void(const Vehicle&)> then;    // run on the new vehicle after its version (Saved Vehicles, 0.11.1)
    Spot spot{};              // Placement > At the Preview: where it was when you picked the row
    bool hasSpot = false;
};

// Versions (0.9.2): the preset Kerosene put on each car it made or changed, so capturing it keeps it.
struct Version { Vehicle v; uint32_t preset; };
std::vector<Version> g_versions;
std::map<uint64_t, int> g_presetTurn;  // model key ^ row name -> the next of the row's presets
std::string g_versionText;           // the Vehicle rows' value
uint32_t presetOf(const Vehicle& v) {
    for (const Version& x : g_versions) if (x.v == v) return x.preset;
    return 0;
}
void rememberPreset(const Vehicle& v, uint32_t preset) {
    g_versions.erase(std::remove_if(g_versions.begin(), g_versions.end(), [&](const Version& x) { return x.v == v || !game::exists(x.v); }),
                     g_versions.end());
    if (preset) g_versions.push_back({v, preset});
}

std::vector<Request> g_requests;
bool g_spawnJob = false;

// ---- options state ----
bool g_god = false, g_autoRepair = false, g_alwaysClean = false;
int g_power = 0;       // index into kPower
int g_topSpeed = 0;    // percent added (MODIFY_VEHICLE_TOP_SPEED)
double g_nextSlow = 0;
const float kPower[] = {1.0f, 1.5f, 2.0f, 3.0f, 5.0f, 10.0f, 25.0f, 50.0f};
const char* const kPowerNames[] = {"x1 (stock)", "x1.5", "x2", "x3", "x5", "x10", "x25", "x50"};

// 0.15.0 (#404, #353): a plane, for its boosts: the game's Planes, and the one jet filed under Military (its
// vehicleinfo has the game's plane tag; the Cargobob and Valkyrie beside it are helicopters).
bool planeModel(uint64_t key) {
    static uint64_t s_key = 0;
    static bool s_plane = false;
    if (key == s_key) return s_plane;
    s_key = key;
    const models::Model* m = models::find(models::VEHICLES, key);
    s_plane = m && (m->category == "Planes" || m->name == "lazer");
    return s_plane;
}
// The plane's brake and throttle, 0 to 1: the pad's triggers, S and W, and the game's own controls for them (any other pad
// or key the layer turns into them).
void planePedals(float* brake, float* throttle) {
    util::Pad pad{};
    if (util::padFollow(&pad)) {
        *brake = pad.leftTrigger / 255.f;
        *throttle = pad.rightTrigger / 255.f;
    }
    if (!ui::textInputActive()) {
        if (ui::keyDown('S')) *brake = 1.f;
        if (ui::keyDown('W')) *throttle = 1.f;
    }
    static const Hash kDown = util::joaat("INPUT_VEH_PLANE_THROTTLE_DOWN"), kUp = util::joaat("INPUT_VEH_PLANE_THROTTLE_UP");
    *brake = std::max(*brake, PAD::GET_CONTROL_UNBOUND_NORMAL(0, kDown));  // (a NaN keeps the first)
    *throttle = std::max(*throttle, PAD::GET_CONTROL_UNBOUND_NORMAL(0, kUp));
}

// Only clear the two overrides we actually applied to this vehicle. Handle
// changes made by profiles and bindings just like changing the menu rows.
struct PerformanceOverrides {
    Vehicle vehicle{};
    bool power = false;
    int speed = 0;
    planeboost::Hold hold;  // 0.15.0 (#404, #353): off in a plane from the brake until the throttle

    void clear() {
        if ((power || speed) && game::exists(vehicle)) {
            if (power) VEHICLE::SET_VEHICLE_CHEAT_POWER_INCREASE(vehicle, 0.f);
            if (speed) VEHICLE::MODIFY_VEHICLE_TOP_SPEED(vehicle, 0.f);
        }
        *this = {};
    }

    void update(const Vehicle& v) {
        if (vehicle != v) clear();
        if (!v.valid()) return;
        vehicle = v;
        const bool allowed = (g_power <= 0 && g_topSpeed <= 0) || planeMay(v);
        // The game adds the cheat value to 1. Stock means no addition.
        const bool active = allowed && g_power > 0 && g_power < int(std::size(kPower));
        if (active || power)
            VEHICLE::SET_VEHICLE_CHEAT_POWER_INCREASE(v, active ? kPower[g_power] - 1.f : 0.f);
        power = active;
        const int requested = allowed ? std::clamp(g_topSpeed, 0, 100) : 0;
        if (speed != requested) {
            VEHICLE::MODIFY_VEHICLE_TOP_SPEED(v, float(requested));
            speed = requested;
        }
    }

    bool planeMay(const Vehicle& v) {
        const bool plane = planeModel(game::modelOf(v));
        float brake = 0.f, throttle = 0.f;
        if (plane) planePedals(&brake, &throttle);
        const bool was = !hold.off, may = hold.frame(plane, brake, throttle);
        static int s_said = 0;
        if (plane && was != may && s_said < 20) {
            ++s_said;
            util::log("performance: plane at %.0f m/s: %s%s", ENTITY::GET_ENTITY_SPEED(v),
                      may ? "throttle: Engine Power and Top Speed Boost back on" : "brake: Engine Power and Top Speed Boost off until the throttle",
                      s_said == 20 ? " (not logged again)" : "");
        }
        return may;
    }
};
PerformanceOverrides performance;

std::string g_plate;   // My License Plate (0.15.0)
int g_brake = 0;       // Brake Power (0.11.1): index into kBrakeNames
const char* const kBrakeNames[] = {"Stock", "2x", "3x", "5x", "10x", "Instant"};
constexpr float kBrakeMult[] = {1.f, 2.f, 3.f, 5.f, 10.f, 0.f};
int g_brakeMs = -1;    // the game timer at the last Brake Power frame
int g_gripMs = -1;     // the game timer at the last Grip frame (-1: none yet)
float g_vjumpHeight = 3.0f;  // Vehicle Jump (0.11.0), metres

bool shown(const models::Model& m) { return m.state >= 0 || g_showRejected; }

// Grip above 100% (Handling Tuner since 0.15.0, its own row since 0.11.0; from Gamen0ut's pull request #71). This build has no per-vehicle grip, downforce or
// gravity amount (only SET_VEHICLE_GRAVITY on / off and the world's SET_GRAVITY_LEVEL), so Kerosene adds a downforce:
// each frame the car you drive is on the ground, it's pushed along its own down axis (into the road, on a slope or a
// banked turn too) by (Grip - 1) x g of extra speed per second, like heavier gravity. It builds with speed (full from
// 20 m/s, about 72 km/h) as a car's aero does, so a standing car doesn't sink into its suspension.
// APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS, an impulse relative to the mass (#71: one of 3 on a standing Gauntlet gave it
// 2.0 m/s at once, 2026-12-10), so the same Grip feels the same on a bike and a truck. Nothing is pushed:
// - in the air (jumps fall as usual), in water, or tipped past about 70 degrees (upside down its own "down" is up:
//   it would lift the car off its roof);
// - while the game's own clock stands (GET_GAME_TIMER; in GTA V it stops in the pause menu): #71 used the wall clock,
//   so pushes could pile up on a paused car and land all at once; a jump of over 0.25 s (a load) pushes nothing;
// - unless you're the driver, and not in Noclip or a teleport;
// - on boats, aircraft and trains / trailers (a plane held to the runway can't take off): roadVehicle().
constexpr float kGripFull = 20.f;      // m/s: the downforce is full from this speed
constexpr float kGripMinSpeed = 1.f;   // m/s: slower, nothing (k^2 is under 0.3% there anyway)
constexpr float kGripUpright = 0.35f;  // GET_ENTITY_UPRIGHT_VALUE below this (about 70 degrees over): nothing
// A vehicle that drives on the ground: not a boat, an aircraft or a train / trailer (Grip and Vehicle Jump leave those
// alone). By the game's own categories, and by name for the aircraft filed under Military and Police & Emergency, which #71 and #72
// let through (the Lazer jet held to the runway or hopping): Cargobob, Crake, Lazer, Police Maverick, Valkyrie; Buzzard
// and Maverick are also listed as Police & Emergency. A model not in vehicles.txt counts unless the game says it's a boat.
bool roadVehicle(uint64_t key) {
    static uint64_t s_key = 0;
    static bool s_ok = false;
    if (key == s_key) return s_ok;
    s_key = key;
    const models::Model* m = models::find(models::VEHICLES, key);
    const std::string c = m ? m->category : std::string(), name = m ? m->name : std::string();
    // Aircraft and a boat in the mixed categories (and two helicopters also listed as Police & Emergency).
    static const char* const kNotCars[] = {"buzzard", "cargobob", "crake", "lazer", "maverick", "polmav", "valkyrie", "coastguard"};
    bool named = false;
    for (const char* a : kNotCars) named = named || name == a;
    const bool boat = game::modelIsBoat(key) || c == "Boats";
    s_ok = key && !boat && !named && c != "Helicopters" && c != "Planes" && c != "Trailers & Trains";
    util::log("vehicle %s (%s): %s", m ? m->name.c_str() : util::fmt("0x%016llX", (unsigned long long)key).c_str(),
              c.empty() ? "not in the list" : c.c_str(), s_ok ? "a road vehicle" : "a boat, aircraft or trailer: no Grip or Vehicle Jump");
    return s_ok;
}
void downforce(const Vehicle& v) {
    const float grip = std::min(5.f, vtuner::grip(v));
    if (grip <= 1.01f) { g_gripMs = -1; return; }
    const int ms = MISC::GET_GAME_TIMER();
    const int step = g_gripMs < 0 ? 0 : ms - g_gripMs;
    g_gripMs = ms;
    if (step <= 0 || step > 250) return;  // paused (the timer stood), or the first frame after a pause / load
    const Ped me = game::me();
    if (VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) != me || noclip::active() || teleport::busy()) return;
    const float k = std::min(1.f, ENTITY::GET_ENTITY_SPEED(v) / kGripFull);
    if (k * kGripFull < kGripMinSpeed) return;
    if (ENTITY::IS_ENTITY_IN_AIR(v) || ENTITY::GET_ENTITY_UPRIGHT_VALUE(v) < kGripUpright || ENTITY::IS_ENTITY_IN_WATER(v)) return;
    if (!roadVehicle(game::modelOf(v))) return;
    const float dt = std::min(0.1f, float(step) / 1000.f);
    const float dv = (grip - 1.f) * 9.81f * k * k * dt;
    ENTITY::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(v, 1, game::vec(0.f, 0.f, -dv), FALSE, TRUE, TRUE, FALSE);
}

// Brake Power (0.11.1, Vehicle > Performance). No native sets a vehicle's brake force in this build, so while you brake
// Kerosene takes away (Power - 1) x 8 m/s of speed per second more, on top of the car's own brakes (about 8 m/s per second
// from speed on a car); Instant stops it dead. Braking = the pad's left trigger past a quarter, or S, while the car rolls
// forward faster than 1 m/s: at a standstill or rolling back the same input reverses, and that's left alone. The
// driver only, on the ground, not in water, Noclip or a teleport, not while a text box takes the keys, and
// not on boats, aircraft or trailers (roadVehicle). Only the ground speed changes: a car braking downhill still falls.
constexpr float kStockBrake = 8.f;  // m/s per second, a car's own brakes near full speed
void brakes(const Vehicle& v) {
    if (!g_brake) { g_brakeMs = -1; return; }
    const int ms = MISC::GET_GAME_TIMER();
    const int step = g_brakeMs < 0 ? 0 : ms - g_brakeMs;
    g_brakeMs = ms;
    if (step <= 0 || step > 250) return;  // paused, or the first frame after a pause / load
    if (ui::textInputActive()) return;  // a text box has the keys (the menu leaves W and S to the driver: 0.10.2)
    if (VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) != game::me() || noclip::active() || teleport::busy()) return;
    util::Pad pad{};
    const bool braking = (util::padFollow(&pad) && pad.leftTrigger > 64) || ui::keyDown('S');  // 0.14.5 (#341): pad_input=0 too
    if (!braking) return;
    if (ENTITY::IS_ENTITY_IN_AIR(v) || ENTITY::IS_ENTITY_IN_WATER(v) || !roadVehicle(game::modelOf(v))) return;
    const Vector3 vel = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, v, FALSE);  // GET_ENTITY_SPEED_VECTOR, world space
    const Vector3 fwd = ENTITY::GET_ENTITY_FORWARD_VECTOR(v);
    const float ahead = vel.x * fwd.x + vel.y * fwd.y;
    const float ground = std::sqrt(vel.x * vel.x + vel.y * vel.y);
    if (ahead < 1.f || ground < 1.f) return;
    float keep = 0.f;  // Instant: no ground speed left
    if (kBrakeMult[g_brake] > 0.f) {
        const float dv = (kBrakeMult[g_brake] - 1.f) * kStockBrake * std::min(0.1f, float(step) / 1000.f);
        keep = std::max(0.f, ground - dv) / ground;
    }
    ENTITY::SET_ENTITY_VELOCITY(v, game::vec(vel.x * keep, vel.y * keep, vel.z));
}

// Auto Repair (issue #130): repairing an undamaged car every half second put a rotated turret back to the front and
// undid what a preset had fitted to it. Now it repairs only a car with damage: engine, body or tank below full, or a
// tyre burst.
// 0.12.1 (issue #186 by TimxSan): a car standing still against a kerb or a step keeps losing a sliver of body health
// where it touches, so it was "damaged" again half a second after every repair, and each repair resets the car (the
// driver's hand and phone jumped twice a second). A scrape like that (every health at least 97.5%, no tyre burst) on a car
// that isn't moving waits until it moves or the damage grows; real damage is still fixed at once.
// 0.14.1 (Maksim1235678901's pull request #256; issues #245, #266): the health getters read 0 to 1 in this build (1.0 at
// full health, as Super Punch's punch_rules.h found too), so comparing them with 999 and 975 made every car "damaged",
// and Auto Repair fixed healthy cars twice a second: the driver twitched, the hand and phone flickered, a rotated turret
// went back to the front. The thresholds are the same fractions of full health.
bool damaged(const Vehicle& v) {
    // The health getters report 1.0 at full health, even after repair() writes 1000.
    const float worst = std::min({VEHICLE::GET_VEHICLE_ENGINE_HEALTH(v), VEHICLE::GET_VEHICLE_BODY_HEALTH(v),
                                  VEHICLE::GET_VEHICLE_PETROL_TANK_HEALTH(v)});
    for (int t = 0; t < 8; ++t)
        if (VEHICLE::IS_VEHICLE_TYRE_BURST(v, t, FALSE)) return true;
    if (!(worst < 0.999f)) return false;
    return worst < 0.975f || ENTITY::GET_ENTITY_SPEED(v) > 1.f;
}

// Vehicle Jump (0.11.0, Vehicle > Vehicle Jump and its hotkey; from Gamen0ut's pull request #72). The vehicle you drive hops
// straight up, keeping its speed: a kick of sqrt(2 g h) m/s, h the height asked, in world up (a car on a slope still
// goes up), as an impulse relative to the mass, so the height is the same on a bike and a truck.
// Changes from #72:
// - the game doesn't take all of a kick from a car on its springs (#71/#72's own reading: 3 on a standing Gauntlet gave
//   2.0 m/s), so a 3 m jump would have been about 1.3 m. For a quarter second after the kick Kerosene reads the climb
//   and adds what's missing from a clean jump (the kick less g t), from the moment the kick shows (a frame late) and at
//   most half a kick more, so a stuck or blocked car can't be fired off; the log says how high it went;
// - its own key, with no automatic key (#72's F3 under larp is larp's clean recording key since 0.10.2, and larp has no
//   F key left): binding it is what switches it on, as for Auto Drive's key, so #72's on/off row is gone;
// - the driver only (#72 hopped the car you sat in as a passenger), not in Noclip, a teleport or water, and not on the
//   aircraft filed under Military and Police & Emergency (roadVehicle);
// - why it didn't jump is said (from the menu, or for the key when it isn't the air or the one-second wait).
struct VJump {
    bool on = false, rose = false;
    Vehicle v;
    double t0 = 0, next = 0;
    float want = 0, height = 0, z0 = 0, top = 0, added = 0;
    int frames = 0;
};
VJump g_vj;
constexpr float kG = 9.81f;
constexpr double kVJumpCooldown = 1.0;  // s between two jumps
constexpr double kVJumpTopUp = 0.25;    // s after the kick: the climb is topped up
constexpr double kVJumpTrack = 6.0;     // s: the jump is followed at most this long (for the log)
enum class VJumpNo { Ok, Wait, Air, Other };
VJumpNo vehicleJump(double now, std::string* why) {
    const Vehicle v = game::vehicle();
    auto no = [&](const char* text) { if (why) *why = i18n::tr(text); return VJumpNo::Other; };
    if (!v.valid()) return no("Vehicle Jump: get in a vehicle first");
    if (VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) != game::me()) return no("Vehicle Jump: only the driver can jump it");
    if (noclip::active() || teleport::busy()) return no("Vehicle Jump: not in Noclip or during a teleport");
    if (!roadVehicle(game::modelOf(v))) return no("Vehicle Jump: not on boats, aircraft or trailers");
    if (now < g_vj.next) return VJumpNo::Wait;
    if (ENTITY::IS_ENTITY_IN_AIR(v)) return VJumpNo::Air;
    if (ENTITY::IS_ENTITY_IN_WATER(v)) return no("Vehicle Jump: not in water");
    VJump j;
    j.on = true;
    j.v = v;
    j.t0 = now;
    j.next = now + kVJumpCooldown;
    j.height = std::max(1.f, std::min(10.f, g_vjumpHeight));
    j.want = std::sqrt(2.f * kG * j.height);
    j.z0 = game::coords(v).z;
    g_vj = j;
    ENTITY::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(v, 1, game::vec(0.f, 0.f, j.want), FALSE, FALSE, TRUE, FALSE);
    return VJumpNo::Ok;
}
void vjumpEnd(const char* how) {
    VJump& j = g_vj;
    if (!j.on) return;
    j.on = false;
    util::log("vjump: %.1f m asked, rose %.1f m (kick %.2f m/s, %.2f m/s added after it; %s)", j.height, j.top, j.want,
              j.added, how);
}
void vjumpTick(double now) {
    VJump& j = g_vj;
    if (!j.on) return;
    if (!game::exists(j.v) || game::vehicle() != j.v) return vjumpEnd("you left the vehicle");
    if (noclip::active() || teleport::busy()) return vjumpEnd("Noclip or a teleport took over");
    const double t = now - j.t0;
    ++j.frames;
    const Vector3 vel = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, j.v, FALSE);  // GET_ENTITY_SPEED_VECTOR, world space
    j.top = std::max(j.top, game::coords(j.v).z - j.z0);
    if (vel.z > 0.2f * j.want) j.rose = true;  // the kick shows
    if (t <= kVJumpTopUp && j.rose) {
        const float missing = (j.want - kG * float(t)) - vel.z;
        const float room = 0.5f * j.want - j.added;
        if (missing > 0.25f && room > 0.f) {
            const float add = std::min(missing, room);
            ENTITY::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(j.v, 1, game::vec(0.f, 0.f, add), FALSE, FALSE, TRUE, FALSE);
            j.added += add;
        }
    }
    if (t > kVJumpTopUp && (!j.rose || vel.z < 0.f)) return vjumpEnd(j.rose ? "at the top" : "it didn't leave the ground");
    if (t > kVJumpTrack) vjumpEnd("still going up after 6 s");
}

std::string modelDesc(const models::Model& m) {
    const char* st = m.state > 0 ? "accepted by the game" : m.state < 0 ? "REJECTED by this game build" : "not checked yet";
    const std::string category = i18n::name("category", m.category, m.category);
    const std::string status = i18n::tr(st);
    return util::fmt("%s  |  model \"%s\", key 0x%016llX, %s.", category.c_str(), m.name.c_str(),
                     (unsigned long long)m.key, status.c_str());
}

// ---- where a new vehicle goes ----------------------------------------------------------------------------------
// Issue #8 and the 0.9.1 test after it. Three things made spawned cars fight, fall through the ground or blow up:
//  * the new car was made 5 m ahead of *you*: sitting in your last car, that's inside its bonnet;
//  * the old car was meant to go first, but getting you out of it takes the game more than a frame, so it was still
//    there when the new one was made in its place (the first 0.9.1 test: "above it, then under it, then gone");
//  * the car you sit in kept rolling while the game made the new one, into the new one's spot.
// So: every spot is checked against the footprints (the game's model dimensions) of everything still there, right
// before the vehicle is made; the car you're in is held still meanwhile and only deleted once you're in the new one;
// the height comes from the model's own size and the ground there; and a vehicle that sinks through the ground in its
// first half second is put back.
constexpr uint64_t kGetModelDimensions = 0x2FAB58182347222Aull;
constexpr float kGap = 1.2f;  // clear space kept between two vehicles' boxes

struct Footprint {
    float halfLen = 2.6f, halfWid = 1.15f, bottom = 1.0f;
    Vector3 lo{-1.15f, -2.6f, -1.f}, hi{1.15f, 2.6f, 1.5f};
};
struct Box { float x, y, z, heading, halfLen, halfWid; };

// GET_MODEL_DIMENSIONS (corroborated in the NativeDB, not verified): two vectors, read into 32-byte buffers so either
// vector layout fits. Anything implausible keeps the defaults (a typical car, its origin 1 m above its wheels' base:
// spawned a little high rather than in the ground). Cached per model.
Footprint footprint(uint64_t key) {
    static std::vector<std::pair<uint64_t, Footprint>> cache;
    static int reported = 0;
    for (const auto& c : cache)
        if (c.first == key) return c.second;
    Footprint f;
    alignas(16) float mn[8] = {}, mx[8] = {};
    if (key && game::nativeOk(kGetModelDimensions))
        vh::invoke<void>(kGetModelDimensions, key, reinterpret_cast<Any>(mn), reinterpret_cast<Any>(mx));
    const float w = mx[0] - mn[0], l = mx[1] - mn[1], h = mx[2] - mn[2];
    // (the big planes' and ships' sizes too: as a typical car, one came up on top of you)
    constexpr float kWide = 120.f, kLong = 160.f, kHigh = 70.f, kDeep = -40.f;
    const bool ok = std::isfinite(w) && std::isfinite(l) && std::isfinite(h) && w > 0.3f && w < kWide && l > 0.5f && l < kLong &&
                    h > 0.3f && h < kHigh && mn[2] < 0.f && mn[2] > kDeep;
    if (ok) {
        f.halfWid = std::max(std::fabs(mn[0]), std::fabs(mx[0]));
        f.halfLen = std::max(std::fabs(mn[1]), std::fabs(mx[1]));
        f.bottom = -mn[2];
        f.lo = game::vec(mn[0], mn[1], mn[2]);
        f.hi = game::vec(mx[0], mx[1], mx[2]);
    }
    if (reported < 3) {  // enough to see in ViceHook.log whether the game answers
        ++reported;
        util::log("spawn: model 0x%016llX is %.1f x %.1f m, origin %.2f m above its base (%s)", (unsigned long long)key,
                  f.halfLen * 2, f.halfWid * 2, f.bottom, ok ? "the game's dimensions" : "no dimensions from the game: a typical car's");
    }
    if (cache.size() < 256) cache.emplace_back(key, f);
    return f;
}

Box boxOf(const Vehicle& v) {
    const Vector3 p = game::coords(v);
    const Footprint f = footprint(game::modelOf(v));
    return Box{p.x, p.y, p.z, game::heading(v), f.halfLen, f.halfWid};
}

// Two boxes on the ground plane (separating axes), `gap` metres apart at least; boxes on another level don't touch.
bool overlap(const Box& a, const Box& b, float gap) {
    if (std::fabs(a.z - b.z) > 3.5f) return false;
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float reach = std::hypot(a.halfLen, a.halfWid) + std::hypot(b.halfLen, b.halfWid) + gap;
    if (dx * dx + dy * dy > reach * reach) return false;
    const float axes[4][2] = {{-std::sin(a.heading), std::cos(a.heading)}, {std::cos(a.heading), std::sin(a.heading)},
                              {-std::sin(b.heading), std::cos(b.heading)}, {std::cos(b.heading), std::sin(b.heading)}};
    auto radius = [](const Box& o, const float* u) {
        const float fx = -std::sin(o.heading), fy = std::cos(o.heading);
        return o.halfLen * std::fabs(fx * u[0] + fy * u[1]) + o.halfWid * std::fabs(fy * u[0] - fx * u[1]);
    };
    for (const auto& u : axes)
        if (std::fabs(dx * u[0] + dy * u[1]) > radius(a, u) + radius(b, u) + gap) return false;
    return true;
}

bool ours(const Vehicle& v) {
    if (!v.valid()) return false;
    for (const Vehicle& o : g_spawned)
        if (o == v) return true;
    return false;
}

void prune() {
    g_spawned.erase(std::remove_if(g_spawned.begin(), g_spawned.end(), [](const Vehicle& v) { return !game::exists(v); }),
                    g_spawned.end());
    if (!game::exists(g_last)) g_last = Vehicle{};
}

// Everything a new vehicle must keep clear of, as it is right now: the vehicles around you (traffic, parked cars,
// the one you're in, every one this spawner made that still exists) and you.
Vehicle g_ghost;           // the vehicle preview: see-through, nothing touches it (ghostTick)
ghost_pick::Picker g_ghostPick;
uint64_t g_ghostSkip = 0;  // the row just spawned: no preview of it on top of the real one
std::vector<Box> obstacles() {
    std::vector<Vehicle> vs = game::nearbyVehicles(60.f, 64);
    Vehicle mine = game::vehicle();
    if (mine.valid()) vs.push_back(mine);
    for (const Vehicle& v : g_spawned) vs.push_back(v);
    std::vector<Box> out;
    for (size_t i = 0; i < vs.size(); ++i) {
        bool dup = false;
        for (size_t j = 0; j < i && !dup; ++j) dup = vs[j] == vs[i];
        if (dup || !game::exists(vs[i]) || vs[i] == g_ghost) continue;
        out.push_back(boxOf(vs[i]));
    }
    Ped me = game::me();
    if (!mine.valid() && game::exists(me)) {
        const Vector3 p = game::coords(me);
        out.push_back(Box{p.x, p.y, p.z, 0.f, 0.6f, 0.6f});
    }
    return out;
}

bool clear(const Box& b, const std::vector<Box>& obs) {
    for (const Box& o : obs)
        if (overlap(b, o, kGap)) return false;
    return true;
}

// The game's road nodes (EXP: GET_CLOSEST_VEHICLE_NODE_WITH_HEADING is corroborated, not verified). Slots along the
// nearest roads ahead of you, nose to tail, facing the way the road runs (z: the road). Empty when the game gives
// nothing sensible.
constexpr uint64_t kClosestNode = 0x34DBCCABDC3002B3ull;
std::vector<Spot> roadSlots(const Vector3& from, float heading, const Footprint& fp) {
    std::vector<Spot> out;
    if (!game::nativeOk(kClosestNode)) return out;
    std::vector<Spot> nodes;
    const float fx = -std::sin(heading), fy = std::cos(heading);
    for (float ahead : {8.f, 18.f, 0.f, 30.f}) {
        alignas(16) float pos[8] = {};
        alignas(16) float hdg[4] = {};
        const Vector3 probe = game::vec(from.x + fx * ahead, from.y + fy * ahead, from.z);
        if (!PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(probe, reinterpret_cast<Any>(pos), reinterpret_cast<Any>(hdg), 1, 3.0f, FALSE))
            continue;
        float h = hdg[0];
        if (!std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2]) || !std::isfinite(h)) continue;
        if (std::fabs(h) > 6.3f) h *= 0.0174533f;  // degrees, as in GTA V
        const float d = std::hypot(pos[0] - from.x, pos[1] - from.y);
        if (d > 55.f || std::fabs(pos[2] - from.z) > 8.f) continue;
        bool dup = false;
        for (const Spot& n : nodes) dup = dup || std::hypot(n.pos.x - pos[0], n.pos.y - pos[1]) < 3.f;
        if (!dup) nodes.push_back(Spot{game::vec(pos[0], pos[1], pos[2]), h, pos[2], true});
    }
    std::stable_sort(nodes.begin(), nodes.end(), [&](const Spot& a, const Spot& b) {  // the closest road first
        return std::hypot(a.pos.x - from.x, a.pos.y - from.y) < std::hypot(b.pos.x - from.x, b.pos.y - from.y);
    });
    const float step = fp.halfLen * 2.f + kGap + 0.5f;
    for (const Spot& n : nodes) {
        const float rx = -std::sin(n.heading), ry = std::cos(n.heading);
        for (int k : {0, 1, -1, 2, -2, 3, -3}) {
            const float x = n.pos.x + rx * step * k, y = n.pos.y + ry * step * k;
            float gz = n.ground;
            const bool level = game::groundZ(game::vec(x, y, 0.f), &gz) && std::fabs(gz - n.ground) < 2.f;
            out.push_back(Spot{game::vec(x, y, (level ? gz : n.ground) + fp.bottom + 0.35f), n.heading, level ? gz : n.ground, true});
        }
    }
    return out;
}

// A clear spot near you for a vehicle of footprint `fp`. Beside You: a row just past your front, then beside you,
// then further rows ahead and behind, side by side like a car park, all facing your way (`sideFirst`: beside you
// before ahead of you, for when you're moving). On the Road: the road slots first (`road`: not for a boat). Its height: the ground there plus
// the model's own base height, when that ground is on your level. False when nothing nearby is clear: a crowded spot
// makes nothing rather than an overlap.
bool findSpot(const Footprint& fp, bool sideFirst, Spot* out, bool road = true) {
    Ped me = game::me();
    if (!game::exists(me)) return false;
    const Vehicle mine = game::vehicle();
    const Entity ref = mine.valid() ? mine : me;
    const Vector3 rp = game::coords(ref);
    const float rh = game::heading(ref);
    const Footprint rf = mine.valid() ? footprint(game::modelOf(mine)) : Footprint{0.5f, 0.5f, 1.0f};
    const std::vector<Box> obs = obstacles();

    // The ground under you: the probe answers the highest surface (a bridge above you counts), so only one that's
    // just under you is believed; else your own height says where it is.
    float baseZ = rp.z - rf.bottom;
    { float gz; if (game::groundZ(rp, &gz) && gz <= rp.z + 0.5f && gz > rp.z - rf.bottom - 3.f) baseZ = gz; }

    if (g_place == kRoad && road) {
        for (const Spot& s : roadSlots(rp, rh, fp)) {
            if (clear(Box{s.pos.x, s.pos.y, s.ground + fp.bottom, s.heading, fp.halfLen, fp.halfWid}, obs)) {
                *out = s;
                util::log("spawn: on the road, %.1f m from you", std::hypot(s.pos.x - rp.x, s.pos.y - rp.y));
                return true;
            }
        }
        util::log("spawn: no clear road slot nearby (or no road node from the game): placing it beside you");
    }

    const float fx = -std::sin(rh), fy = std::cos(rh), rx = std::cos(rh), ry = std::sin(rh);
    const float ahead = rf.halfLen + kGap + 0.8f + fp.halfLen;  // the first row: just past your front
    const float rowStep = fp.halfLen * 2.f + kGap + 0.8f;
    const float side = fp.halfWid * 2.f + kGap + 0.6f;
    const float beside = rf.halfWid + kGap + 0.6f + fp.halfWid;
    std::vector<std::pair<float, float>> local;  // (right, forward) from you
    if (sideFirst) { local.push_back({beside, 0.f}); local.push_back({-beside, 0.f}); }
    for (int row = 0; row < 3; ++row) {
        const float f = ahead + rowStep * row;
        local.push_back({0.f, f});
        for (int k = 1; k <= 3; ++k) { local.push_back({side * k, f}); local.push_back({-side * k, f}); }
        if (row == 0 && !sideFirst) { local.push_back({beside, 0.f}); local.push_back({-beside, 0.f}); }
    }
    for (int k = 0; k <= 2; ++k) {
        const float b = -(rf.halfLen + kGap + 0.8f + fp.halfLen);
        local.push_back({side * k, b});
        if (k) local.push_back({-side * k, b});
    }
    // 0 level ground, 1 no ground found there, 2 ground well below you (a drop: it lands); ground well above you
    // (a hillside, a wall, a roof over a tunnel) is never used: that's where a car ends up inside something.
    int bestRank = 3;
    for (const auto& l : local) {
        const float x = rp.x + rx * l.first + fx * l.second, y = rp.y + ry * l.first + fy * l.second;
        float gz = 0.f;
        const bool found = game::groundZ(game::vec(x, y, 0.f), &gz);
        if (found && gz > baseZ + 2.5f) continue;
        const int rank = !found ? 1 : gz > baseZ - 2.5f ? 0 : 2;
        if (rank >= bestRank) continue;
        const float ground = rank == 0 ? gz : baseZ;
        if (!clear(Box{x, y, ground + fp.bottom, rh, fp.halfLen, fp.halfWid}, obs)) continue;
        *out = Spot{game::vec(x, y, ground + fp.bottom + 0.35f), rh, ground, rank == 0};
        bestRank = rank;
        if (rank == 0) break;
    }
    return bestRank < 3;
}

// Vehicles the Variants page built whole from a preset. The game can ignore a delete of one: it has no script owner.
std::vector<Vehicle> g_rebuilt;

// Deletes a vehicle. A rebuilt one that won't go is taken out of the world's sight and left to the game to clear. True: it's
// gone for you, and off the spawner's lists.
bool discard(const Vehicle& v) {
    Vehicle d = v;
    if (game::deleteEntity(d)) {
        g_rebuilt.erase(std::remove(g_rebuilt.begin(), g_rebuilt.end(), v), g_rebuilt.end());
        return true;
    }
    const auto it = std::find(g_rebuilt.begin(), g_rebuilt.end(), v);
    if (it == g_rebuilt.end() || game::vehicle() == v) return false;
    g_rebuilt.erase(it);
    ENTITY::SET_ENTITY_COLLISION(v, FALSE, FALSE, FALSE);
    ENTITY::SET_ENTITY_VISIBLE(v, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(v, FALSE);
    const Vector3 at = game::coords(v);
    game::teleport(v, game::vec(at.x, at.y, at.z - 250.0f));
    Entity ref = v;
    ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&ref));
    g_spawned.erase(std::remove(g_spawned.begin(), g_spawned.end(), v), g_spawned.end());
    if (g_last == v) g_last = Vehicle{};
    util::log("vehicles: a rebuilt variant ignored the delete: moved away and released");
    return true;
}

// Deletes vehicles this spawner made, never one you sit in (that one is returned, with any that wouldn't go).
std::vector<Vehicle> removeNow(const std::vector<Vehicle>& which) {
    std::vector<Vehicle> left, tried;
    const Vehicle cur = game::vehicle();
    for (Vehicle v : which) {
        if (!game::exists(v)) continue;
        if (v == cur) { left.push_back(v); continue; }
        Vehicle d = v;
        game::deleteEntity(d);
        tried.push_back(v);
    }
    if (tried.empty()) return left;
    WAIT(0);  // the physics world lets go of the deleted bodies before anything takes their place
    for (Vehicle v : tried) {
        if (!game::exists(v)) continue;
        if (!discard(v)) left.push_back(v);  // once more, then it stays (and counts as an obstacle)
    }
    return left;
}

// Vehicles just made, watched by tick for their first second.
struct Watch { Vehicle v; Spot spot; std::string label; double until; bool plated; };
std::vector<Watch> g_watch;

std::string variantId(const std::string& model, const vpresets::Setup& s) {
    if (!s.preset && s.presets.empty()) return {};
    std::string out = model + "|";
    if (s.preset) return out + util::fmt("0x%08X", s.preset);
    for (size_t i = 0; i < s.presets.size(); ++i)
        out += util::fmt(i ? ",0x%08X" : "0x%08X", s.presets[i]);
    return out;
}

std::string variantName(const std::string& model, const vpresets::Setup& s, const std::string& fallback) {
    const std::string id = variantId(model, s);
    return id.empty() ? fallback : i18n::name("vehicle_variant", id, fallback);
}

// The worker: one request.
//  Despawn Previous on: every vehicle this spawner made goes, so only one exists. The ones you aren't in go before
//  the new one is made; the one you're in stays put (held still) until you're in the new one, then goes at once.
//  Sitting in it, you're always moved into the new one (Spawn Inside or not), as that car is going away.
//  Off: up to the Spawn Limit (the oldest go first, never the one you're in), each in its own clear spot.
// Puts the requested version on a new car: a captured car's exact preset (the one of its kit's presets that gives its
// parts), or the next of a row's presets (Police Lowline: its six). Returns the label to show. Worker fiber.
std::string applySetup(const Vehicle& v, uint64_t key, const std::string& text, const std::string& label,
                       bool preview = false) {  // preview: the presets' turn doesn't move on
    const vpresets::Setup s = vpresets::decode(text);
    if (s.empty() || !game::exists(v)) return label;
    for (int i = 0; i < 3 && game::exists(v); ++i) WAIT(0);  // its parts are set up in its first frames
    const std::string stableName = s.name.empty() ? label : s.name;
    const std::string shown = s.name.empty() ? label : (label != s.name ? label : s.name);
    uint32_t preset = s.preset;
    if (!preset && !s.items.empty()) preset = vpresets::matchParts(v, s.presets, s.items);
    if (!preset && !s.presets.empty()) {  // the next one each spawn: they differ by department and livery
        int& turn = g_presetTurn[key ^ util::joaat(stableName.c_str())];
        preset = s.presets[size_t(turn % int(s.presets.size()))];
        if (!preview) ++turn;
    }
    if (preset && vpresets::applyKeepingBody(v, preset) && !preview) rememberPreset(v, preset);
    if (preview) return shown;
    util::log("spawn \"%s\": preset 0x%08X, kit now 0x%08X, %zu parts", shown.c_str(), preset, vpresets::kitOf(v), vpresets::items(v).size());
    return shown;
}

void spawnNow(const Request& req) {
    const uint64_t key = req.key;
    const std::string& setup = req.setup;
    const auto& then = req.then;
    std::string label = req.label;
    Ped p = game::me();
    if (!p.valid()) return;
    const bool isVehicle = game::modelIsVehicle(key), valid = game::modelValid(key);
    util::log("spawn \"%s\": key 0x%016llX, IS_MODEL_VALID %d, IS_MODEL_A_VEHICLE %d", label.c_str(),
              (unsigned long long)key, valid, isVehicle);
    if (!valid && !isVehicle) {
        util::notify("\"%s\" isn't a model in this game build (key 0x%016llX)", label.c_str(), (unsigned long long)key);
        return;
    }
    // Stream the model in first, as ViceHook's own spawn test does (spawnlab.cpp): its in-game spawns used
    // models that were already loaded, and the SDK's spawnVehicle doesn't request one itself. Before anything is
    // deleted, so nothing is gone while it loads.
    const bool loaded = game::loadModel(key, 5000);
    util::log("spawn \"%s\": model loaded %d", label.c_str(), loaded);
    prune();
    const Footprint fp = footprint(key);
    const Vehicle cur = game::vehicle();
    const bool inOld = g_despawnPrev && ours(cur);  // the car you sit in is one that has to go
    const bool seat = g_spawnInside || inOld;
    const float speed = cur.valid() ? ENTITY::GET_ENTITY_SPEED(cur) : 0.f;

    // 1. Room first: spawned vehicles you aren't in.
    int removed = 0;
    std::vector<Vehicle> drop;
    if (g_despawnPrev) {
        drop = g_spawned;
    } else if (int(g_spawned.size()) >= g_limit) {  // the oldest ones you aren't sitting in
        size_t keep = g_spawned.size();
        for (const Vehicle& v : g_spawned)
            if (int(keep) >= g_limit && v != cur) { drop.push_back(v); --keep; }
    }
    const std::vector<Vehicle> left = removeNow(drop);
    g_spawned.erase(std::remove_if(g_spawned.begin(), g_spawned.end(), [&](const Vehicle& v) {
        const bool gone = std::find(drop.begin(), drop.end(), v) != drop.end() && std::find(left.begin(), left.end(), v) == left.end();
        removed += gone ? 1 : 0;
        return gone;
    }), g_spawned.end());

    // 2. The car you're in holds still while the new one is made, so it can't roll into the new one's spot.
    const bool held = cur.valid() && game::exists(cur);
    if (held) ENTITY::FREEZE_ENTITY_POSITION(cur, TRUE);
    auto release = [&] { if (held && game::exists(cur)) ENTITY::FREEZE_ENTITY_POSITION(cur, FALSE); };

    // 3. A spot clear of everything there now (your car included), then the vehicle.
    Spot spot;
    bool placed = false;
    if (req.hasSpot) {
        spot = req.spot;
        spot.pos.z = spot.ground + fp.bottom + 0.35f;
        placed = clear(Box{spot.pos.x, spot.pos.y, spot.ground + fp.bottom, spot.heading, fp.halfLen, fp.halfWid}, obstacles());
        if (!placed) {
            util::log("spawn \"%s\": another vehicle is where the preview is: beside you instead", label.c_str());
            util::notify("Another vehicle is in the way there: placed beside you");
        }
    }
    const bool boat = g_place == kRoad && game::modelIsBoat(key);  // no road for a boat: right beside you
    if (!placed && !findSpot(fp, boat || (cur.valid() && speed > 3.f && !seat), &spot, !boat)) {
        release();
        game::releaseModel(key);
        util::notify("No clear spot near you for %s: move somewhere more open", label.c_str());
        return;
    }
    Vehicle v;
    bool ok = game::createVehicle(key, spot.pos, spot.heading, &v);
    if (!ok && !vspawn::lastTimedOut() && !game::modelIsTrain(key)) {  // 0.13.1: never again while the game is still making the first; a train is asked for once
        util::log("spawn \"%s\": first attempt failed, retrying once", label.c_str());
        WAIT(250);
        game::loadModel(key, 2000);
        ok = game::createVehicle(key, spot.pos, spot.heading, &v);
    }
    game::releaseModel(key);
    if (!ok) {
        release();
        util::notify("Couldn't spawn %s (ViceHook.log has the reason)", label.c_str());
        return;
    }
    bool plated = false;
    // My License Plate (0.15.0): now or never, as the game draws it within the first second.
    plated = !g_plate.empty() && vhx::ready(vhx::Feature::Plates) && vhx::calls().vehiclePlateSet(v, g_plate.c_str());
    if (!g_plate.empty() && !plated) util::log("spawn \"%s\": it takes no license plate", label.c_str());
    g_spawned.push_back(v);
    if (!setup.empty()) label = applySetup(v, key, setup, label);
    // No trackers (0.9.2): many factory presets fit one, and so does every police preset. Taken off over the next
    // frames (vtrackers::tick); a plain spawn may be put on a tracker-free preset, a police / captured version keeps its own.
    if (vtrackers::enabled()) vtrackers::watch(v, !setup.empty(), label);
    // No Key Needed (0.10.1): unlocked and its immobilizer cleared on the UI fiber (vnokey::tick), so it starts without
    // the Key Cloner.
    if (vnokey::enabled()) vnokey::watch(v);
    if (then) then(v);  // Saved Vehicles: every part put back (waits frames: this is the worker)
    g_last = v;
    g_lastName = label;

    // 4. Into the new one, then the old one you were in goes (held still until then).
    if (seat) {
        PED::SET_PED_INTO_VEHICLE(game::me(), v, -1);
        for (int i = 0; i < 20 && game::vehicle() != v; ++i) WAIT(0);
    }
    bool oldGone = false;
    if (inOld && game::exists(cur) && game::vehicle() != cur) {
        Vehicle d = cur;
        oldGone = game::deleteEntity(d);
        if (!oldGone) {
            WAIT(0);
            oldGone = discard(cur);
        }
        if (oldGone) g_spawned.erase(std::remove(g_spawned.begin(), g_spawned.end(), cur), g_spawned.end());
        removed += oldGone ? 1 : 0;
    }
    if (!oldGone) release();
    if (seat && game::vehicle() == v && speed > 2.f) VEHICLE::SET_VEHICLE_FORWARD_SPEED(v, speed, FALSE);
    util::log("spawn \"%s\": made at (%.1f, %.1f, %.1f) heading %.2f, ground %s %.1f, %d earlier removed%s, %s", label.c_str(),
              spot.pos.x, spot.pos.y, spot.pos.z, spot.heading, spot.level ? "found at" : "assumed at", spot.ground, removed,
              inOld && !oldGone ? " (the one you were in stayed: you're still in it)" : "",
              seat ? (game::vehicle() == v ? "you're in it" : "you didn't get in") : "you stay where you are");
    util::notify("Spawned %s", label.c_str());

    // 5. Its first second is watched (vehicles::tick): one that sinks through the ground is put back.
    g_watch.push_back({v, spot, label, util::now() + 1.0, plated});
}

// label: what to show (the typed text for typed spawns, the pretty name for list entries).
void enqueueSpawn(Request req) {
    if (g_despawnPrev) g_requests.clear();  // one at a time: the newest request replaces one still waiting
    if (g_requests.size() >= 8) return util::notify("Still spawning: wait for the vehicles already on their way");
    g_requests.push_back(std::move(req));
    if (g_spawnJob) return;  // the job that's queued or running takes this one too
    g_spawnJob = jobs::post("Spawning a vehicle", [] {
        while (!g_requests.empty()) {
            const Request r = g_requests.front();
            g_requests.erase(g_requests.begin());
            spawnNow(r);
        }
        g_spawnJob = false;
    });
    if (!g_spawnJob) g_requests.clear();
}

bool previewedSpot(uint64_t key, Spot* out);
void spawn(uint64_t key, const std::string& label, const std::string& setup = std::string(),
           std::function<void(const Vehicle&)> then = {}) {
    g_ghostSkip = g_ghostPick.row;
    Request req{key, label, setup, std::move(then)};
    if (g_place == kAtPreview) req.hasSpot = previewedSpot(key, &req.spot);  // now: it follows the camera while the model loads
    enqueueSpawn(std::move(req));
}

// A delete that keeps trying (0.11.1, from akarakalp's pull request #112: "Couldn't delete" seen in game with the car you
// were in). The game won't delete a vehicle someone still sits in, and CLEAR_PED_TASKS_IMMEDIATELY doesn't always get you
// out in the same frame: everyone is taken out first (you're put beside it if you're still in), then the delete is tried
// for up to a second. A job: it waits for the game between tries.
void deleteVehicleJob(Vehicle v, std::string name) {
    if (!game::exists(v)) return util::notify("Nothing to delete");
    jobs::post(i18n::tr("Deleting a vehicle").c_str(), [v, name]() mutable {
        if (!game::exists(v)) return prune();  // gone already (deleted, or the game took it) while the job waited
        const Ped me = game::me();
        bool wasIn = false;
        for (int seat = -1; seat < 8; ++seat) {
            const Ped p = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, seat);
            if (!game::exists(p)) continue;
            wasIn = wasIn || p == me;
            TASK::CLEAR_PED_TASKS_IMMEDIATELY(p, FALSE, FALSE);
        }
        if (wasIn) {
            WAIT(0);
            if (game::vehicle() == v) game::teleport(me, game::offset(v, -2.5f, 0.f, 0.f));
            WAIT(150);
        }
        int tries = 0;
        bool gone = false;
        while (!gone && tries < 10) {
            ++tries;
            gone = tries < 3 ? game::deleteEntity(v) : discard(v);
            if (!gone) WAIT(100);
        }
        prune();
        if (gone) {
            if (tries > 1) util::log("vehicles: %s deleted on try %d", name.c_str(), tries);
            return util::notify("Deleted %s", name.c_str());
        }
        int occupied = 0;
        for (int seat = -1; seat < 8; ++seat) occupied += game::exists(VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, seat)) ? 1 : 0;
        util::log("vehicles: %s still exists after %d tries (%d seat(s) taken, you %s in it)", name.c_str(), tries, occupied,
                  game::vehicle() == v ? "still" : "not");
        util::notify("Couldn't delete %s", name.c_str());
    });
}

void deleteAllSpawned() {
    prune();
    int n = 0;
    for (const Vehicle& v : std::vector<Vehicle>(g_spawned)) {  // a copy: discard takes them off the list
        if (game::vehicle() == v) TASK::CLEAR_PED_TASKS_IMMEDIATELY(game::me(), FALSE, FALSE);
        if (discard(v)) ++n;
    }
    prune();
    if (!n) util::notify("Nothing to delete");
    else util::notify(n == 1 ? "Deleted %d spawned vehicle" : "Deleted %d spawned vehicles", n);
}

// Puts the model of the vehicle you're in, with its exact key and version, in vehicles_captured.txt under "Captured".
void captureCurrent() {
    Vehicle v = game::vehicle();
    if (!v.valid()) return util::notify("Get in the vehicle you want to add first");
    const uint64_t key = game::modelOf(v);
    const models::Model* known = models::find(models::VEHICLES, key);
    const std::string name = known ? known->name : util::fmt("0x%016llX", (unsigned long long)key);
    // Its version too (0.9.2): a police car is the plain model with a police preset (its police kit, lightbar, sirens,
    // livery), so the key alone gave the plain car back. Its kit's presets and its parts are saved with it, under a
    // name you give it; spawned again, the preset that gives those parts is applied.
    vpresets::Setup s;
    s.preset = presetOf(v);              // a preset Kerosene put on it, if it did
    s.presets = vpresets::possible(v);   // else the one of its kit's presets that gives its parts, found when spawned
    s.items = vpresets::items(v);
    util::log("capture %s: kit 0x%08X, %zu parts, %zu presets, preset 0x%08X", name.c_str(), vpresets::kitOf(v), s.items.size(),
              s.presets.size(), s.preset);
    const std::string shown = known ? models::vehicleName(*known) : name;
    ui::textInput(i18n::tr("Name it (e.g. Police Lowline):"), shown, [s, key, name, shown](const std::string& typed) {
        vpresets::Setup c = s;
        c.name = util::trim(typed).empty() ? shown : util::trim(typed);
        const std::string setup = vpresets::encode(c);
        const std::string line = util::fmt("Captured|%s|0x%016llX|%s\n", name.c_str(), (unsigned long long)key, setup.c_str());
        const std::wstring path = util::dataDir() + L"vehicles_captured.txt";  // its own file: an update's vehicles.txt replaces the old one
        FILE* f = _wfopen(path.c_str(), L"ab");
        if (!f) return util::notify(i18n::tr("Couldn't open vehicles_captured.txt to add it").c_str());
        fwrite(line.data(), 1, line.size(), f);
        fclose(f);
        models::load();
        util::log("captured vehicle model %s (0x%016llX): %s", name.c_str(), (unsigned long long)key, setup.c_str());
        util::notify(i18n::tr(c.empty() ? "Added %s under Captured (its version couldn't be read: it spawns as the plain car)"
                                        : "Added %s under Captured").c_str(), c.name.c_str());
        ui::refresh();
    });
}

// What a row is called: its version's own name if it has one ("Police Lowline"), else the model's.
std::string rowName(const models::Model& m) {
    const std::string plain = models::vehicleName(m);
    if (m.setup.empty()) return plain;
    const vpresets::Setup s = vpresets::decode(m.setup);
    if (s.name.empty()) return util::fmt("%s (captured version)", plain.c_str());
    return m.category != "Captured" ? variantName(m.name, s, s.name) : s.name;
}

void addModelItems(ui::Menu& menu, const std::vector<int>& idx, const std::string& filter) {
    auto& all = models::list(models::VEHICLES);
    std::string f = searchtext::fold(filter);
    std::vector<std::string> seen;
    for (int i : idx) {
        const models::Model& m = all[size_t(i)];
        if (!shown(m)) continue;
        if (!f.empty() && searchtext::fold(m.name).find(f) == std::string::npos &&
            searchtext::fold(models::prettyName(m.name)).find(f) == std::string::npos &&
            searchtext::fold(models::vehicleName(m)).find(f) == std::string::npos && searchtext::fold(rowName(m)).find(f) == std::string::npos)
            continue;
        const std::string id = util::fmt("%016llX|", (unsigned long long)m.key) + m.setup;
        if (std::find(seen.begin(), seen.end(), id) != seen.end()) continue;
        seen.push_back(id);
        uint64_t key = m.key;
        const std::string pretty = rowName(m), setup = m.setup;
        std::string desc = modelDesc(m);
        if (m.category == models::kStandout) desc = util::fmt(i18n::tr("One of a kind: the %s with its own paint and parts.").c_str(), models::vehicleName(m.key).c_str()) + "  " + desc;
        if (const int set = m.category == models::kStandout ? standout::setOf(vpresets::decode(setup).preset) : -1; set >= 0)
            desc = i18n::tr("Category") + ": " + i18n::tr(standout::kSets[set]) + ".  " + desc;
        menu.action(pretty, desc + "  " + i18n::tr("Right: every version of it."), [key, pretty, setup] { spawn(key, pretty, setup); })
            .right([key] {
                g_versionsKey = key;
                ui::push(g_versionsMenu);
            }, "Versions")
            .thing("vehicle", id);
        if (m.state < 0) menu.na();
    }
}

int visibleCount(const models::Category& c) {
    auto& all = models::list(models::VEHICLES);
    int n = 0;
    for (int i : c.items) n += shown(all[size_t(i)]) ? 1 : 0;
    return n;
}

void searchPrompt(int menuId) {
    ui::textInput("Search vehicles (part of a name):", ui::get(menuId).filter, [menuId](const std::string& s) {
        ui::get(menuId).filter = s;
        ui::refresh();
    });
}

// ---- options helpers ----
// Get in Nearest Vehicle: the closest one with a seat for you, wrecks and the preview left out. The wheel if nobody has it, else a
// passenger seat (the driver stays). One the game doesn't let you sit in (a trailer) is passed over.
void getInNearest() {
    if (noclip::active()) return util::notify("Switch Noclip off first");
    if (!game::exists(game::me()) || ENTITY::IS_ENTITY_DEAD(game::me())) return;
    jobs::post(i18n::tr("Get in Nearest Vehicle").c_str(), [] {
        int tried = 0;
        for (const Vehicle& v : game::nearbyVehicles(100.f, 64)) {
            if (v == g_ghost || !game::exists(v) || ENTITY::IS_ENTITY_DEAD(v)) continue;
            int seat = -1;
            if (Entity(VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1)).valid())
                for (seat = 0; seat < 16 && !VEHICLE::IS_VEHICLE_SEAT_FREE(v, seat);) ++seat;
            if (seat == 16) continue;  // full
            PED::SET_PED_INTO_VEHICLE(game::me(), v, seat);
            for (int i = 0; i < 20 && game::vehicle() != v; ++i) WAIT(0);
            const models::Model* m = models::find(models::VEHICLES, game::modelOf(v));
            const std::string name = m ? models::vehicleName(*m) : i18n::tr("the vehicle");
            util::log("nearest vehicle: %s, seat %d: %s", name.c_str(), seat, game::vehicle() == v ? "you're in it" : "you didn't get in");
            if (game::vehicle() == v) return util::notify(i18n::tr(seat < 0 ? "You're in: %s" : "You're a passenger in: %s").c_str(), name.c_str());
            if (++tried == 4) break;
        }
        util::notify("No vehicle near you has a seat free");
    });
}

void repair(Vehicle v) {
    VEHICLE::SET_VEHICLE_FIXED(v);
    VEHICLE::SET_VEHICLE_ENGINE_HEALTH(v, 1000.f);
    VEHICLE::SET_VEHICLE_BODY_HEALTH(v, 1000.f);
    VEHICLE::SET_VEHICLE_PETROL_TANK_HEALTH(v, 1000.f);
    VEHICLE::SET_VEHICLE_DIRT_LEVEL(v, 0.f);
}

// Always Clean, twice a second on the vehicle you're in, or the last one you were in: dirt, mud, the dirt inside, water
// and decals off. The calls follow worldsmith by worldsmithh (release/THIRD-PARTY.txt).
// Read from the game's code (0.15.0): the game keeps a dirt record for each car. 0x64F3F1110638A77E sets all of it to
// none: dirt, the dirt inside and mud. 0x08DEC77710F86AAA, 0x5F025CB9FDEB6D7D and 0x0A701377E82B5CF3 read those three.
// The mud and water natives and two of the readers use the record without checking it's there, so hasDirt asks first.
bool hasDirt(const Vehicle& v) {
    static Vehicle s_v;
    static bool s_has = false;
    if (s_has && s_v == v) return true;  // no: asked again, a car can get its record later
    s_v = v;
    s_has = _UNNAMED::_0x5F025CB9FDEB6D7D(v) > 0.f;
    if (!s_has) {  // clean inside, or no record: only a record keeps what's set. Back to none before a frame is drawn.
        VEHICLE::_0x5575CDEB38C8B5A0(v, 0.5f);
        s_has = _UNNAMED::_0x5F025CB9FDEB6D7D(v) > 0.f;
        VEHICLE::_0x5575CDEB38C8B5A0(v, 0.f);
    }
    return s_has;
}
void clean(const Vehicle& v) {
    static Vehicle s_said;
    const bool record = hasDirt(v), say = s_said != v;
    float was[3] = {};
    auto read = [&](float* to) {
        to[0] = VEHICLE::_0x08DEC77710F86AAA(v), to[1] = _UNNAMED::_0x0A701377E82B5CF3(v),
        to[2] = _UNNAMED::_0x5F025CB9FDEB6D7D(v);
    };
    if (record && say) read(was);
    GRAPHICS::REMOVE_DECALS_FROM_VEHICLE(v);
    if (record) {
        _UNNAMED::_0x64F3F1110638A77E(v);
        VEHICLE::SET_VEHICLE_DIRT_LEVEL(v, 0.f);
        VEHICLE::_SET_VEHICLE_WET_LEVEL(v, 0.f);
    }
    if (!say) return;
    s_said = v;
    float is[3] = {};
    if (record) read(is);
    if (record) util::log("always clean: dirt %.2f -> %.2f, mud %.2f -> %.2f, inside %.2f -> %.2f", was[0], is[0], was[1], is[1], was[2], is[2]);
    else util::log("always clean: this vehicle keeps no dirt: decals only");
}
Vehicle toClean() {
    const Vehicle v = game::vehicle();
    return v.valid() ? v : Vehicle(PLAYER::GET_PLAYERS_LAST_VEHICLE());
}

// Indestructible's protection on one vehicle, or taken off it again.
// 0.14.1 (issue #275 by manyuedefuyun; #266's Turn Everything Off by weishen1121): switching Indestructible off undid
// it only on the vehicle you were in at that moment, so switched off on foot or after changing cars the car stayed
// indestructible for good (a "destroy the vehicle" job couldn't be finished), and Turn Everything Off left Indestructible
// and Auto Repair on. Kerosene now keeps the one vehicle it protects (g_guarded): the one you're in, still protected
// while you're out of it, and given back when you get into another, switch it off, Turn Everything Off, Reset Kerosene
// or reload Kerosene.
Vehicle g_guarded;
void protect(const Vehicle& v, bool on) {
    const BOOL can = on ? FALSE : TRUE;
    ENTITY::SET_ENTITY_INVINCIBLE(v, on ? TRUE : FALSE);
    VEHICLE::SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED(v, can);
    // 0.14.1 (Daniel210191's pull request #318): parts tearing off is apart from visible damage in the game, so an
    // indestructible car still lost a bumper on a hard hit or an edge. This keeps them on.
    VEHICLE::SET_VEHICLE_CAN_BREAK(v, can);
    VEHICLE::SET_VEHICLE_TYRES_CAN_BURST(v, can);
}
void unguard() {
    if (g_guarded.valid() && game::exists(g_guarded)) protect(g_guarded, false);
    g_guarded = Vehicle{};
}
// ViceHook's unload handler (util::onPluginUnload): no car left indestructible (#275) or boosted (#320) by a reload. The
// options themselves stay as they are: the reloaded Kerosene puts them back on the car you're in.
void unloadNow() {
    unguard();
    performance.clear();
    if (g_ghost.valid()) game::deleteEntity(g_ghost);
}

Vehicle needVehicle() {
    Vehicle v = game::vehicle();
    if (!v.valid()) util::notify("Get in a vehicle first");
    return v;
}

// Vehicle Modifications > Next / Previous Preset: the presets of the car's current kit, in turn (a plain Lowline's 4 paint
// and trim presets; a police Lowline's 6 police liveries).
void cycleVersion(int dir) {
    Vehicle v = needVehicle();
    if (!v.valid()) return;
    if (!vpresets::supported()) return util::notify(i18n::tr("Presets need natives this game build doesn't have").c_str());
    const std::vector<uint32_t> list = vpresets::possible(v);
    const models::Model* m = models::find(models::VEHICLES, game::modelOf(v));
    const std::string name = m ? models::vehicleName(*m) : i18n::tr("This vehicle");
    if (list.empty()) {
        g_versionText.clear();
        return util::notify(i18n::tr("%s: the game lists no presets for it").c_str(), name.c_str());
    }
    const uint32_t cur = presetOf(v);
    int idx = -1;
    for (size_t i = 0; i < list.size(); ++i) if (list[i] == cur) idx = int(i);
    const int n = int(list.size());
    idx = idx < 0 ? (dir > 0 ? 0 : n - 1) : (idx + dir + n) % n;
    const uint32_t p = list[size_t(idx)];
    if (vpresets::bodyless(p)) jobs::post("Applying a preset", [v, p] { vpresets::applyKeepingBody(v, p); });  // waits frames
    else vpresets::apply(v, p);
    rememberPreset(v, p);
    if (vtrackers::enabled()) vtrackers::watch(v, true, name);  // keep the look, lose the tracker
    g_versionText = util::fmt("%d of %d", idx + 1, n);
    util::log("presets: %s preset 0x%08X (%d of %d)", name.c_str(), list[size_t(idx)], idx + 1, n);
    util::notify(i18n::tr("%s: preset %s").c_str(), name.c_str(), g_versionText.c_str());
}

uint32_t currentPresetOf(const Vehicle& v) {
    if (const uint32_t remembered = presetOf(v)) return remembered;
    vmods::Info in;
    if (vmods::inspect(Entity(v), &in)) {
        if (const uint32_t made = vmods::preset(in)) return made;
    }
    return 0;
}

// The listed variant it is: as above, or told by its parts when that names none of them. 0: none of them, or it can't be told.
uint32_t currentVariantOf(const Vehicle& v, const vvariants::Catalog& cat) {
    const uint32_t said = currentPresetOf(v);
    if (cat.entries.empty() || vvariants::findPresetIndex(cat.entries, said) >= 0) return said;
    vmods::Info in;
    std::vector<vmods::Part> parts;
    std::vector<uint32_t> fitted;
    if (vmods::inspect(Entity(v), &in) && vmods::parts(in, &parts))
        for (const vmods::Part& p : parts) fitted.push_back(p.hash);
    const vmods::PresetParts& lists = vmods::presetPartsOf(game::modelOf(v));
    const uint32_t worn = vvariants::wornPreset(cat.entries, lists.byPreset, fitted);
    static Vehicle s_logged;
    static uint32_t s_loggedWorn = 0;
    if (s_logged != v || s_loggedWorn != worn) {
        s_logged = v, s_loggedWorn = worn;
        util::log("variants: the game says preset 0x%08X, not a listed one; by its %zu parts (%zu part lists): 0x%08X", said,
                  fitted.size(), lists.byPreset.size(), worn);
    }
    return worn;
}

// A version's looks in words, for its row; worked out once per model.
const std::unordered_map<uint32_t, std::string>& variantLooks(uint64_t modelKey) {
    static std::unordered_map<uint64_t, std::unordered_map<uint32_t, std::string>> s_byModel;
    static std::unordered_map<uint64_t, size_t> s_from;  // of how many versions: more may be found later
    const vmods::PresetParts& lists = vmods::presetPartsOf(modelKey);
    const auto known = s_byModel.find(modelKey);
    if (known != s_byModel.end() && s_from[modelKey] == lists.byPreset.size()) return known->second;
    s_from[modelKey] = lists.byPreset.size();
    vvariants::PartLookup look;
    look.slot = [](uint32_t item) { return vshop::slotOf(item); };
    look.colour = [](uint32_t item) {
        uint8_t r = 0, g = 0, b = 0;
        return vmods::itemColour(item, &r, &g, &b) ? i18n::tr(vvariants::colourName(r, g, b)) : std::string();
    };
    look.name = [](uint32_t item) { return vshop::named(item) ? vshop::partName(item) : std::string(); };
    look.slotName = [](uint32_t slot) { return vshop::slotName(slot); };
    look.both = [](const std::string& a, const std::string& b) { return util::fmt(i18n::tr("%s and %s").c_str(), a.c_str(), b.c_str()); };
    auto& out = s_byModel[modelKey] = vvariants::describePresets(lists.byPreset, look);
    if (!lists.byPreset.empty()) {
        std::string paint;  // to see what's there when a model gets no colours
        for (uint32_t item : lists.byPreset[0].second) {
            uint8_t r = 0, g = 0, b = 0;
            if (paint.size() < 400 && vmods::itemColour(item, &r, &g, &b)) paint += util::fmt(" %08X:%02X%02X%02X", look.slot(item), r, g, b);
        }
        util::log("variants: looks of %zu of %zu versions; colours on the first:%s", out.size(), lists.byPreset.size(),
                  paint.empty() ? " none" : paint.c_str());
    }
    return out;
}

bool g_variantRebuild = true;  // build vehicle whole from preset (working APC turret & secondary-kit bodies)

vvariants::Catalog variantsFor(const Vehicle& v, std::string* outTitle = nullptr) {
    const uint64_t key = game::modelOf(v);
    const models::Model* m = models::find(models::VEHICLES, key);
    const std::string title = m ? models::vehicleName(*m) : util::fmt("0x%016llX", (unsigned long long)key);
    if (outTitle) *outTitle = title;

    std::vector<vvariants::KitSource> kits;
    if (m) {
        for (const vshop::Kit& k : vshop::kitsOf(m->name)) {
            kits.push_back({k.kit, k.name, k.presets});
        }
    }

    // Collect named Police & Emergency / special variants from data/vehicles.txt for this model key.
    std::vector<vvariants::NamedPresetGroup> extras;
    for (const models::Model& row : models::list(models::VEHICLES)) {
        if (row.key != key || row.setup.empty()) continue;
        const vpresets::Setup s = vpresets::decode(row.setup);
        std::vector<uint32_t> ps;
        if (s.preset) ps.push_back(s.preset);
        for (uint32_t p : s.presets) if (p) ps.push_back(p);
        if (!ps.empty()) extras.push_back({s.name.empty() ? title : s.name, std::move(ps)});
    }

    // Discover EVERY preset for this model across ALL kits from live g_VehiclePresetCatalog + g_ModKitCatalog
    // (catches offset-0 presets and NOOSE/SWAT/special kits not present in static vehicle_parts.txt).
    std::vector<vvariants::LivePreset> catalogPresets;
    std::vector<vmods::PresetRef> liveRefs;
    vfound::learn(v);  // first: it may have the game's lists read again
    if (vmods::allPresetsForModel(key, &liveRefs)) {
        catalogPresets.reserve(liveRefs.size());
        for (const vmods::PresetRef& r : liveRefs) {
            catalogPresets.push_back({r.preset, r.kit});
        }
    }
    for (const vmods::PresetRef& r : vfound::of(key)) catalogPresets.push_back({r.preset, r.kit});  // collect() drops doubles

    const std::vector<uint32_t> live = vpresets::supported() ? vpresets::possible(v) : std::vector<uint32_t>{};
    return vvariants::collect(title, kits, extras, live, catalogPresets);
}

int playerSeatIn(const Vehicle& v) {
    const Ped me = game::me();
    for (int seat = -1; seat < 8; ++seat) {
        if (VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, seat) == me) return seat;
    }
    return -1;
}

void cleanupReplacedVehicle(Vehicle oldVeh) {
    if (!game::exists(oldVeh)) return;
    if (game::deleteEntity(oldVeh)) return;
    WAIT(0);
    if (!game::exists(oldVeh) || game::deleteEntity(oldVeh)) return;
    // Preset-created vehicles without a script-owner extension can ignore DELETE_VEHICLE:
    // release them to the ambient despawner and move them clear of the spot.
    ENTITY::SET_ENTITY_COLLISION(oldVeh, FALSE, FALSE, FALSE);
    ENTITY::SET_ENTITY_VISIBLE(oldVeh, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(oldVeh, FALSE);
    const Vector3 farPos = game::coords(oldVeh);
    game::teleport(oldVeh, game::vec(farPos.x, farPos.y, farPos.z - 250.0f));
    Entity ref = oldVeh;
    ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&ref));
}

// The vehicle you're in swapped for one the game builds whole from a preset, where it stands. Not made: an invalid one, and
// the old one is as it was. Worker fiber.
Vehicle rebuiltAs(const Vehicle& v, uint64_t modelKey, uint32_t p, const std::string& label) {
    const Ped me = game::me();
    const Vector3 pos = game::coords(v);
    const float head = game::heading(v);
    const float speed = ENTITY::GET_ENTITY_SPEED(v);
    const int seat = playerSeatIn(v);

    // Hold the old vehicle still and non-colliding so the rebuilt preset spawns cleanly on the same spot.
    ENTITY::FREEZE_ENTITY_POSITION(v, TRUE);
    ENTITY::SET_ENTITY_COLLISION(v, FALSE, FALSE, FALSE);

    Vehicle fresh;
    if (vpresets::spawnFromPreset(p, modelKey, pos, head, v, &fresh) && game::exists(fresh)) {
        game::teleport(fresh, pos);
        ENTITY::SET_ENTITY_HEADING(fresh, head);
        VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(fresh, FALSE, 0, FALSE);
        if (game::exists(me)) {
            PED::SET_PED_INTO_VEHICLE(me, fresh, seat);
            for (int i = 0; i < 20 && game::vehicle() != fresh; ++i) WAIT(0);
        }
        if (speed > 1.5f && game::vehicle() == fresh) {
            VEHICLE::SET_VEHICLE_FORWARD_SPEED(fresh, speed, FALSE);
        }
        // Kerosene made the new one, whatever the old one was: Despawn Previous and the Spawn Limit count it.
        g_spawned.erase(std::remove(g_spawned.begin(), g_spawned.end(), v), g_spawned.end());
        g_spawned.push_back(fresh);
        g_rebuilt.erase(std::remove_if(g_rebuilt.begin(), g_rebuilt.end(), [](const Vehicle& o) { return !game::exists(o); }),
                        g_rebuilt.end());
        g_rebuilt.push_back(fresh);
        if (g_last == v) {
            g_last = fresh;
            g_lastName = label;
        }
        cleanupReplacedVehicle(v);
        rememberPreset(fresh, p);
        vshop::forgetCar();
        if (vtrackers::enabled()) vtrackers::watch(fresh, true, label);
        return fresh;
    }
    if (game::exists(v)) {
        ENTITY::SET_ENTITY_COLLISION(v, TRUE, TRUE, FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(v, FALSE);
    }
    return Vehicle{};
}

void applyVariantPreset(const Vehicle& v, const vvariants::Entry& entry, int idx, int total) {
    if (!game::exists(v)) return util::notify("Get in a vehicle first");
    if (!vpresets::supported()) return util::notify(i18n::tr("Presets need natives this game build doesn't have").c_str());
    const uint32_t p = entry.preset;

    if (g_variantRebuild && vpresets::canSpawnFromPreset()) {
        const uint64_t modelKey = game::modelOf(v);
        jobs::post(i18n::tr("Switching vehicle variant").c_str(), [v, modelKey, entry, p, idx, total] {
            if (!game::exists(v)) return;
            if (const Vehicle fresh = rebuiltAs(v, modelKey, p, entry.label); fresh.valid()) {
                g_versionText = util::fmt("%d of %d", idx + 1, total);
                util::log("variants: rebuilt %s whole (preset 0x%08X, kit 0x%08X, %d of %d)",
                          entry.label.c_str(), p, vpresets::kitOf(fresh), idx + 1, total);
                util::notify(i18n::tr("Switched to %s (%d of %d)").c_str(), entry.label.c_str(), idx + 1, total);
                ui::refresh();
                return;
            }

            // Fallback: the preset live onto the existing vehicle.
            if (game::exists(v)) {
                vpresets::applyKeepingBody(v, p);
                rememberPreset(v, p);
                vshop::forgetCar();
                if (vtrackers::enabled()) vtrackers::watch(v, true, entry.label);
                g_versionText = util::fmt("%d of %d", idx + 1, total);
                util::log("variants: fallback applied %s live (preset 0x%08X, %d of %d)",
                          entry.label.c_str(), p, idx + 1, total);
                util::notify(i18n::tr("Applied %s (%d of %d)").c_str(), entry.label.c_str(), idx + 1, total);
                ui::refresh();
            }
        });
        return;
    }

    if (vpresets::bodyless(p)) {
        jobs::post("Applying a variant", [v, p] {
            vpresets::applyKeepingBody(v, p);
            vshop::forgetCar();
            ui::refresh();
        });
    } else {
        vpresets::apply(v, p);
        vshop::forgetCar();
    }
    rememberPreset(v, p);
    if (vtrackers::enabled()) vtrackers::watch(v, true, entry.label);
    g_versionText = util::fmt("%d of %d", idx + 1, total);
    util::log("variants: applied %s (preset 0x%08X, kit 0x%08X, %d of %d)",
              entry.label.c_str(), p, entry.kit, idx + 1, total);
    util::notify(i18n::tr("Applied %s (%d of %d)").c_str(), entry.label.c_str(), idx + 1, total);
    ui::refresh();
}

// The preset to build a saved variant from: the one it came from, or any other on its mod kit. With none on that kit, one of the
// model's others, unless the vehicle you're in has the kit already: a new one would lose it. 0: none.
uint32_t presetToBuild(const Vehicle& v, const vsaved::UserVariant& u) {
    if (u.preset) return u.preset;
    const vvariants::Catalog cat = variantsFor(v);
    if (u.kit) {
        for (const vvariants::Entry& e : cat.entries) if (e.kit == u.kit && !vpresets::bodyless(e.preset)) return e.preset;
        for (uint32_t p : vpresets::possibleForItem(u.kit)) if (p) return p;
        if (vpresets::kitOf(v) == u.kit) return 0;
    }
    for (const vvariants::Entry& e : cat.entries) if (!vpresets::bodyless(e.preset)) return e.preset;
    return 0;
}

// A variant of your own, on the vehicle you're in. Rebuild Vehicle on: built whole first, always (a turret needs that), then every
// part as you saved it. Off, or with no preset to build from: its parts go on the vehicle as it is.
void applyOwnVariant(const vsaved::UserVariant& u) {
    const Vehicle v = needVehicle();
    if (!v.valid()) return;
    const uint32_t from = g_variantRebuild && vpresets::canSpawnFromPreset() ? presetToBuild(v, u) : 0;
    if (g_variantRebuild && !from) util::log("variants: yours, %s: no preset to build kit %08X from", u.name.c_str(), u.kit);
    jobs::post(i18n::tr("Switching vehicle variant").c_str(), [v, u, from] {
        if (!game::exists(v)) return;
        Vehicle on = v;
        bool built = false;
        if (from) {
            if (const Vehicle fresh = rebuiltAs(v, game::modelOf(v), from, u.name); fresh.valid()) on = fresh, built = true;
        }
        if (g_variantRebuild && !built) util::notify("%s: it couldn't be rebuilt, so its parts go on this vehicle", u.name.c_str());
        vsaved::dress(on, u.id, built, false);
        for (int f = 0; f < 10 && game::exists(on); ++f) WAIT(0);
        if (!game::exists(on)) return;
        if (!built && u.preset) rememberPreset(on, u.preset);
        vshop::forgetCar();
        const uint32_t kit = vpresets::kitOf(on);
        util::log("variants: yours, %s: %s (preset %08X), kit %08X now, %08X saved", u.name.c_str(), built ? "built whole" : "put on", from, kit, u.kit);
        if (u.kit && kit && kit != u.kit) util::notify("%s: its parts are on, but the game kept the vehicle's own mod kit", u.name.c_str());
        ui::refresh();
    });
}
bool wearing(const Vehicle& v, const vsaved::UserVariant& u) {
    vmods::Info in;
    std::vector<vmods::Part> parts;
    if (u.parts.empty() || !vmods::inspect(Entity(v), &in) || vmods::kit(in) != u.kit || !vmods::parts(in, &parts)) return false;
    std::set<uint32_t> on;
    for (const vmods::Part& p : parts) on.insert(p.hash);
    return std::all_of(u.parts.begin(), u.parts.end(), [&](uint32_t p) { return on.count(p) != 0; });
}

void cycleAllVariants(int dir) {
    const Vehicle v = needVehicle();
    if (!v.valid()) return;
    std::string title;
    const vvariants::Catalog cat = variantsFor(v, &title);
    if (cat.entries.empty()) {
        return util::notify(i18n::tr("%s: no factory variants or presets listed").c_str(), title.c_str());
    }
    const int curIdx = vvariants::findPresetIndex(cat.entries, currentVariantOf(v, cat));
    const int nextIdx = vvariants::nextVariantIndex(int(cat.entries.size()), curIdx, dir);
    applyVariantPreset(v, cat.entries[size_t(nextIdx)], nextIdx, int(cat.entries.size()));
}

// Factory Looks: a factory version's paint, livery, stickers and signs, on the vehicle you're in. A look like the APC's
// NOOSE one is no single livery: it's several paints and a second livery layer that only its preset puts together. What a
// preset wears is read off a vehicle the game builds from it, out of sight for a moment, once per preset.
std::unordered_map<uint32_t, std::vector<uint32_t>> g_lookItems;

bool readLook(const Vehicle& v, uint32_t preset) {  // worker fiber
    if (g_lookItems.count(preset)) return true;
    const Vector3 at = game::coords(v);
    Vehicle temp;
    if (!vpresets::canSpawnFromPreset()) {  // the plain model with the preset on, and its look read slot by slot
        const uint64_t key = game::modelOf(v);
        game::loadModel(key, 3000);
        const bool made = game::createHelperVehicle(key, game::vec(at.x, at.y, at.z + 18.f), game::heading(v), &temp);
        game::releaseModel(key);
        if (!made || !game::exists(temp)) return false;
        ENTITY::SET_ENTITY_VISIBLE(temp, FALSE);
        ENTITY::SET_ENTITY_COLLISION(temp, FALSE, FALSE, FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(temp, TRUE);
        for (int f = 0; f < 3 && game::exists(temp); ++f) WAIT(0);  // its parts are set up in its first frames
        vpresets::apply(temp, preset);
        for (int f = 0; f < 30 && game::exists(temp); ++f) WAIT(0);  // the game swaps them over the next ones
        std::vector<uint32_t> look, last;
        bool read = false;
        for (int n = 0, same = 0; n < 20 && same < 3 && game::exists(temp); ++n) {
            vshop::forgetCar();
            look.clear();
            for (uint32_t slot : vshop::knownSlots()) {
                if (!vshop::lookSlot(slot)) continue;
                const int64_t item = vshop::readSlot(temp, slot);
                read = read || item >= 0;
                if (item > 0) look.push_back(uint32_t(item));
            }
            same = n && look == last ? same + 1 : 0;
            last = look;
            for (int f = 0; f < 3; ++f) WAIT(0);
        }
        cleanupReplacedVehicle(temp);
        vshop::forgetCar();
        if (!read) return false;
        g_lookItems[preset] = std::move(look);
        return true;
    }
    if (!vpresets::spawnFromPreset(preset, game::modelOf(v), game::vec(at.x, at.y, at.z + 18.f), game::heading(v), v, &temp))
        return false;
    ENTITY::SET_ENTITY_VISIBLE(temp, FALSE);
    ENTITY::SET_ENTITY_COLLISION(temp, FALSE, FALSE, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(temp, TRUE);
    std::vector<uint32_t> items;
    int same = 0;
    for (int f = 0; f < 90 && same < 10 && game::exists(temp); ++f) {  // until its list stops growing
        WAIT(0);
        vmods::Info in;
        std::vector<vmods::Part> parts;
        if (!vmods::inspect(Entity(temp), &in) || !vmods::parts(in, &parts) || parts.empty()) continue;
        same = parts.size() == items.size() ? same + 1 : 0;
        items.clear();
        for (const vmods::Part& p : parts) items.push_back(p.hash);
    }
    cleanupReplacedVehicle(temp);
    if (items.empty()) return false;
    g_lookItems[preset] = std::move(items);
    return true;
}

void applyLook(const Vehicle& v, const vvariants::Entry& e) {
    jobs::post("Applying a factory look", [v, e] {
        if (!game::exists(v)) return;
        if (!readLook(v, e.preset)) {
            util::log("variants: look of preset 0x%08X couldn't be read", e.preset);
            return util::notify(i18n::tr("Couldn't read the look of %s").c_str(), e.label.c_str());
        }
        if (!game::exists(v)) return;
        std::vector<std::pair<uint32_t, uint32_t>> want;  // slot, item; the preset's own order
        std::set<uint32_t> slots;
        for (uint32_t item : g_lookItems[e.preset]) {
            const uint32_t slot = vshop::slotOf(item);
            if (slot && vshop::lookSlot(slot) && slots.insert(slot).second) want.push_back({slot, item});
        }
        if (want.empty()) return util::notify(i18n::tr("%s has no paint or livery of its own").c_str(), e.label.c_str());
        std::string list;
        for (const auto& w : want) list += util::fmt(" %s=%s(%08X)", vshop::slotName(w.first).c_str(), vshop::partName(w.second).c_str(), w.second);
        util::log("variants: look of %s (preset 0x%08X):%s", e.label.c_str(), e.preset, list.c_str());
        // Off first: what this look doesn't have. Then its own, twice: a factory paint can set the colours under it.
        for (uint32_t slot : vshop::knownSlots())
            if (vshop::lookSlot(slot) && !slots.count(slot) && vshop::readSlot(v, slot) > 0) vshop::fit(v, slot, 0, true);
        for (int pass = 0; pass < 2; ++pass) {
            for (const auto& w : want) vshop::fit(v, w.first, w.second, true);
            for (int f = 0; f < 15 && game::exists(v); ++f) WAIT(0);
            if (!game::exists(v)) return;
        }
        int on = 0;
        for (const auto& w : want) on += vshop::readSlot(v, w.first) == int64_t(w.second) ? 1 : 0;
        util::log("variants: look of %s: %d of %zu parts on", e.label.c_str(), on, want.size());
        util::notify(i18n::tr("%s look: %d of %d parts on").c_str(), e.label.c_str(), on, int(want.size()));
        ui::refresh();
    });
}

int g_variantsMenu = -1;
int g_variantLiveriesMenu = -1;

// Preview (0.15.0): the highlighted vehicle, see-through and turning slowly straight ahead of you. In Variants &
// Presets (and the Look rows) it's the version, built whole from its preset; in the Spawner's lists (Versions, Favorites
// and Search All too) what the row would spawn. Where the game can't build one whole, it's made as the Spawner's are, the plain model with the
// preset put on; the few presets that take the body off (vpresets::bodyless) have none there. Nothing touches it, and it goes with the row, the page or the menu.
bool g_ghostVariants = true, g_ghostSpawner = true, g_ghostCamera = true;
int g_ghostOpacity = 70;
struct GhostAsk {
    uint64_t row = 0;     // stands for the row, 0: nothing to show
    uint64_t key = 0;     // its model
    uint32_t preset = 0;  // a variant: built from this
    std::string setup;    // a Spawner row: its version, as the Spawner puts it on
    int own = 0;          // a variant of yours: its parts go on after
};
uint64_t g_ghostRow = 0;   // what g_ghost shows
float g_ghostTurn = 0.f;
float g_previewGround = 0.f;  // the ground under it (previewSpot)
uint64_t g_rowsModel = 0;  // the model the variant rows below are for
std::map<int, uint32_t> g_variantRows, g_lookRows;  // row -> the preset it stands for
std::map<int, vsaved::UserVariant> g_ownRows;       // row -> the variant of yours it stands for
std::map<int, std::string> g_versionRows;           // Versions: row -> "key|setup", as a Spawner row's thing

void ghostLook(const Vehicle& v) {
    const int pct = std::max(10, std::min(100, g_ghostOpacity));
    if (pct >= 100) ENTITY::RESET_ENTITY_ALPHA(v);
    else ENTITY::SET_ENTITY_ALPHA(v, pct * 255 / 100, FALSE);
}

GhostAsk ghostWanted(int off = 0) {  // off: the row that many further down
    if (!ui::isOpen()) return {};
    const int page = ui::currentMenu(), sel = ui::selected() + off;
    if (page < 0 || sel < 0 || sel >= int(ui::get(page).items.size())) return {};
    const Entity ref = game::mover();
    if (!game::exists(ref)) return {};
    GhostAsk a;
    if (page == g_variantsMenu || page == g_variantLiveriesMenu) {
        if (const auto mine = g_ownRows.find(sel); page == g_variantsMenu && mine != g_ownRows.end()) {
            const Vehicle in = game::vehicle();
            if (!g_ghostVariants || !vpresets::canPreview() || !game::exists(in) || game::modelOf(in) != g_rowsModel) return {};
            a.key = g_rowsModel;
            a.row = 0x4000000000000000ull | uint32_t(mine->second.id);  // never a preset's 32 bits, nor a Spawner row's
            a.own = mine->second.id;
            if (vpresets::canSpawnFromPreset()) a.preset = mine->second.preset;
            return a;
        }
        const auto& rows = page == g_variantsMenu ? g_variantRows : g_lookRows;
        const auto it = rows.find(sel);
        const Vehicle v = game::vehicle();
        if (!g_ghostVariants || it == rows.end() || !vpresets::canPreview()) return {};
        if (!game::exists(v) || game::modelOf(v) != g_rowsModel) return {};
        a.key = g_rowsModel;
        a.row = it->second;
        if (vpresets::canSpawnFromPreset()) a.preset = it->second;
        else if (vpresets::bodyless(it->second)) return {};
        else a.setup = util::fmt("preset=0x%08X", it->second);
        return a;
    }
    if (!g_ghostSpawner) return {};
    std::string id;
    if (page == g_versionsMenu) {
        const auto it = g_versionRows.find(sel);
        if (it != g_versionRows.end()) id = it->second;
    } else {
        const ui::Item& it = ui::get(page).items[size_t(sel)];
        if (it.thing && it.thing->kind == "vehicle" && it.badge != ui::Badge::NA) id = it.thing->id;
    }
    const size_t bar = id.find('|');
    if (bar == std::string::npos) return {};
    a.key = strtoull(id.substr(0, bar).c_str(), nullptr, 16);
    static uint64_t s_key = 0;
    static bool s_train = false;
    if (a.key != s_key) s_key = a.key, s_train = game::modelIsTrain(a.key);
    if (s_train) return {};  // no preview: the game refuses them off their rails, and crashed when asked again
    a.setup = id.substr(bar + 1);
    a.row = uint64_t(std::hash<std::string>{}(id)) | (1ull << 63);  // never a preset's 32 bits
    return a;
}

void ghostRemove() {  // worker fiber
    const Vehicle old = g_ghost;
    g_ghost = Vehicle{};
    g_ghostRow = 0;
    cleanupReplacedVehicle(old);
}

// Built overhead, out of sight, where it can't push anything; brought down once it's finished and untouchable.
bool ghostBuild(const GhostAsk& a, Vehicle* out) {  // worker fiber
    const Entity ref = game::mover();
    const Vector3 at = game::coords(ref);
    const Vector3 up = game::vec(at.x, at.y, at.z + 18.f);
    bool ok = false;
    if (a.preset) {
        ok = vpresets::spawnFromPreset(a.preset, a.key, up, game::heading(ref), game::vehicle(), out);
    }
    const bool built = ok;
    if (!ok && (!a.preset || a.own) && (game::modelValid(a.key) || game::modelIsVehicle(a.key))) {
        game::requestModel(a.key);  // looked at every frame, and only while it's still the row you're on (ghostTick asked already)
        for (const double until = util::now() + 3.0; !game::modelLoaded(a.key) && util::now() < until && ghostWanted().row == a.row;) WAIT(0);
        for (int go = 0; go < 2 && !ok && ghostWanted().row == a.row && game::modelLoaded(a.key); ++go) {
            if (go) {  // refused: once more, a moment later
                if (!vspawn::lastRefused()) break;
                WAIT(250);
                if (ghostWanted().row != a.row || !game::modelLoaded(a.key)) break;
            }
            ok = game::createHelperVehicle(a.key, up, game::heading(ref), out);
        }
        game::releaseModel(a.key);
    }
    if (!ok || !game::exists(*out)) return false;
    ENTITY::SET_ENTITY_VISIBLE(*out, FALSE);
    ENTITY::SET_ENTITY_COLLISION(*out, FALSE, FALSE, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(*out, TRUE);
    ENTITY::SET_ENTITY_INVINCIBLE(*out, TRUE);
    if (!a.setup.empty()) applySetup(*out, a.key, a.setup, "preview", true);
    if (a.own) {
        vsaved::dress(*out, a.own, built, true);
        vshop::forgetCar();
    }
    return game::exists(*out);
}

// Where you look: the way across (as a heading), how steeply up or down, and the camera itself. false: no camera near you to go by.
bool lookingAt(const Vector3& me, float* face, float* pitch, Vector3* cam) {
    const bool own = CAM::IS_GAMEPLAY_CAM_RENDERING() != FALSE;  // else a mod's or the game's own: first person, a photo
    *cam = own ? CAM::GET_GAMEPLAY_CAM_COORD() : CAM::GET_FINAL_RENDERED_CAM_COORD();
    const Vector3 d = game::rotToDir(own ? CAM::GET_GAMEPLAY_CAM_ROT(2) : CAM::GET_FINAL_RENDERED_CAM_ROT(2));
    const float flat = std::hypot(d.x, d.y);
    if (!std::isfinite(flat) || flat < 0.01f || !(std::hypot(cam->x - me.x, cam->y - me.y) < 40.f)) return false;
    *face = std::atan2(-d.x, d.y);
    *pitch = std::atan2(d.z, flat);
    return true;
}

// Where it stands, every frame it shows: where the camera looks (or straight ahead of you), on foot or in a car, further out the
// bigger it is, and with room to see it past your own vehicle. Look up and it rises; it never sinks below the ground, and follows the
// slope ahead (a roof or a drop isn't one).
}  // namespace
int previewOpacity() { return std::max(10, std::min(100, g_ghostOpacity)); }
Vector3 previewSpot(double now, bool fresh, float halfLen, float halfWid, float bottom) {
    static Footprint s_mine;
    static double s_last = 0, s_nextLook = 0;
    static float s_face = 0.f, s_rise = 0.f, s_riseTo = 0.f, s_gap = 1.5f, s_up = 0.f;
    const float dt = float(std::max(0.0, std::min(0.1, now - s_last)));
    s_last = now;
    const Entity ref = game::mover();
    const bool look = fresh || now >= s_nextLook;
    if (look) {
        s_nextLook = now + 0.1;
        const Vehicle mine = game::vehicle();
        s_mine = mine.valid() ? footprint(game::modelOf(mine)) : Footprint{0.5f, 0.5f, 1.0f};
        s_gap = mine.valid() ? 4.f : 1.5f;
    }
    const Vector3 at = game::coords(ref);
    const float reach = std::hypot(halfLen, halfWid);
    float h = game::heading(ref), pitch = 0.f;
    Vector3 cam;
    const bool camera = g_ghostCamera && lookingAt(at, &h, &pitch, &cam);
    const float k = 1.f - std::exp((camera ? -14.f : -8.f) * dt);
    if (fresh) s_face = h;
    else s_face += std::remainder(h - s_face, 6.2831853f) * k;
    const float away = s_mine.halfLen + s_gap + reach + 0.6f * std::max(0.f, reach - 4.f);
    pitch = std::max(-1.05f, std::min(1.05f, pitch));
    const float ahead = away * std::cos(std::max(0.f, pitch));  // as far from you when it's above
    const float x = at.x - std::sin(s_face) * ahead, y = at.y + std::cos(s_face) * ahead;
    const float base = at.z - s_mine.bottom;
    if (look) {
        float ground = base;
        if (!game::groundZ(game::vec(x, y, 0.f), &ground) || std::fabs(ground - base) > 1.5f + 0.25f * ahead) ground = base;
        s_riseTo = ground - base;
    }
    s_rise = fresh ? s_riseTo : s_rise + (s_riseTo - s_rise) * k;
    // How far off the ground the middle of the view is there.
    const float mid = camera ? cam.z + std::tan(pitch) * std::hypot(x - cam.x, y - cam.y) : base;
    const float up = std::max(0.f, mid - (base + s_rise + bottom));
    s_up = fresh ? up : s_up + (up - s_up) * k;
    g_previewGround = base + s_rise;
    return game::vec(x, y, base + s_rise + s_up + bottom);
}
namespace {
uint64_t g_ghostKey = 0;  // its model
void ghostPlace(double now, bool fresh) {
    if (!game::exists(game::mover())) return;
    const Footprint fp = footprint(g_ghostKey);
    game::teleport(g_ghost, previewSpot(now, fresh, fp.halfLen, fp.halfWid, fp.bottom));
    ENTITY::SET_ENTITY_HEADING(g_ghost, g_ghostTurn);
}

// Placement > At the Preview: on the ground where the preview is, turned as it is; with none on show, where one would be.
bool previewedSpot(uint64_t key, Spot* out) {
    if (!game::exists(game::mover())) return false;
    if (g_ghost.valid() && game::exists(g_ghost) && g_ghostRow && g_ghostKey == key) {
        *out = Spot{game::coords(g_ghost), g_ghostTurn, g_previewGround, true};
        return true;
    }
    const Footprint fp = footprint(key);
    const Vector3 at = previewSpot(util::now(), true, fp.halfLen, fp.halfWid, fp.bottom);
    *out = Spot{at, game::heading(game::mover()), g_previewGround, true};
    return true;
}

void ghostMake(const GhostAsk& a) {  // worker fiber
    if (ghostWanted().row != a.row) return;  // moved on while this waited its turn
    Vehicle v;
    if (!ghostBuild(a, &v)) {
        if (ghostWanted().row != a.row) return;
        g_ghostPick.failed = a.row;
        util::log("preview: model 0x%016llX, preset 0x%08X: the game didn't make it", (unsigned long long)a.key, a.preset);
        return;
    }
    if (ghostWanted().row != a.row) return cleanupReplacedVehicle(v);
    if (!g_ghost.valid()) g_ghostTurn = game::heading(game::mover()) + 2.4f;
    const Vehicle before = g_ghost;
    g_ghost = v, g_ghostRow = a.row, g_ghostKey = a.key;
    ghostPlace(util::now(), true);
    ghostLook(v);
    ENTITY::SET_ENTITY_VISIBLE(v, TRUE);
    if (before.valid()) cleanupReplacedVehicle(before);
}

// The highlighted row's model starts streaming in at once, not when its turn comes; once its preview is there, so does the
// next row's, the way you're going.
void ghostAhead(const GhostAsk& want) {
    static uint64_t s_row = 0, s_asked[2] = {};
    static int s_sel = -1, s_way = 1;
    static bool s_next = false;
    auto ask = [](int i, uint64_t key) {
        if (key == s_asked[i]) return;
        if (s_asked[i] && s_asked[i] != s_asked[1 - i]) game::releaseModel(s_asked[i]);
        s_asked[i] = key;
        if (key && (game::modelValid(key) || game::modelIsVehicle(key))) game::requestModel(key);
    };
    if (want.row != s_row) {
        const int sel = ui::selected();
        if (sel != s_sel) s_way = sel < s_sel ? -1 : 1;
        s_row = want.row, s_sel = sel, s_next = false;
        ask(0, want.key);
        if (!want.row) ask(1, 0);
    } else if (want.row && !s_next && g_ghostRow == want.row) {
        s_next = true;
        ask(1, ghostWanted(s_way).key);
    }
}

void ghostTick(double now) {
    static double s_last = 0, s_nextLook = 0;
    const float dt = float(std::max(0.0, std::min(0.1, now - s_last)));
    s_last = now;
    GhostAsk want = ghostWanted();
    if (want.row != g_ghostSkip) g_ghostSkip = 0;
    else want = {};
    if (g_ghost.valid() && !game::exists(g_ghost)) g_ghost = Vehicle{}, g_ghostRow = 0;
    if (g_ghost.valid()) {
        g_ghostTurn = std::fmod(g_ghostTurn + 0.45f * dt, 6.2831853f);
        if (want.row) ghostPlace(now, false);
        if (!want.row) ENTITY::SET_ENTITY_VISIBLE(g_ghost, FALSE);  // gone for you at once, whatever the worker is doing
        else if (now >= s_nextLook) s_nextLook = now + 0.25, ENTITY::SET_ENTITY_VISIBLE(g_ghost, TRUE), ghostLook(g_ghost);
    }
    ghostAhead(want);
    g_ghostPick.settle = 0.1;
    const auto todo = g_ghostPick.step(now, want.row, g_ghostRow, jobs::busy());
    if (todo == ghost_pick::Do::Nothing) return;
    const bool make = todo == ghost_pick::Do::Make;
    jobs::post("Vehicle preview", [make, want] {
        if (make) ghostMake(want);
        else ghostRemove();
    });
}

int g_liveryShow = vvariants::kShowFactory;  // Liveries & Factory Paints > Show

int buildVariantLiveriesMenu() {
    if (g_variantLiveriesMenu >= 0) return g_variantLiveriesMenu;
    g_variantLiveriesMenu = ui::create("Liveries & Factory Paints", "vehicle_variants");
    ui::get(g_variantLiveriesMenu).rebuild = [](ui::Menu& m) {
        g_lookRows.clear();
        // First, in a vehicle or not: Remember Options puts it back when the session starts.
        m.list("Show", &g_liveryShow, {"Factory", "Mod Shop", "All"},
               "Factory: what this model's own versions spawn with in the game files. Mod Shop: what only a shop puts on it. "
               "What's on the vehicle now always shows.",
               [] { ui::refresh(); })
            .saveAs("Variant Liveries Show");
        const Vehicle v = game::vehicle();
        if (!game::exists(v)) {
            m.info("Get in a Vehicle First", "Sit in a vehicle to browse its liveries and factory paints across all kits.");
            return;
        }
        const uint32_t kSlots[] = {
            util::joaat("livery"),
            util::joaat("livery_layer_2"),
            util::joaat("manufacturer_paint"),
            util::joaat("manufacturer_paint_type"),
        };
        const uint64_t modelKey = game::modelOf(v);
        const models::Model* model = models::find(models::VEHICLES, modelKey);
        const vmods::PresetParts& worn = vmods::presetPartsOf(modelKey);
        vvariants::PartFacts facts;
        facts.allRead = worn.all();
        std::vector<uint32_t> liveKits;  // vehicle_parts.txt misses some (a NOOSE kit): the game's own count too
        vmods::modelKits(modelKey, &liveKits);
        facts.oneKit = model && vshop::kitsOf(model->name).size() == 1 && liveKits.size() == 1;

        struct Row { uint32_t item; vvariants::Origin origin; };
        struct Section { uint32_t slot; int64_t current; std::vector<Row> rows; };
        std::vector<Section> sections;
        int found = 0, shown = 0, unsure = 0;
        for (uint32_t slot : kSlots) {
            Section s{slot, vshop::readSlot(v, slot), {}};
            std::vector<vshop::ModelPart> parts = vshop::partsForModelSlot(v, slot, &facts.listKnown);
            const uint32_t fitted = s.current > 0 ? uint32_t(s.current) : 0;
            if (fitted && std::none_of(parts.begin(), parts.end(), [fitted](const vshop::ModelPart& p) { return p.item == fitted; }))
                parts.insert(parts.begin(), vshop::ModelPart{fitted, false});
            for (const vshop::ModelPart& p : parts) {
                facts.onPreset = worn.items.count(p.item) > 0;
                facts.listed = p.listed;
                facts.sold = vshop::named(p.item) && !vvariants::isTableName(vshop::partName(p.item));
                const vvariants::Origin o = vvariants::originOf(facts);
                ++found;
                if (!vvariants::originShown(g_liveryShow, o, p.item == fitted)) continue;
                unsure += o == vvariants::Origin::Unsure ? 1 : 0;
                ++shown;
                s.rows.push_back({p.item, o});
            }
            if (!s.rows.empty()) sections.push_back(std::move(s));
        }
        int looks = 0;
        if (g_liveryShow != vvariants::kShowShop && vpresets::canPreview()) {
            const vvariants::Catalog cat = variantsFor(v);
            for (const vvariants::Entry& e : cat.entries) {
                m.action(util::fmt(i18n::tr("Look: %s").c_str(), e.label.c_str()),
                         "The whole look this version leaves the factory with (paint, livery, stickers, signs), put on the vehicle "
                         "you're in. Its body, turret and other parts stay.",
                         [e] {
                             const Vehicle cur = needVehicle();
                             if (cur.valid()) applyLook(cur, e);
                         })
                    .val([] { return i18n::tr("Factory"); });
                g_lookRows[int(m.items.size()) - 1] = e.preset;
                g_rowsModel = game::modelOf(v);
                ++looks;
            }
        }
        if (unsure)
            m.info("Some Couldn't Be Sorted",
                   "The game's factory lists for this vehicle couldn't all be read. Items marked Not Sure may be factory "
                   "ones too.",
                   [unsure] { return util::fmt("%d", unsure); });

        for (const Section& s : sections) {
            const uint32_t slot = s.slot;
            const int64_t current = s.current;
            const std::string sName = vshop::slotName(slot);
            m.action(util::fmt("Clear %s", sName.c_str()),
                     util::fmt("Removes the fitted %s item from your current vehicle.", sName.c_str()),
                     [slot] {
                         const Vehicle cur = needVehicle();
                         if (cur.valid()) vshop::fit(cur, slot, 0, true);
                     })
                .val([current] { return current <= 0 ? i18n::tr("None") : std::string(); });
            for (const Row& r : s.rows) {
                const uint32_t item = r.item;
                const std::string pName = vshop::partName(item);
                const char* tag = current > 0 && uint32_t(current) == item          ? "Active"
                                  : r.origin == vvariants::Origin::Unsure          ? "Not Sure"
                                  : g_liveryShow != vvariants::kShowAll            ? ""
                                  : r.origin == vvariants::Origin::Factory         ? "Factory"
                                                                                   : "Mod Shop";
                m.action(util::fmt("%s: %s", sName.c_str(), pName.c_str()),
                         util::fmt("Applies %s (%08X) in %s across kits onto your current vehicle.",
                                   pName.c_str(), item, sName.c_str()),
                         [slot, item] {
                             const Vehicle cur = needVehicle();
                             if (cur.valid()) vshop::fit(cur, slot, item, true);
                         })
                    .val([tag] { return *tag ? i18n::tr(tag) : std::string(); });
            }
        }
        if (looks) {
            // the looks are the list
        } else if (!found) {
            m.info("No Liveries Listed",
                   "This vehicle has no separate livery or factory paint items in its mod slots.");
        } else if (!shown) {
            if (g_liveryShow == vvariants::kShowFactory)
                m.info("No Factory Ones", "None of this vehicle's own versions spawn with a separate livery or factory paint. "
                       "Set Show to Mod Shop or All to see the rest.");
            else
                m.info("No Shop-Only Ones", "Everything this vehicle can wear here also comes on one of its own versions. "
                       "Set Show to Factory or All to see it.");
        }
    };
    return g_variantLiveriesMenu;
}

int g_ownMenu = -1;
int buildOwnVariantsMenu() {  // Rename or Delete
    if (g_ownMenu >= 0) return g_ownMenu;
    g_ownMenu = ui::create("My Saved Variants", "vehicle_variants");
    ui::get(g_ownMenu).remember = false;
    ui::get(g_ownMenu).noSearch = true;
    ui::get(g_ownMenu).rebuild = [](ui::Menu& m) {
        const Vehicle v = game::vehicle();
        if (game::exists(v))
            for (const vsaved::UserVariant& u : vsaved::variantsOf(game::modelOf(v))) {
                m.action(util::fmt(i18n::tr("Rename %s").c_str(), u.name.c_str()), "Type a new name.", [u] {
                    ui::textInput(i18n::tr("New name:"), u.name, [id = u.id](const std::string& typed) {
                        if (vsaved::renameVariant(id, typed)) ui::refresh();
                    });
                });
                m.action(util::fmt(i18n::tr("Delete %s").c_str(), u.name.c_str()), "Takes it off the list for good.", [u] {
                    if (vsaved::deleteVariant(u.id)) util::notify("Deleted %s", u.name.c_str());
                    ui::refresh();
                });
            }
        if (m.items.empty()) m.info("None Saved", "Variants you save for the vehicle you're in are listed here.");
    };
    return g_ownMenu;
}

int buildVariantsMenu() {
    if (g_variantsMenu >= 0) return g_variantsMenu;
    const int liveriesPage = buildVariantLiveriesMenu(), ownPage = buildOwnVariantsMenu();
    g_variantsMenu = ui::create("Variants & Presets", "vehicle_variants");
    ui::get(g_variantsMenu).rebuild = [liveriesPage, ownPage](ui::Menu& m) {
        g_variantRows.clear();
        g_ownRows.clear();
        m.toggle("Preview", &g_ghostVariants,
                 "Shows the highlighted variant in front of your vehicle, see-through and turning slowly, before you pick it. "
                 "It moves with you. Works on the Look rows of Liveries & Factory Paints too.")
            .saveAs("Variant Preview")
            .offIf(vpresets::canPreview() ? "" : "The game version you're on can't build variants for a preview.")
            .integer("Preview Opacity", &g_ghostOpacity, 10, 100, 10, "%d%%",
                     "How solid the preview looks: 10% is barely there, 100% is a normal vehicle.")
            .saveAs("Variant Preview Opacity")
            .toggle("Preview Follows Camera", &g_ghostCamera, "The preview goes where you look: left, right, up and down. Off: it stays "
                    "straight ahead of you.")
            .saveAs("Preview Follows Camera")
            .action("Find Missing Variants",
                    "Goes through the running game's own lists for every vehicle, and the vehicles near you, for variants Kerosene's "
                    "lists don't have. What it finds is listed here for that vehicle, and in Kerosene\\variants_report.txt.",
                    [] { vfound::checkAll(); });
        const Vehicle v = game::vehicle();
        if (!game::exists(v)) {
            m.title = i18n::tr("Variants & Presets");
            m.info("Get in a Vehicle First",
                   "Sit in any vehicle (Rhino Tank, APC, police car, civilian car...) to switch its factory variant, mod kit, or department livery.");
            return;
        }
        g_rowsModel = game::modelOf(v);
        std::string title;
        perflog::Timer t("variants page");
        const vvariants::Catalog cat = variantsFor(v, &title);
        m.title = util::fmt(i18n::tr("%s — Variants").c_str(), title.c_str());

        m.toggle("Rebuild Vehicle (Working Turrets)", &g_variantRebuild,
                 "Builds the selected variant fresh in-place from the preset so APC turrets and secondary-kit bodies/lights work properly. Off: applies cosmetically onto the current car.")
            .saveAs("Variant Rebuild Vehicle")
            .noSave();

        m.link("Liveries & Factory Paints...", liveriesPage,
               "Switch individual liveries, wraps, and factory paints across all kits for this vehicle.");

        m.action("Save Current as Variant",
                 "Keeps the vehicle you're in as it is now (mod kit, paint, every part) as a variant of your own. It's listed here "
                 "whenever you're in this vehicle, marked Saved by You.",
                 [title] {
                     if (vsaved::saveVariant(game::vehicle(), title)) ui::refresh();
                 });
        const std::vector<vsaved::UserVariant> own = vsaved::variantsOf(g_rowsModel);
        for (const vsaved::UserVariant& u : own) {
            const bool on = wearing(v, u);
            m.action(u.name, util::fmt(i18n::tr("Saved by you on %s, mod kit %08X. Puts it on the vehicle you're in.").c_str(), u.when.c_str(), u.kit),
                     [u] { applyOwnVariant(u); })
                .val([on] { return i18n::tr(on ? "Saved by You, Active" : "Saved by You"); });
            if (!on) g_ownRows[int(m.items.size()) - 1] = u;
        }
        if (!own.empty()) m.link("Rename or Delete Saved Variants", ownPage, "The ones you saved for this vehicle.");

        if (cat.entries.empty()) {
            m.info("No Variants Listed",
                   "The game files list no alternate factory presets or mod kits for this vehicle.");
            return;
        }
        const uint32_t curPreset = currentVariantOf(v, cat);
        const bool kitsDiffer = vvariants::severalKits(cat.entries);
        vmods::Info in;
        const uint32_t curKit = vmods::inspect(Entity(v), &in) ? vmods::kit(in) : vpresets::kitOf(v);
        const int curIdx = vvariants::findPresetIndex(cat.entries, curPreset);
        const int total = int(cat.entries.size());
        const auto& looks = variantLooks(g_rowsModel);

        m.action("Next Variant (All Kits)",
                 "Cycles through every factory variant, mod kit, and department preset for this vehicle.",
                 [] { cycleAllVariants(+1); })
            .val([curIdx, total] {
                return curIdx >= 0 ? util::fmt("%d / %d", curIdx + 1, total) : util::fmt("%d total", total);
            })
            .action("Previous Variant (All Kits)",
                    "Switches to the previous variant across all kits for this vehicle.",
                    [] { cycleAllVariants(-1); });

        for (int i = 0; i < total; ++i) {
            const vvariants::Entry e = cat.entries[size_t(i)];
            const bool isActive = (curPreset && e.preset == curPreset);
            const bool sameKit = (kitsDiffer && !isActive && curKit && e.kit && e.kit == curKit);
            const std::string desc = e.kit
                ? util::fmt(i18n::tr("Preset %d of %d in %s (kit %08X, preset %08X). Rebuilds or applies this variant's mod kit, livery, paint, and turret/attachments.").c_str(),
                            e.indexInGroup, e.groupTotal, e.groupName.c_str(), e.kit, e.preset)
                : util::fmt(i18n::tr("Preset %d of %d in %s (preset %08X). Rebuilds or applies this variant onto your vehicle.").c_str(),
                            e.indexInGroup, e.groupTotal, e.groupName.c_str(), e.preset);
            const auto words = looks.find(e.preset);
            m.action(words == looks.end() ? e.label : e.label + ": " + words->second, desc, [e, i, total] {
                const Vehicle cur = needVehicle();
                if (cur.valid()) applyVariantPreset(cur, e, i, total);
            }).val([isActive, sameKit, kitsDiffer, e] {
                if (isActive) return i18n::tr("Active");
                if (sameKit) return i18n::tr("Current Kit");
                return kitsDiffer && e.kit ? util::fmt("Kit %08X", e.kit) : std::string();
            });
            if (!isActive) g_variantRows[int(m.items.size()) - 1] = e.preset;
        }

        m.info("Current Mod Kit",
               util::fmt(i18n::tr("%d variant(s) across %d mod kit(s) for %s.").c_str(), total, cat.kitCount, title.c_str()),
               [curKit] { return curKit ? util::fmt("%08X", curKit) : i18n::tr("(default)"); });
    };
    return g_variantsMenu;
}
}  // namespace

// Spawn by Hash (0.12.0): the Spawner's spawn (its rules: Despawn Previous, Spawn Inside, No Trackers...) by key.
void spawnKey(uint64_t key, const std::string& label) { spawn(key, label); }

void spawnWith(uint64_t key, const std::string& label, const std::string& setup, std::function<void(const Vehicle&)> then) {
    spawn(key, label, setup, std::move(then));
}

int hasTopSpeed(const Vehicle& v) { return g_topSpeed <= 0 || performance.vehicle != v ? 0 : performance.speed ? 2 : 1; }  // 1: a plane that brakes
uint32_t presetOf(const Vehicle& v) {
    for (const Version& x : g_versions) if (x.v == v) return x.preset;
    return 0;
}

std::string placementProbe(const std::string& model) {
    const std::string name = util::trim(model).empty() ? "cheetah2" : util::trim(model);
    const bool hex = name.size() > 2 && name[0] == '0' && (name[1] == 'x' || name[1] == 'X');
    const uint64_t key = hex ? strtoull(name.c_str() + 2, nullptr, 16) : util::modelKey(name);
    const Footprint fp = footprint(key);
    std::string out = util::fmt("vplace %s: %.2f x %.2f m", name.c_str(), fp.halfLen * 2, fp.halfWid * 2);
    const Vector3 at = game::coords(game::mover());
    alignas(16) float pos[8] = {};
    alignas(16) float hdg[4] = {};
    const bool node = game::nativeOk(kClosestNode) &&
                      PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(at, reinterpret_cast<Any>(pos), reinterpret_cast<Any>(hdg), 1, 3.0f, FALSE);
    out += util::fmt("; road node %s (%.1f, %.1f, %.1f) heading %.3f, %.1f m away", node ? "found" : "none", pos[0], pos[1], pos[2], hdg[0],
                     std::hypot(pos[0] - at.x, pos[1] - at.y));
    out += util::fmt("; %zu obstacles", obstacles().size());
    Spot s;
    if (findSpot(fp, false, &s))
        out += util::fmt("; spot (%.1f, %.1f, %.1f) heading %.3f, %.1f m from you", s.pos.x, s.pos.y, s.pos.z, s.heading,
                         std::hypot(s.pos.x - at.x, s.pos.y - at.y));
    else
        out += "; no clear spot";
    return out;
}

float baseHeight(const Entity& v) { return footprint(game::modelOf(v)).bottom; }

void bodyBounds(const Vehicle& v, Vector3& lo, Vector3& hi) {
    const Footprint f = footprint(game::modelOf(v));
    lo = f.lo;
    hi = f.hi;
}

int buildSpawner() {
    int id = ui::create("Vehicle Spawner", "vehicle_spawner");
    g_catMenu = ui::create("Category", "vehicle_category");
    g_searchMenu = ui::create("Search Vehicles", "vehicle_search");
    vpreview::init();  // the selected vehicle's picture beside the menu (0.13.0)
    // Favorites (0.13.0): = on a vehicle or a version of it anywhere (a category, a search, Search All) puts it on
    // Favorites > Vehicles: Enter spawns it as from its category, Right lists every version of it.
    favorites::addKind("vehicle", "Vehicles", "Your favorite vehicles and versions: Enter spawns one, Right lists its versions.",
                       [](ui::Menu& m, const std::string& id) {
        const size_t bar = id.find('|');
        if (bar == std::string::npos) return false;
        const uint64_t key = strtoull(id.substr(0, bar).c_str(), nullptr, 16);
        const std::string setup = id.substr(bar + 1);
        auto& all = models::list(models::VEHICLES);
        for (size_t i = 0; i < all.size(); ++i) {
            if (all[i].key != key || all[i].setup != setup) continue;
            const bool rej = g_showRejected;
            g_showRejected = true;  // a favorite stays listed (grayed if the game rejects it)
            const size_t before = m.items.size();
            addModelItems(m, std::vector<int>{int(i)}, "");
            g_showRejected = rej;
            return m.items.size() == before + 1;
        }
        return false;
    });
    // Search All (0.13.0): vehicles by name, spawned as from Search Vehicles (Right: every version of it).
    search::addSource("Vehicles", [](ui::Menu& m, const std::string& q) {
        std::vector<int> all(models::list(models::VEHICLES).size());
        for (size_t i = 0; i < all.size(); ++i) all[i] = int(i);
        addModelItems(m, all, q);
    }, [](const std::string& q) {
        ui::get(g_searchMenu).filter = q;
        ui::push(g_searchMenu);
    });

    ui::get(g_catMenu).rebuild = [](ui::Menu& m) {
        auto& cats = models::categories(models::VEHICLES);
        if (g_cat < 0 || g_cat >= int(cats.size())) return;
        m.title = i18n::name("category", cats[size_t(g_cat)].name, cats[size_t(g_cat)].name);
        m.action(util::fmt("Search in %s", i18n::tr(m.title).c_str()), "Filter this category by name.", [] { searchPrompt(ui::currentMenu()); });
        if (!m.filter.empty()) m.action("Clear Search", "Show the whole category again.", [] { ui::get(ui::currentMenu()).filter.clear(); ui::refresh(); });
        std::vector<int> items = cats[size_t(g_cat)].items;
        if (cats[size_t(g_cat)].name == models::kStandout) {  // 286 of them: one class of vehicle at a time, by the plain model's
            const auto classOf = [](int i) {
                const models::Model* plain = models::find(models::VEHICLES, models::list(models::VEHICLES)[size_t(i)].key);
                return plain ? plain->category : std::string();
            };
            const auto setOf = [](int i) { return standout::setOf(vpresets::decode(models::list(models::VEHICLES)[size_t(i)].setup).preset); };
            // Two filters that work together: each offers only what the other leaves, so no choice is empty.
            static int s_class = 0, s_set = 0;  // the rows' choices, looked up again each time: what they offer changes
            static std::vector<std::string> s_classes;
            static std::vector<int> s_sets;
            std::map<std::string, int> perClass;
            std::map<int, int> perSet;
            for (int i : items) {
                if (!shown(models::list(models::VEHICLES)[size_t(i)])) continue;
                const std::string c = classOf(i);
                const int s = setOf(i);
                if (g_standoutSet == kAnySet || s == g_standoutSet) ++perClass[c];
                if (g_standoutClass.empty() || c == g_standoutClass) ++perSet[s];
            }
            s_classes = {""}, s_class = 0;
            std::vector<std::string> names{i18n::tr("All")};
            for (const models::Category& c : cats) {
                if (c.name == models::kStandout || !perClass.count(c.name)) continue;
                if (c.name == g_standoutClass) s_class = int(s_classes.size());
                s_classes.push_back(c.name), names.push_back(util::fmt("%s (%d)", i18n::name("category", c.name, c.name).c_str(), perClass[c.name]));
            }
            m.list("Class", &s_class, names, "Show the standout vehicles of one class only.", [] { g_standoutClass = s_classes[size_t(s_class)], ui::refresh(); }).noSave();
            s_sets = {kAnySet}, s_set = 0;
            names = {i18n::tr("All")};
            const auto offer = [&](int s, const std::string& name) {
                if (!perSet.count(s)) return;
                if (s == g_standoutSet) s_set = int(s_sets.size());
                s_sets.push_back(s), names.push_back(util::fmt("%s (%d)", name.c_str(), perSet[s]));
            };
            for (int s = 0; s < int(std::size(standout::kSets)); ++s) offer(s, i18n::tr(standout::kSets[s]));
            offer(-1, i18n::tr("Not in the Game's Log"));
            m.list("Category", &s_set, names, "The game's own categories, as in its Stats > Progress > Vehicles > Standout. Works together with Class.",
                   [] { g_standoutSet = s_sets[size_t(s_set)], ui::refresh(); }).noSave().markNew("0.15.0");
            items.erase(std::remove_if(items.begin(), items.end(), [&](int i) {
                return (!g_standoutClass.empty() && classOf(i) != g_standoutClass) || (g_standoutSet != kAnySet && setOf(i) != g_standoutSet);
            }), items.end());
        }
        addModelItems(m, items, m.filter);
    };
    ui::get(g_searchMenu).rebuild = [](ui::Menu& m) {
        m.action("Search...", "Type part of a model name, e.g. \"dom\" for every Dominator.", [] { searchPrompt(g_searchMenu); })
            .val([] { return ui::get(g_searchMenu).filter.empty() ? i18n::tr("(type)") : "\"" + ui::get(g_searchMenu).filter + "\""; });
        if (ui::get(g_searchMenu).filter.empty()) return;
        std::vector<int> all(models::list(models::VEHICLES).size());
        for (size_t i = 0; i < all.size(); ++i) all[i] = int(i);
        addModelItems(m, all, m.filter);
    };

    // Versions (0.11.1): every kit of a model and every preset of each, from the game files (data\vehicle_parts.txt). A
    // kit is a version the game sells (Police Lowline, Stanier G2 Taxi...); its presets differ by paint, trim, livery or
    // department. Reached with Right on any vehicle in the lists.
    g_versionsMenu = ui::create("Versions", "vehicle_spawner");
    ui::get(g_versionsMenu).remember = false;
    ui::get(g_versionsMenu).rebuild = [](ui::Menu& m) {
        g_versionRows.clear();
        const models::Model* mm = models::find(models::VEHICLES, g_versionsKey);
        if (!mm) { m.info("No vehicle", "Press Right on a vehicle in the Spawner's lists."); return; }
        const std::string title = models::vehicleName(g_versionsKey).empty() ? models::vehicleName(*mm) : models::vehicleName(g_versionsKey);
        m.title = title;
        const uint64_t key = g_versionsKey;
        m.pagePicture = {"base_vehicle", key, title};
        const std::string modelName = mm->name;
        m.action(util::fmt(i18n::tr("%s (as the game makes it)").c_str(), title.c_str()), "The plain vehicle: the game picks its "
                 "paint and trim.", [key, title] { spawn(key, title); });
        const std::string idKey = util::fmt("%016llX|", (unsigned long long)key);
        g_versionRows[int(m.items.size()) - 1] = idKey;
        const std::vector<vshop::Kit>& kits = vshop::kitsOf(modelName);
        int total = 0;
        for (size_t k = 0; k < kits.size(); ++k) {
            const vshop::Kit& kit = kits[k];
            if (kit.presets.empty()) continue;
            std::string name = kit.name.empty() ? util::fmt(i18n::tr("%s (Version %d)").c_str(), title.c_str(), int(k) + 1) : kit.name;
            if (k > 0 && name == title) name = util::fmt(i18n::tr("%s (Version %d)").c_str(), title.c_str(), int(k) + 1);
            for (size_t p = 0; p < kit.presets.size(); ++p) {
                const std::string label = kit.presets.size() == 1 ? name : util::fmt("%s %d", name.c_str(), int(p) + 1);
                const std::string setup = vpresets::encode([&] { vpresets::Setup s; s.name = label; s.preset = kit.presets[p]; return s; }());
                m.action(label, util::fmt(i18n::tr("Preset %d of %d on this version's kit (%08X): the game's own paint, trim, livery and "
                         "parts for it.").c_str(), int(p) + 1, int(kit.presets.size()), kit.kit), [key, label, setup] { spawn(key, label, setup); });
                g_versionRows[int(m.items.size()) - 1] = idKey + setup;
                ++total;
            }
        }
        if (!total) m.info("No presets", "The game files list no presets for this vehicle: it has only the plain version.");
    };

    ui::get(id).rebuild = [](ui::Menu& m) {
        m.toggle("Spawn Inside", &g_spawnInside, "Puts you in the driver's seat as soon as it spawns. Off: it "
                 "appears in the nearest clear spot ahead.")
            .toggle("Preview", &g_ghostSpawner, "Shows the highlighted vehicle in front of you, see-through and turning "
                    "slowly, before you spawn it. It moves with you. Works in Versions, Favorites and Search All too.")
            .saveAs("Spawner Preview")
            .integer("Preview Opacity", &g_ghostOpacity, 10, 100, 10, "%d%%",
                     "How solid the preview looks: 10% is barely there, 100% is a normal vehicle.")
            .saveAs("Variant Preview Opacity")
            .rememberUnder("vehicle_variants")  // one value, on two pages
            .toggle("Preview Follows Camera", &g_ghostCamera, "The preview goes where you look: left, right, up and down. Off: it stays "
                    "straight ahead of you.")
            .saveAs("Preview Follows Camera")
            .rememberUnder("vehicle_variants")
            .toggle("Despawn Previous", &g_despawnPrev, "One spawned vehicle at a time: the last one is deleted when "
                    "you spawn another (you're moved over if you're in it). Off: they stay, up to the Spawn Limit.")
            .list("Placement", &g_place, {"Beside You", "On the Road", "At the Preview"},
                  "Where a vehicle goes when you spawn it. Beside You: the nearest clear spot. On the Road: the closest road, facing traffic "
                  "(a boat goes beside you). At the Preview: where the preview is.")
            .toggle(i18n::tr("No Trackers"), &vtrackers::enabled(), i18n::tr("Spawned vehicles come without a "
                    "tracker. If one won't come off, you get a tracker-free version (paint may differ). Remove "
                    "Tracker does it for the car you're in."))
            .saveAs("No Trackers")
            .toggle("No Key Needed", &vnokey::enabled(), "Spawned vehicles start without the Key Cloner, at any "
                    "point in the story: no \"Clone Key\", the engine just starts.")
            .action("My License Plate", "Up to 8 letters and numbers, on every vehicle you spawn from here or from Saved Vehicles. Only a new one can get it, not one "
                    "that's already there. The plate's logo sits in the middle: with two spaces there (ABC  123) it reads best. Right: no plate of your own.", [] {
                ui::textInput(i18n::tr("License plate (up to 8 letters and numbers):"), g_plate, [](const std::string& typed) {
                    if (!setPlate(typed)) return util::notify("A license plate has up to 8 letters, numbers and spaces");
                    settingsm::save();
                    if (g_plate.empty()) util::notify("No license plate of your own");
                    else util::notify(i18n::tr("The next vehicle you spawn has the plate %s").c_str(), g_plate.c_str());
                });
            })
            .val([] { return g_plate.empty() ? i18n::tr("(the game's)") : g_plate; })
            .right([] { setPlate(""); settingsm::save(); }, "Clear")
            .markNew("0.15.0")
            .offIf(vhx::why(vhx::Feature::Plates))
            .integer("Spawn Limit", &g_limit, 2, 50, 1, "%d", "With Despawn Previous off: how many spawned vehicles "
                     "are kept. The oldest goes first (never the one you're in).")
            .action("Delete Last Spawned", "Remove the last vehicle you spawned.", [] { deleteVehicleJob(g_last, g_lastName); })
            .val([] { return game::exists(g_last) ? g_lastName : std::string(); })
            .action("Delete All Spawned", "Remove every vehicle this spawner made that's still in the world.", [] { deleteAllSpawned(); })
            .val([] { return g_spawned.empty() ? std::string() : util::fmt("%zu", g_spawned.size()); })
            .link("Search All Vehicles", g_searchMenu, "Find any vehicle by name.")
            .action("Spawn by Model Name...",
                    "Type a model name exactly as in the game files (e.g. banshee), or a 64-bit key (0x...).", [] {
                ui::textInput("Model name or 0x key:", "", [](const std::string& typed) {
                    std::string s = util::trim(typed);
                    if (s.empty()) return;
                    bool hex = s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X');
                    spawn(hex ? strtoull(s.c_str() + 2, nullptr, 16) : util::modelKey(s), s);  // label: exactly as typed
                });
            })
            .action(i18n::tr("Add Current Vehicle to List"), i18n::tr("Sit in any vehicle (a police car, a mission "
                    "car...) and press this: its model and version are saved under Captured with your name, so you "
                    "can spawn it any time."), [] { captureCurrent(); });
        auto& cats = models::categories(models::VEHICLES);
        for (size_t c = 0; c < cats.size(); ++c) {
            int n = visibleCount(cats[c]);
            if (n == 0) continue;
            int ci = int(c);
            const bool standout = cats[c].name == models::kStandout;
            m.link(i18n::name("category", cats[c].name, cats[c].name), g_catMenu,
                   standout ? util::fmt("%d one-of-a-kind vehicles the game hides around Leonida, each with its own paint and parts. Select one to spawn it.", n)
                            : util::fmt("%d vehicles. Select one to spawn it.", n), [ci] {
                 g_cat = ci;
                 g_standoutClass.clear(), g_standoutSet = kAnySet;
                 ui::get(g_catMenu).filter.clear();
             })
                .val([n] { return util::fmt("%d", n); });
            if (standout) m.markNew("0.15.0");
        }
        m.toggle("Vehicle Pictures", vpreview::enabled(), "Shows the selected vehicle's own picture from the game in "
                 "a card at the top right of the screen. Read from the game's files; nothing downloaded. Same as Settings > "
                 "Appearance > Picture Previews.", [] { settingsm::save(); })
            .noSave()
            .markNew("0.13.0");
        m.toggle("Show Rejected Models", &g_showRejected, "Also list names the game rejected (for research: they can't spawn).", [] { ui::refresh(); })
            .info("Models Checked", "Vehicles are checked in the background against the running game.",
                  [] { return util::fmt("%d / %zu", models::checked(models::VEHICLES), models::list(models::VEHICLES).size()); });
    };
    return id;
}

// #211: Drivetrain & Sound drives a car's gearbox only in road vehicles (not boats, aircraft or trains).
bool drivetrainSupported(uint64_t model) { return roadVehicle(model); }

const std::string& plate() { return g_plate; }
bool setPlate(const std::string& typed) { return tune::plate(typed, &g_plate); }

// Turn Everything Off, Reset Kerosene and Unload Kerosene (0.14.1): Indestructible and Auto Repair off and the car
// Indestructible protected given back (#266, #275); Engine Power and Top Speed Boost back to stock and taken off the
// car they were on (Daniel210191's pull request #320).
void reset() {
    g_god = false;
    g_autoRepair = g_alwaysClean = false;
    unguard();
    g_power = g_topSpeed = 0;
    performance.clear();
    vtuner::off();
    siren::trafficOff();
}

int buildOptions() {
    static const bool s_unloadHandler = util::onPluginUnload(&unloadNow);  // 0.14.1: see unguard (#275)
    (void)s_unloadHandler;
    // 0.11.0: Vehicle (was Vehicle Options). The two things reached for in a hurry on top, then a page per kind of
    // thing: Auto Drive, what a mod shop changes (Vehicle Modifications: paint, presets, the tracker, nitrous), how it
    // drives (Performance), Vehicle Jump, keeping it in one piece, fuel and keys, the Speedometer. The pages split off
    // keep their rows' remembered values under vehicle_options.
    int id = ui::create("Vehicle", "vehicle_options");
    const int drivetrain = drive::buildMenu();
    const int speedo = speedometer::buildMenu();
    const int shop = vshop::buildMenu();
    const int wheels = vshop::wheelsMenu();
    const int saved = vsaved::buildMenu();
    const int variants = buildVariantsMenu();
    const int room3d = showroom::carMenu(saved);
    const int autoDrive = vautodrive::buildMenu();
    const int perfM = ui::create("Performance", "vehicle_performance");
    const int jumpM = ui::create("Vehicle Jump", "vehicle_jump");
    const int flyM = ui::create("Flying Car", "flying_car");
    noclip::solidRows(ui::get(flyM));
    const int protM = ui::create("Protection & Repair", "vehicle_protection");
    const int fuelM = ui::create("Fuel & Keys", "vehicle_fuel");
    for (int sub : {perfM, jumpM, protM, fuelM}) ui::get(sub).rememberAs = "vehicle_options";
    const int mods = vcustom::buildMenu([](ui::Menu& m) {
        m
        .action(i18n::tr("Next Preset"), i18n::tr("Puts the game's next preset on your car: paint and trim, or "
                "department and livery on police cars. Add Current Vehicle to List keeps the one you like."), [] { cycleVersion(+1); })
        .val([] { return g_versionText; })
        .action(i18n::tr("Previous Preset"), i18n::tr("The one before."), [] { cycleVersion(-1); })
        .action(i18n::tr("Remove Tracker"), i18n::tr("Takes the tracker off the car you're in (spawned, stolen or "
                "owned) and checks it. Its look doesn't change."), [] {
            Vehicle v = needVehicle();
            if (v.valid()) vtrackers::watch(v, true, std::string(), true);
        })
        .val([] {
            static double s_next = 0;
            static Vehicle s_v;
            static std::string s_text;
            const double now = util::now();
            const Vehicle v = game::vehicle();
            if (now >= s_next || v != s_v) { s_next = now + 0.5; s_v = v; s_text = vtrackers::status(v); }
            return s_text;
        })
        // 0.11.0, from Gamen0ut's #70: the siren parts every police preset shares, put on with the game's add routine.
        .action("Police Siren", "Gives your car or bike a police siren, and its own lights flash (no light bar on the roof). The horn turns "
                "it on and off, and traffic stops while it's on. Your license plate stays.", [] {
            Vehicle v = needVehicle();
            if (v.valid()) siren::add(v);
        })
        .markNew("0.11.0")  // works in game (2026-12-11): no EXP
        .action("Remove Police Siren", "Takes the siren and its lights off the vehicle you're in, a police car's own too. If you added it this session, the horn it replaced comes back.", [] {
            Vehicle v = needVehicle();
            if (v.valid()) siren::remove(v);
        })
        .markNew("0.15.0");
    });
    std::vector<std::string> powers(std::begin(kPowerNames), std::end(kPowerNames));
    ui::get(id)
        .action("Instant Repair", "Fix engine, body and fuel tank, and wash it.", [] {
            Vehicle v = needVehicle();
            if (v.valid()) { repair(v); util::notify("Vehicle repaired"); }
        })
        .action("Get in Nearest Vehicle", "Puts you in the vehicle closest to you, up to 100 m away: at the wheel, or in a free passenger seat when somebody else is driving.", getInNearest)
        .markNew("0.15.5")
        .action("Flip Upright", "Puts the vehicle back on its wheels.", [] {
            Vehicle v = needVehicle();
            if (!v.valid()) return;
            Vector3 r = ENTITY::GET_ENTITY_ROTATION(v, 2);
            ENTITY::SET_ENTITY_ROTATION(v, game::vec(0, 0, r.z), 2, TRUE);
        })
        .link("Flying Car", flyM, "Fly the vehicle you drive like in Noclip, but solid: no damage, and it keeps its speed when you switch it off.")
        .val([] { return i18n::tr(noclip::solid() ? "On" : "Off"); })
        .link("Mod Shop", shop, "Every slot and part the game lists for the vehicle you're in: engine, brakes, body "
              "kit, rims, liveries, lights... Full Upgrade, Random Look and Back to Stock too.")
        .markNew("0.11.1")
        .action("Mod Shop Anywhere", "As Jason or Lucia: the game's own mod shop menu on the vehicle you sit in, where you stand, with the parts and "
                "exclusive builds of every mod shop, free of charge. Stop first. Hold the back key to leave.",
                [] { nativeWardrobe::modShopHere(); ui::close(); }).exp().markNew("0.15.5")
        .link("3D Vehicle Workshop", room3d, "The Mod Shop with a camera round your vehicle: the part you select shows on it at once, "
              "Enter keeps it. Turn with the mouse, zoom with the wheel.")
        .markNew("0.15.0")
        .link("Wheels & Tires", wheels, "Rims, tires, wheel size, width, camber, ride height, tire grip and more; "
              "Bulletproof Tires.")
        .markNew("0.11.1")
        .link("Variants & Presets", variants,
              "Switch the vehicle you're in between all of its factory variants, mod kits, and department liveries (Rhino military/news, APC turret/no-turret/police, police counties, taxi).")
        .link("Saved Vehicles", saved, "Save the vehicle you're in exactly as it is (paint, parts, wheels...) and "
              "spawn it again any time. 10 slots, up to 200.")
        .val([] { return vsaved::usedText(); })
        .markNew("0.11.1")
        .action("Make It My Personal Vehicle", "The car, truck or motorcycle you're driving becomes Jason's or Lucia's one personal vehicle, whoever you play, registered by the game itself. In free roam only. Save the game first (experimental). For a certain garage spot, use Replace a Garage Vehicle.",
                [] {
                    if (const char* why = vgarage::clash(game::vehicle())) return util::answer(why);
                    personalVehicle::replace();
                })
        .exp()
        .markNew("0.15.5")
        .link("Replace a Garage Vehicle", vgarage::buildMenu(), "For any vehicle, also ones a shop won't take: the one you're in goes in your garage, in place of one you pick there or in a free spot.")
        .exp()
        .link("Auto Drive", autoDrive, "Your vehicle drives itself to the waypoint, a saved spot or a named place, "
              "or cruises around.")
        .val([] { return vautodrive::active() ? i18n::tr("Driving") : std::string(); })
        .link("Vehicle Modifications", mods, "The game's presets (police and taxi "
              "versions too), the tracker, a police siren and nitrous.")
        .link("Drivetrain & Sound", drivetrain, "Transmission, launch control, exhaust, controller bindings and tachometer.")
        .val([] { return i18n::tr(!drive::settings.enabled ? "Off" : drive::settings.mode ? "Automatic" : "Manual"); })
        .markNew("0.14.0")  // Daniel210191's #211
        .link("KERO Radio", keroradio::buildMenu(), "Your own songs as a station on the car radio.")
        .markNew("0.15.0")
        .link("Performance", perfM, "The Handling Tuner, engine power, top speed, Max Performance, a speed boost and a dead stop.")
        .link("Vehicle Jump", jumpM, "The vehicle you drive hops 1-10 m on a key you pick, the same height on a bike or a truck.")
        .link("Protection & Repair", protM, "Indestructible, kept repaired, and fixed tyres.")
        .val([] { return g_god ? i18n::tr("Indestructible") : std::string(); })
        .link("Fuel & Keys", fuelM, "Refuel, Infinite Fuel, and starting any car without the Key Cloner.")
        .link("Speedometer", speedo, "Your vehicle's speed on screen: units, position, peak speed and an accuracy check. Drivetrain & "
              "Sound's tachometer takes its place while it shows.")
        .val([] { return i18n::tr(speedometer::enabled() ? "On" : "Off"); })
        .action("Delete Current Vehicle", "Removes the vehicle you're in (you're put on foot first).", [] {
            Vehicle v = needVehicle();
            if (!v.valid()) return;
            const models::Model* m = models::find(models::VEHICLES, game::modelOf(v));
            deleteVehicleJob(v, m ? models::vehicleName(*m) : i18n::tr("the vehicle"));
        });
    std::vector<std::string> gripOptions;
    for (const auto& profile : surfaceGrip::profiles) gripOptions.emplace_back(profile.label);
    ui::get(perfM)
        .link("Handling Tuner", vtuner::buildMenu(), "Weight, grip, brakes, steering, handbrake and gears of the vehicle you drive, with ready-made setups such as Drift. Kept for each model.")
        .val([] { return vtuner::status(); })
        .markNew("0.15.0")
        .list("Engine Power", &g_power, powers, "Engine power multiplier, held every frame while you drive.")
        .integer("Top Speed Boost", &g_topSpeed, 0, 100, 5, "+%d%%",
                 "Raises top speed by this percentage in every vehicle you drive.")
        .list("Brake Power", &g_brake, std::vector<std::string>(std::begin(kBrakeNames), std::end(kBrakeNames)),
              "Stronger brakes for the vehicle you drive: 2x to 10x, or Instant (a dead stop). Reversing isn't "
              "affected. Not on boats, aircraft or trailers.")
        .markNew("0.11.1")
        .list("Surface Grip", &surfaceGrip::mode, gripOptions,
              "One grip setting for every surface, only for the vehicle you drive. Original lets each wheel use the ground beneath it.",
              [] { surfaceGrip::cancel(); })
        .markNew("0.15.0");
    if (!surfaceGrip::usable()) ui::get(perfM).na();
    ui::get(perfM)
        .action("Max Performance", "Engine x5, +40% top speed, indestructible, repaired.", [] {
            Vehicle v = needVehicle();
            if (!v.valid()) return;
            g_power = 4;
            g_topSpeed = 40;
            g_god = true;
            repair(v);
            util::notify("Max performance");
        })
        .action("Speed Boost", "Adds 15 m/s in the direction you're facing.", [] {
            Vehicle v = needVehicle();
            if (v.valid()) VEHICLE::SET_VEHICLE_FORWARD_SPEED(v, ENTITY::GET_ENTITY_SPEED(v) + 15.f, FALSE);
        })
        .action("Stop", "Brings the vehicle to a dead stop.", [] {
            Vehicle v = needVehicle();
            if (v.valid()) VEHICLE::SET_VEHICLE_FORWARD_SPEED(v, 0.f, FALSE);
        });
    ui::get(jumpM)
        .action("Vehicle Jump", "The vehicle you drive hops up to Vehicle Jump Height, keeping its speed. Once a "
                "second, from the ground. Set Vehicle Jump Key to use it while driving.", [] {
            std::string why;
            if (vehicleJump(util::now(), &why) == VJumpNo::Other) util::notify("%s", why.c_str());
        })
        .markNew("0.11.0")
        .real("Vehicle Jump Height", &g_vjumpHeight, 1.0f, 10.0f, 0.5f, "%.1f m", "How high Vehicle Jump lifts the vehicle, in "
              "metres (3 m clears a car).")
        .markNew("0.11.0")
        .action("Vehicle Jump Key", "The key that makes your vehicle hop. Press this, then a key, or hold one pad "
                "button and press another. Esc: no key. Right clears it.",
                [] { settingsm::rebindHotkey(ui::Hotkey::VehicleJump); })
        .val([] { return settingsm::hotkeyValue(ui::Hotkey::VehicleJump); })
        .right([] { settingsm::clearHotkey(ui::Hotkey::VehicleJump); }, "Clear Hotkey")
        .setsHotkey(ui::Hotkey::VehicleJump)
        .markNew("0.11.0");
    ui::get(protM)
        .toggle("Indestructible", &g_god, "Your vehicle can't be damaged and its tyres can't burst.", [] {
            if (!g_god) unguard();  // the car it protects, wherever you are (#275)
        })
        .toggle("Auto Repair", &g_autoRepair, "Repairs the vehicle you're in as soon as it takes damage. An "
                "undamaged car is left alone.")
        .toggle("Always Clean", &g_alwaysClean, "Keeps the vehicle you're in, or the last one you were in, free of dirt, "
                "mud, water and decals.", [] {
            if (g_alwaysClean && !game::exists(toClean())) util::notify("Always Clean starts when you get in a vehicle");
        })
        .markNew("0.15.0")
        .action("Fix Tyres", "Repair every tyre.", [] {
            Vehicle v = needVehicle();
            if (v.valid()) for (int t = 0; t < 8; ++t) VEHICLE::SET_VEHICLE_TYRE_FIXED(v, t);
        });
    ui::get(fuelM)
        .action("Refuel", "Fills the tank of the vehicle you're in. Value: the fuel in it now, as the game counts it.", [] {
            Vehicle v = needVehicle();
            if (!v.valid()) return;
            if (!vfuel::refuel(v)) return util::notify("Refuel needs a native this game build doesn't have");
            util::notify("Refuelled");
        })
        .val([] {
            static double s_next = 0;
            static Vehicle s_v;
            static std::string s_text;
            const double now = util::now();
            const Vehicle v = game::vehicle();
            if (now >= s_next || v != s_v) { s_next = now + 0.5; s_v = v; s_text = vfuel::status(v); }
            return s_text;
        })
        .toggle("Infinite Fuel", &vfuel::infinite(), "Keeps the tank full in any vehicle you get into. Off: it burns "
                "fuel again.")
        .action("Unlock (No Key)", "Unlocks the car you're in and clears its immobilizer, so you can start it "
                "without the Key Cloner. Any car, any point in the story.", [] {
            Vehicle v = needVehicle();
            if (!v.valid()) return;
            if (!vnokey::supported()) return util::notify("Unlock needs natives this game build doesn't have");
            vnokey::unlock(v);
            util::notify("Unlocked: no key needed");
        });
    return id;
}

void tick(double now) {
    vtrackers::tick(now);
    vnokey::tick(now);
    vfuel::tick(now);
    vautodrive::tick(now);
    vcustom::tick(now);
    vshop::tick(now);
    ghostTick(now);
    static double s_nextLate = 0;
    if (now >= s_nextLate && !jobs::busy()) {
        s_nextLate = now + 0.25;
        Vehicle late;
        const auto ours = [](const Vehicle& v) {
            return v == g_ghost || v == game::vehicle() || game::spawnedByKerosene(v) || std::find(g_spawned.begin(), g_spawned.end(), v) != g_spawned.end();
        };
        if (vpresets::cameLate(&late, ours)) {
            ENTITY::SET_ENTITY_COLLISION(late, FALSE, FALSE, FALSE);
            ENTITY::SET_ENTITY_VISIBLE(late, FALSE);
            jobs::post("Vehicle preview", [late] { cleanupReplacedVehicle(late); });
        }
    }
    vperf::tick(now);
    // A vehicle that sinks through the ground in its first second is put back where it was made, once.
    for (size_t i = 0; i < g_watch.size();) {
        Watch& w = g_watch[i];
        bool done = now > w.until || !game::exists(w.v);
        if (!done) {
            const Vector3 at = game::coords(w.v);
            if (at.z < w.spot.ground - 3.f) {
                game::teleport(w.v, w.spot.pos);
                ENTITY::SET_ENTITY_VELOCITY(w.v, game::vec(0.f, 0.f, 0.f));
                util::log("spawn \"%s\": it sank to z %.1f (ground %.1f): put back at %.1f", w.label.c_str(), at.z, w.spot.ground, w.spot.pos.z);
                done = true;
            }
        }
        if (char is[9] = {}; done && w.plated && vhx::calls().vehiclePlateGet(w.v, is, sizeof is))
            util::log("spawn \"%s\": its license plate reads \"%s\"", w.label.c_str(), is);
        if (done) g_watch.erase(g_watch.begin() + long(i));
        else ++i;
    }
    if (now >= g_nextPrune && !g_spawnJob) {  // vehicles the game or Clear Area removed (not while a spawn runs)
        g_nextPrune = now + 2.0;
        prune();
    }
    vjumpTick(now);
    if (ui::hotkeyPressed(ui::Hotkey::VehicleJump)) {
        std::string why;
        if (vehicleJump(now, &why) == VJumpNo::Other) util::notify("%s", why.c_str());
    }
    Vehicle v = game::vehicle();
    if (!g_god && g_guarded.valid()) unguard();  // switched off by anything (a remembered option, a reset): on foot too
    vtuner::tick(now, v, v.valid() && roadVehicle(game::modelOf(v)));
    siren::tick(now, v);
    performance.update(v);  // #320: Engine Power and Top Speed Boost on the car you're in, taken off the one you left
    if (surfaceGrip::active(surfaceGrip::mode) && v.valid() && !roadVehicle(game::modelOf(v))) surfaceGrip::cancel();
    else surfaceGrip::tick(v);
    // 0.14.5 (#384): with Indestructible on the car's health stays full, so damaged() never saw its dents; a hit is seen
    // by the speed the car loses (hit_watch.h) and repaired once the car is still. Each frame, one native.
    static hits::Watch s_hits;
    static Vehicle s_hitCar;
    static int s_hitRepairs = 0;
    if (!v.valid() || !g_autoRepair || !g_god || noclip::active() || teleport::busy() || s_hitCar != v) {
        s_hits.reset();
        s_hitCar = v;
    }
    static double s_nextClean = 0;
    if (g_alwaysClean && now >= s_nextClean) {  // on foot too: the car you just left
        s_nextClean = now + 0.5;
        const Vehicle c = toClean();
        if (game::exists(c)) clean(c);
    }
    if (!v.valid()) { g_gripMs = g_brakeMs = -1; return; }
    downforce(v);
    brakes(v);
    if (g_autoRepair && g_god && s_hitCar == v && s_hits.frame(ENTITY::GET_ENTITY_SPEED(v), now)) {
        repair(v);
        if (++s_hitRepairs <= 5)
            util::log("auto repair: %d hit(s) on the indestructible vehicle you're in: repaired%s", s_hits.hits(),
                      s_hitRepairs == 5 ? " (not logged again)" : "");
        s_hits.reset();
    }
    if (now < g_nextSlow) return;
    g_nextSlow = now + 0.5;
    if (g_god) {
        if (g_guarded != v) unguard();  // you got into another vehicle: the last one is yours to wreck again (#275)
        protect(v, true);
        g_guarded = v;
    }
    if (g_autoRepair && damaged(v)) repair(v);
    // 0.14.5 (#384): Auto Repair keeps the car clean too (dirt was only washed by Instant Repair). It's set
    // to none every 2 s: the dirt level alone, nothing that resets the car. Always Clean (above) also takes the mud.
    static double s_nextWash = 0;
    if (g_autoRepair && now >= s_nextWash) {
        VEHICLE::SET_VEHICLE_DIRT_LEVEL(v, 0.f);
        s_nextWash = now + 2.0;
    }
}

void shield(const Vehicle& v, bool on) {
    if (!v.valid() || !game::exists(v)) return;
    if (on || !g_god || g_guarded != v) protect(v, on);
}
void letGo(const Vehicle& v) {
    g_spawned.erase(std::remove(g_spawned.begin(), g_spawned.end(), v), g_spawned.end());
    if (g_last == v) g_last = Vehicle{};  // nor by Delete Last Spawned
}
}  // namespace vehicles
