// Kerosene - Owned Vehicles (Scooter Bros): your owned cars, ordered through the game's own Scooter Bros app from the menu.
//
// How it works:
//   - On GTA VI Xbox Series 1.0.2.1 (build 1794606036), the game holds every owned vehicle's saved configuration
//     (save key, mod kit, model hash, and full fitted part list: paint, wheels, rims, body mods, liveries, tint,
//     performance upgrades...) in its live vehicle save-record table (image + 0x0A4B9C2C / 0x0A4B9C30).
//   - Reading is strictly read-only through ReadProcessMemory with verified instruction signatures and torn-read
//     checks (scooter_owned.h): unsupported builds fail closed.
//   - Selecting one works the real app (scooter_order.h): the menu closes, the phone opens, the app's list is moved to that car
//     and its request screen is opened. The delivery, the ownership and the car that was out before are the game's own doing.
//     What orders the car is still pressed by the player.
//   - Right-arrow applies that owned car's exact look/mods to the vehicle you're currently sitting in (same model).
//   - "Copy to Saved Vehicles..." copies any owned Scooter Bros vehicle into a Kerosene Saved Vehicles slot.
#include "kerosene.h"
#include "scooter_focus.h"
#include "scooter_order.h"
#include "scooter_owned.h"
#include "story_vm.h"
#include "vhx.h"

#include <algorithm>
#include <unordered_map>

namespace vowned {
namespace {

constexpr uint32_t kJason = 0x072B3FF4u, kLucia = 0xD058819Fu;
constexpr uint32_t kJasonShort = 0x257E5BACu, kLuciaShort = 0x2FE5AF54u;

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

// Optional model & serial hints observed when the user browses Scooter Bros on the in-game phone (vpreview::drawPhone).
std::unordered_map<uint32_t, uint64_t> g_phoneModels;
std::unordered_map<uint32_t, uint32_t> g_phoneSerials;

// The order under way in the app.
scooter::PhoneOrder g_order;
std::string g_orderName;
uint32_t g_orderCar = 0;
double g_orderAt = 0;        // pressing starts then: the menu that just closed still keeps the game's buttons for a moment
bool g_orderWaiting = false; // set until then
int g_homeBefore = -1;       // phoneHomeGeneration before the phone was opened
bool g_phoneTask = false;    // the phone task was seen in this order
double g_watchTo = 0;        // after an order: what the player does on the request screen is logged until then
// The app's tile on the home screen: the app's own id until the player opens it and the phone says which tile that was.
uint32_t g_appTile = 0xbb08193cu;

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

#ifdef _WIN32
bool readProcessMem(uintptr_t addr, void* dst, size_t size) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(addr), dst, size, &got) && got == size;
}
#endif

// ---- Story VM Scooter Bros garage reader (build 1794606036) --------------------------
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

// Worker fiber: applies an owned Scooter Bros car's kit and every part 1:1 onto `v`.
void restoreOwned(const Vehicle& v, const OwnedCar& car) {
    if (!game::exists(v)) return;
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

    util::log("owned vehicles: %s restored (saveKey %08X, kit %08X -> %08X, %zu slot ops, %d loose parts)",
              car.displayName.c_str(), car.saveKey, kitNow, car.kit, plan.slotChanges.size(), looseAdded);
}

// Runs on the UI fiber: the menu closes and tick() works the phone.
void orderCar(const OwnedCar& car) {
    if (getGameVersion() != KEROSENE_GAME_BUILD) return util::notify("Owned Vehicles (Scooter Bros): unsupported game build");
    if (!vhx::ready(vhx::Feature::PhoneChoices) || !vhx::ready(vhx::Feature::PhoneHome))
        return util::notify("Ordering through Scooter Bros needs ViceHook 0.28.1 or newer");
    g_order.stop();
    g_orderCar = car.saveKey;
    g_orderName = car.displayName;
    g_orderAt = util::now() + 0.6;
    g_orderWaiting = true;
    g_watchTo = 0;
    vhx::calls().phoneFocusedApp();  // the first call starts ViceHook's looking
    ui::close();
    util::notify(i18n::tr("Finding %s in Scooter Bros: leave the buttons alone for a moment").c_str(), car.displayName.c_str());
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
    jobs::post(i18n::tr("Applying owned vehicle parts").c_str(), [v, car] { restoreOwned(v, car); });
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
    return util::fmt(i18n::tr("%s (%zu parts, key %08X). Select to find it in the Scooter Bros app; Right: put on the vehicle you're in (same model).").c_str(),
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
            m.action(labels[i], describeCar(car), [car] { orderCar(car); })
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
           "Selecting a car opens the game's own Scooter Bros app on that car. You confirm the request there: its fee, wait and rules apply.",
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

bool ordering() { return g_orderWaiting || g_order.running() || util::now() < g_watchTo; }

namespace {
const char* stepName(scooter::PhoneOrder::Step s) {
    constexpr const char* kNames[] = {"idle", "opening the phone", "home screen", "opening the app", "waiting for the player",
                                      "car list", "opening the request screen", "ready", "failed"};
    return kNames[int(s)];
}
uint32_t inputOf(const scooter::PhoneOrder::Press& p) {
    constexpr const char* kInputs[scooter::kInputFamilies][5] = {
        {"INPUT_CELLPHONE_UP", "INPUT_CELLPHONE_DOWN", "INPUT_CELLPHONE_LEFT", "INPUT_CELLPHONE_RIGHT", "INPUT_CELLPHONE_SELECT"},
        {"INPUT_FRONTEND_UP", "INPUT_FRONTEND_DOWN", "INPUT_FRONTEND_LEFT", "INPUT_FRONTEND_RIGHT", "INPUT_FRONTEND_ACCEPT"},
        {"INPUT_GAME_MENU_UP", "INPUT_GAME_MENU_DOWN", "INPUT_GAME_MENU_LEFT", "INPUT_GAME_MENU_RIGHT", "INPUT_GAME_MENU_ACCEPT"}};
    if (p.button == scooter::Button::OpenPhone) return util::joaat("INPUT_PHONE");
    return util::joaat(kInputs[p.family][int(p.button) - int(scooter::Button::Up)]);
}
void orderEnded() {
    using Why = scooter::PhoneOrder::Why;
    const char* name = g_orderName.c_str();
    if (g_order.step() == scooter::PhoneOrder::Step::Ready) {
        g_watchTo = util::now() + 30.0;
        return util::notify(i18n::tr("%s is ready in Scooter Bros: confirm it there").c_str(), name);
    }
    switch (g_order.why()) {
        case Why::Closed: return util::notify("The phone was closed: nothing was ordered");
        case Why::NotListed: return util::notify(i18n::tr("%s isn't in this character's Scooter Bros list").c_str(), name);
        case Why::NoSelect: return util::notify(i18n::tr("Couldn't open %s in Scooter Bros: choose it there yourself").c_str(), name);
        default: return util::notify(i18n::tr("Couldn't get to %s in Scooter Bros. ViceHook.log has the details").c_str(), name);
    }
}
}  // namespace

// UI fiber, every frame (vehicles::tick): the order in the app, one button at a time.
void tick(double now) {
    if (!ordering()) return;
    if (ui::isOpen()) {  // the menu takes the buttons
        if (g_orderWaiting || g_order.running()) util::log("owned vehicles: app: stopped, the menu was opened");
        g_orderWaiting = false, g_watchTo = 0;
        return g_order.stop();
    }
    if (g_orderWaiting) {
        if (now < g_orderAt) return;
        g_orderWaiting = g_phoneTask = false;
        g_homeBefore = vhx::calls().phoneHomeGeneration();
        g_order.start(g_orderCar, g_appTile, now);
        util::log("owned vehicles: app: looking for %s (saveKey %08X, tile %08X)", g_orderName.c_str(), g_orderCar, g_appTile);
    }

    scooter::PhoneState s;
    s.app = vpreview::phoneView();
    const bool task = PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(game::me(), FALSE);
    g_phoneTask = g_phoneTask || task;
    // In a vehicle the task needn't run: then the home screen having been made anew says the phone was opened.
    s.up = task || (!g_phoneTask && game::exists(game::vehicle()) && vhx::calls().phoneHomeGeneration() != g_homeBefore);
    s.tile = vhx::calls().phoneFocusedApp();
    uint32_t tiles[32];
    const int n = vhx::calls().phoneHomeApps(tiles, 32);
    if (n > 0) s.home.assign(tiles, tiles + std::min(n, 32));

    static uint32_t s_page = 0, s_row = 0, s_tile = 0;
    if (s.app.id != s_page || s.app.row != s_row || s.tile != s_tile) {
        s_page = s.app.id, s_row = s.app.row, s_tile = s.tile;
        util::log("owned vehicles: app: phone %d, tile %08X of %d, screen %08X, part %u, row %u of %u, car %08X", s.up ? 1 : 0, s.tile, n,
                  s.app.id, s.app.area, s.app.row, s.app.count, s.app.car.saveKey);
    }
    const auto onHome = [&](uint32_t t) { return std::find(s.home.begin(), s.home.end(), t) != s.home.end(); };
    if (s.app.open() && s.tile && !onHome(g_appTile) && onHome(s.tile)) {
        g_appTile = s.tile;
        util::log("owned vehicles: app: its tile is %08X", g_appTile);
    }
    if (!g_order.running()) return;

    const auto before = g_order.step();
    const scooter::PhoneOrder::Press press = g_order.tick(s, now);
    if (press.button != scooter::Button::None) PAD::SET_CONTROL_VALUE_NEXT_FRAME(0, inputOf(press), 1.0f);
    static scooter::PhoneOrder::Press s_last;
    if (press.button != scooter::Button::None && (press.button != s_last.button || press.family != s_last.family))
        util::log("owned vehicles: app: pressing %d, inputs %d", int(press.button), press.family);
    s_last = press;
    if (g_order.step() == before) return;
    util::log("owned vehicles: app: %s (reason %d, inputs %d)", stepName(g_order.step()), int(g_order.why()), g_order.family());
    if (g_order.step() == scooter::PhoneOrder::Step::AskPlayer) {
        if (s.home.size())
            for (uint32_t t : s.home) util::log("owned vehicles: app: home tile %08X", t);
        util::notify("Open Scooter Bros on your phone and Kerosene will find the car");
    }
    if (!g_order.running()) orderEnded();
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
