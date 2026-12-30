// Kerosene - Vehicle Mods (0.10.2): live custom paint and nitrous for the vehicle you're in, through the game's own
// mod items. From pull request #23 by Marek-Codex (co-author: the paint catalog, the four-cell fit, nitrous), with
// natives and offsets from letilav0/VISE (MIT, static research of 1.0.2.1: docs/re-deep/vehicle-paints-cosmetics and
// vehicle-physics-controls, plugins/vise-menu/src/trainer.cpp).
//
// GTA VI has no GTA V-style colour setter: paint, liveries, tints and parts are mod items from the item database, in
// named slots (research\paint\NOTES.md). The game's scripts read a slot with 0x5F92584040AFFA8B (vehicle, slot) -> item,
// fit with 0xF8D9720AB9633C40 (vehicle, item, false: four cells) and take off with 0xBAF45734DD937C4E (vehicle, item).
//   Paint     the colour you pick is matched to the nearest of the game's ~4,000 paint items for that slot (the
//             catalog, vmods::paints), and fitted like the mod shop does: the item in the slot off, the new one on.
//             Primary in PAINT1 (0xFDB508CB), secondary in PAINT2 (0x96853611, else 0x32A87BF6). Live: every change of
//             a slider or a preset goes on at once. The car's own paint is remembered the first time, so Restore puts
//             it back.
//   Nitrous   NITROUS_BOOST_BASIC (0x587B20F4) in the BOOST slot (0xCF237743), as the shop fits it: fired while you
//             accelerate (L3, or the horn key on a keyboard). Unlimited keeps the bottle full: the powertrain's nitrous
//             natives (VISE): _HAS_NITROUS 0xCAC43A3DF62352DD (capacity > 0), _SET_NITROUS_LEVEL 0xF8608BD96BB7A1E7
//             (vehicle, 0..1), _OVERRIDE_NITROUS_CAPACITY 0x20040CD6E8318D64 (vehicle, capacity). A car without nitrous
//             gets the part while it's on (and loses it again when you turn it off or get out); if the part doesn't
//             take, a capacity of its own instead (put back to 0 the same way).
//   Parts     moved to the Mod Shop (vehshop.cpp, 0.11.1): every slot, from Gamen0ut's pull request #133.
// A fit that doesn't show in the slot 0.4 s later is said once (the car may have no mod component: then nothing is
// fitted). Everything on the UI fiber: menu actions and vcustom::tick.
#include "kerosene.h"

#include <algorithm>
#include <iterator>

namespace vcustom {
namespace {
constexpr uint64_t kGetSlot = 0x5F92584040AFFA8Bull;
constexpr uint64_t kFit = 0xF8D9720AB9633C40ull;
constexpr uint64_t kRemove = 0xBAF45734DD937C4Eull;
constexpr uint64_t kHasNitrous = 0xCAC43A3DF62352DDull;
constexpr uint64_t kNitrousActive = 0x6A3A984C13B3B0E7ull;
constexpr uint64_t kSetNitrousLevel = 0xF8608BD96BB7A1E7ull;
constexpr uint64_t kNitrousCapacity = 0x20040CD6E8318D64ull;

constexpr uint32_t kSlotBoost = 0xCF237743u;
constexpr uint32_t kNitrousBasic = 0x587B20F4u;
bool g_unlimited = false;

// A fit to check a moment later: it should show in its slot.
struct Check { Vehicle v; uint32_t slot = 0, item = 0; double at = 0; const char* what = ""; };
Check g_check;
bool g_saidNoTake = false;

// Unlimited Nitrous: what Kerosene gave the car it holds full, to take back when it stops.
Vehicle g_nitroCar;
bool g_nitroFitted = false;     // Kerosene fitted the part (the car had none)
bool g_nitroOverridden = false; // Kerosene gave it a capacity of its own
double g_nitroFitAt = 0, g_nextNitro = 0;

bool natives() { return game::nativeOk(kGetSlot) && game::nativeOk(kFit) && game::nativeOk(kRemove); }
bool nitrousNatives() { return game::nativeOk(kHasNitrous) && game::nativeOk(kSetNitrousLevel); }

// The item in a slot: the game's own reader first (vmods), else the native. Its result cell keeps the argument when it
// can't answer (research session 3): that's "unknown", not an item. -1: unknown.
int64_t readSlot(const Vehicle& v, uint32_t slot) {
    vmods::Info in;
    uint32_t item = 0;
    if (vmods::inspect(Entity(v), &in) && vmods::slot(in, slot, &item)) return item;
    if (!game::nativeOk(kGetSlot)) return -1;
    const uint32_t r = vh::invoke<uint32_t>(kGetSlot, v, uint64_t(slot));
    return r == slot ? -1 : int64_t(r);
}
// 0.15.5 (#492): never on a vehicle that can't hold parts (vpresets::unmoddable; false then). remove() needs no such check: it only
// gets what a slot was read to hold.
bool fit(const Vehicle& v, uint32_t item) {
    if (vpresets::unmoddable(v)) return false;
    vh::invoke<void>(kFit, v, uint64_t(item), uint64_t(0));
    return true;
}
void remove(const Vehicle& v, uint32_t item) { vh::invoke<void>(kRemove, v, uint64_t(item)); }

// Puts item in slot the way the mod shop does: what's there off first, then the new one on; then checks it.
void put(const Vehicle& v, uint32_t slot, uint32_t item, const char* what) {
    const int64_t cur = readSlot(v, slot);
    if (cur == int64_t(item)) return;
    if (cur > 0) remove(v, uint32_t(cur));
    fit(v, item);
    g_check = {v, slot, item, util::now() + 0.4, what};
}

Vehicle inVehicle() {
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) {
        util::notify("Get in a vehicle first");
        return Vehicle{};
    }
    if (!natives()) {
        util::notify("This game build doesn't have the mod item natives");
        return Vehicle{};
    }
    return v;
}

std::string nitrousState() {
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) return std::string();
    if (!nitrousNatives()) return std::string("?");
    if (game::nativeOk(kNitrousActive) && vh::invoke<bool>(kNitrousActive, v)) return i18n::tr("Firing");
    return i18n::tr(vh::invoke<bool>(kHasNitrous, v) ? "Fitted" : "None");
}

// Takes back what Unlimited Nitrous gave a car.
void releaseNitro() {
    if (g_nitroCar.valid() && game::exists(g_nitroCar)) {
        if (g_nitroOverridden && game::nativeOk(kNitrousCapacity)) vh::invoke<void>(kNitrousCapacity, g_nitroCar, 0.0f);
        if (g_nitroFitted && natives() && readSlot(g_nitroCar, kSlotBoost) == int64_t(kNitrousBasic)) remove(g_nitroCar, kNitrousBasic);
    }
    g_nitroCar = Vehicle{};
    g_nitroFitted = g_nitroOverridden = false;
}

void tickNitro(double now) {
    if (!g_unlimited) {
        if (g_nitroCar.valid()) releaseNitro();
        return;
    }
    if (now < g_nextNitro || !nitrousNatives()) return;
    g_nextNitro = now + 0.25;
    const Vehicle v = game::vehicle();
    if (v != g_nitroCar) {
        releaseNitro();
        if (!game::exists(v)) return;
        g_nitroCar = v;
        g_nitroFitAt = 0;
    }
    if (!vh::invoke<bool>(kHasNitrous, v)) {
        if (!g_nitroFitted && !g_nitroOverridden && natives() && readSlot(v, kSlotBoost) <= 0 &&
            fit(v, kNitrousBasic)) {  // the shop's part: the game's own nitrous, with its sound and its bar
            g_nitroFitted = true;
            g_nitroFitAt = now;
            util::log("vehicle mods: Unlimited Nitrous: fitted nitrous to a car that had none");
            return;
        }
        if (!g_nitroOverridden && game::nativeOk(kNitrousCapacity) && (!g_nitroFitted || now - g_nitroFitAt > 1.0)) {
            vh::invoke<void>(kNitrousCapacity, v, 100.0f);  // the part didn't take: a capacity of its own
            g_nitroOverridden = true;
            util::log("vehicle mods: Unlimited Nitrous: no nitrous part took: gave the car a capacity of its own");
        }
    }
    vh::invoke<void>(kSetNitrousLevel, v, 1.0f);
}
}  // namespace

// Built once, linked from Vehicle.
int buildMenu(const std::function<void(ui::Menu&)>& afterPaint) {
    static int s_id = -1;
    if (s_id >= 0) return s_id;
    // 0.11.0: Vehicle > Vehicle Modifications, the game's presets and the tracker (afterPaint: vehicles.cpp),
    // nitrous and parts. The paint is on the Mod Shop's Colors page (#608), the only one now.
    const int id = s_id = ui::create("Vehicle Modifications", "vehicle_mods");
    if (afterPaint) afterPaint(ui::get(id));
    ui::get(id)
        .action("Nitrous", "Fits or removes basic nitrous on your vehicle. Fire it while accelerating: L3 on a pad, "
                "the horn key on keyboard.", [] {
            const Vehicle v = inVehicle();
            if (!v.valid()) return;
            const int64_t cur = readSlot(v, kSlotBoost);
            if (cur > 0) {
                remove(v, uint32_t(cur));
                if (g_nitroCar == v) g_nitroFitted = false;  // yours now: Unlimited doesn't take it again
                util::notify("Nitrous off");
            } else {
                put(v, kSlotBoost, kNitrousBasic, "nitrous");
                if (g_nitroCar == v) g_nitroFitted = false;
                util::notify("Nitrous fitted");
            }
        })
        .val(nitrousState)
        .toggle("Unlimited Nitrous", &g_unlimited, "Keeps your vehicle's nitrous full in any vehicle you get into. "
                "Cars without nitrous get it while this is on.",
                [] {
            if (g_unlimited && !nitrousNatives()) {
                g_unlimited = false;
                util::notify("Unlimited Nitrous needs natives this game build doesn't have");
            }
        })
        .exp()
        .action("Refill Nitrous", "Fills the nitrous of the vehicle you're in once.", [] {
            const Vehicle v = game::vehicle();
            if (!game::exists(v)) return util::notify("Get in a vehicle first");
            if (!nitrousNatives()) return util::notify("Refill needs natives this game build doesn't have");
            if (!vh::invoke<bool>(kHasNitrous, v)) return util::notify("This vehicle has no nitrous: fit it first");
            vh::invoke<void>(kSetNitrousLevel, v, 1.0f);
            util::notify("Nitrous refilled");
        })
        .exp();
    return id;
}

void tick(double now) {
    if (g_check.at && now >= g_check.at) {
        const Check c = g_check;
        g_check = Check{};
        if (game::exists(c.v)) {
            const int64_t got = readSlot(c.v, c.slot);
            if (got >= 0 && got != int64_t(c.item)) {
                util::log("vehicle mods: %s: item %08X didn't show in slot %08X (it holds %08llX): this vehicle may have "
                          "no mod component", c.what, c.item, c.slot, (unsigned long long)got);
                if (!g_saidNoTake) {
                    g_saidNoTake = true;
                    util::notify("The game didn't take the %s on this vehicle (some vehicles can't be modded)", i18n::tr(c.what).c_str());
                }
            }
        }
    }
    tickNitro(now);
}

}  // namespace vcustom
