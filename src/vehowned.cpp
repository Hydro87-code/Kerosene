// Kerosene - Owned Vehicles (Scooter Bros): spawn your owned cars from the Scooter Bros app straight from the menu.
//
// How it works:
//   - On GTA VI Xbox Series 1.0.2.1 (build 1794606036), the game holds every owned vehicle's saved configuration
//     (save key, mod kit, model hash, and full fitted part list: paint, wheels, rims, body mods, liveries, tint,
//     performance upgrades...) in its live vehicle save-record table (image + 0x0A4B9C2C / 0x0A4B9C30).
//   - Reading is strictly read-only through ReadProcessMemory with verified instruction signatures and torn-read
//     checks (scooter_owned.h): no game functions are invoked during browsing, and unsupported builds fail closed.
//   - Selecting an owned vehicle spawns it directly like a Scooter Bros delivery (ignoring Vehicle Spawner
//     overrides such as Despawn Previous, Spawn Limit, Placement, No Trackers, No Key Needed, and My License Plate)
//     and restores its kit and every fitted part 1:1 on the worker fiber. The only setting is its own Spawn Inside toggle.
//   - Right-arrow applies that owned car's exact look/mods to the vehicle you're currently sitting in (same model).
//   - "Save to Saved Vehicles..." copies any owned Scooter Bros vehicle into a Kerosene Saved Vehicles slot.
#include "kerosene.h"
#include "scooter_focus.h"
#include "scooter_owned.h"

#include <algorithm>
#include <unordered_map>

namespace vowned {
namespace {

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
};

scooter::ScanStatus g_status = scooter::ScanStatus::Empty;
std::vector<OwnedCar> g_cars;
double g_scannedAt = -1e9;
constexpr double kCountRefreshInterval = 2.0;

// Standalone Spawn Inside toggle for Owned Vehicles (off by default: spawns beside you like Scooter Bros).
bool g_spawnInside = false;

// Optional model hints observed when the user browses Scooter Bros on the in-game phone (vpreview::drawPhone).
std::unordered_map<uint32_t, uint64_t> g_phoneModels;

// Simulator / test injection (used by tests/sim/sim.cpp on Linux).
bool g_simActive = false;
scooter::ScanStatus g_simStatus = scooter::ScanStatus::Empty;
std::vector<scooter::OwnedRecord> g_simRecords;

int g_page = -1;
int g_savePage = -1;

#ifdef _WIN32
bool readProcessMem(uintptr_t addr, void* dst, size_t size) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(addr), dst, size, &got) && got == size;
}
#endif

// Resolves model key + names for a raw OwnedRecord using 4 independent fallbacks:
//   1. 64-bit key from the game's kit catalog (already in rec.modelKey)
//   2. 64-bit key observed when browsing Scooter Bros on the phone
//   3. Mod kit hash matched against data/vehicle_parts.txt (vshop::kitsOf)
//   4. 32-bit JOAAT hash matched against Kerosene's vehicle model list
OwnedCar enrichRecord(const scooter::OwnedRecord& rec) {
    OwnedCar car;
    car.saveKey = rec.saveKey;
    car.kit = rec.kit;
    car.model32 = rec.model32;
    car.modelKey = rec.modelKey;
    car.parts = rec.parts;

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

void scanNow(bool logDetails) {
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

    g_status = result.status;
    g_cars.reserve(result.cars.size());
    for (const scooter::OwnedRecord& rec : result.cars) {
        g_cars.push_back(enrichRecord(rec));
    }

    if (logDetails) {
        util::log("owned vehicles: scan status=%d found=%zu (raw=%u skipped=%u)",
                  int(g_status), g_cars.size(), result.totalRows, result.skippedRows);
    }
}

void ensureFresh() {
    if (util::now() - g_scannedAt >= kCountRefreshInterval) scanNow(false);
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

void spawnCar(const OwnedCar& car) {
    if (!car.modelKey) {
        return util::notify("Can't spawn %s: its model key wasn't found in the catalog", car.displayName.c_str());
    }
    vehicles::spawnOwned(car.modelKey, car.displayName, g_spawnInside, [car](const Vehicle& v) { restoreOwned(v, car); });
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
    if (!car.paintName.empty()) detail += " · " + car.paintName;
    if (!car.liveryName.empty()) detail += " · " + car.liveryName;
    return util::fmt(i18n::tr("%s (%zu parts, key %08X). Select to spawn with all mods; Right: put on the vehicle you're in (same model).").c_str(),
                     detail.c_str(), car.parts.size(), car.saveKey);
}

std::string rowValue(const OwnedCar& car) {
    if (!car.paintName.empty()) return car.paintName;
    return util::fmt(i18n::tr("%zu parts").c_str(), car.parts.size());
}

void buildPage(ui::Menu& m) {
    scanNow(true);

    m.toggle("Spawn Inside", &g_spawnInside,
             "Puts you in the driver's seat as soon as your owned vehicle spawns. Off: it appears beside you like a Scooter Bros delivery.")
        .saveAs("Owned Spawn Inside");

    m.action("Refresh List",
             "Re-reads your owned vehicles from the Scooter Bros garage data (use after registering or modding a car).",
             [] {
                 scanNow(true);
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
           "Read directly from the game's live vehicle records. Spawns as-is like a Scooter Bros delivery (independent of Vehicle Spawner settings).",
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

void notePhoneCar(uint32_t saveKey, uint64_t modelKey) {
    if (saveKey && saveKey != UINT32_MAX && modelKey && modelKey != UINT64_MAX) {
        g_phoneModels[saveKey] = modelKey;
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
