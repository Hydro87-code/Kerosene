// Kerosene - Replace a Garage Vehicle (from the PS5 build, beta 6): the vehicles in your garages, and one of them made the
// vehicle you're in, or a free spot filled with it, for models the shops won't register.
//
// How the game keeps an owned vehicle: an item in the story inventory (property > its garage > the vehicle, in the slot
// joaat("slotid_vehicle_N"), the item named vehiclespec_<model>_base_spec_item) and a record in the game's list of
// stored vehicles (its variant, parts and paint) that the item's data points to. The phone app names it by the item.
//
// Replacing one (beta 10) is what a shop does when it registers a vehicle, from the game's scripts: the vehicle stored in the
// record (tried on a console 29 Dec: it comes out whole), then the old item taken out, one of the new model put in its place,
// and the data written to it (itemreq.cpp). The data's write is tried on the old item first, so nothing is taken out unless
// the game accepts it; a step that fails puts the old item back. The game drops a stored record no item points to, so
// the new item is linked to it at once, and the record is looked at again before that.
// Without those requests (another build), only the record is written, and Kerosene's page and its card beside the phone
// show the real name (realOf).
//
// Which record a vehicle has: its item's own data says, when the slot and property in it are the ones it was found under
// (read on a console, 28 Dec: 15 vehicles, and the game's list of records gave 4 ids, none of them the one picked, so beta 6,
// which took only ids on that list, refused every time). The other two ways still need the id on the list. Two vehicles with
// the same record, or one with none, are never written to, and the update call says no to a record that isn't there.
// A free spot: the garage item's slots with nothing in them, as the scripts look for one.
// A property can have two garage items in the inventory, and the game's scripts only ever look in one: they find a vehicle's
// place by property and slot. A vehicle put in the other one has a place that's another vehicle's, and as the phone app
// brings it out, the scripts move what's at that place instead. That's how beta 11 crashed a console (29 Dec: the one added
// was in slot 1 of a property whose slot 1 had a car, and the scripts stopped in the app's "has been delivered" step). So of
// two for one property only the one with vehicles in it is used, and never a place that's taken by property and slot.
// After any of these a save loaded before the vehicle is brought out is still advised; it's not known to be needed.
// One that's out of its garage: the scripts keep track of it by its number (a decorator on the car) and write its state to
// its record while it's there, so its record and entry aren't written over. The vehicle you're in is added as one of its own, in
// the old one's spot when that's free, then the old entry is taken out and the car deleted when it's near. The scripts
// stop tracking the old one when a save is loaded: until then they may bring it back.
// The names of the slots and items: the inventory as the game files name it. Natives only.
#include "kerosene.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <unordered_map>

namespace vgarage {
namespace {
constexpr uint64_t kAllRecords = 0xFDD11D31045E5532ull;  // (array*, BOOL those in the save)
constexpr uint64_t kUpdate = 0x2D38D84FA78DE555ull;      // (vehicle, record, BOOL keep damage, fuel, dirt) -> done
constexpr uint64_t kKeepsDamage = 0xD5388D88F2465FEBull; // (record)
constexpr uint64_t kParkedAt = 0x6A0BD979BF17687Full;    // (property, place, record*) -> BOOL
constexpr uint64_t kFullItem = 0x4FC0409EFDA5E4E0ull;    // (inventory, guid*) -> the item's whole data
constexpr uint64_t kSetupOf = 0x07F708582FFBA237ull;     // (record, 0, 0) -> a setup made from it
constexpr uint64_t kApplyRecord = 0x0BD67FB8D7739376ull; // (vehicle, record, setup, what to leave out): frees the setup
constexpr uint64_t kSetupItem = 0xE3D22B2FE484F784ull;   // (setup) -> the item that stands for it
constexpr uint64_t kSetupIsFor = 0x68495DFA15517D68ull;  // (model, setup) -> BOOL
constexpr uint64_t kStore = 0xB06B500DCD937238ull;       // (vehicle, BOOL keep damage) -> a new record
constexpr uint64_t kForget = 0xBCFFB9AACDAD9EAEull;      // (record)
constexpr uint64_t kVariantOf = 0xDE8970004F3DF5DEull;   // (vehicle) -> its variant
constexpr uint64_t kItemOfVariant = 0x3B68CCEB6494CEB8ull;  // (variant) -> the item a shop registers it as
constexpr uint64_t kPresetOf = 0x383462BD52AD0E50ull;    // (vehicle)
constexpr uint64_t kItemValid = 0x77CCC02E92A2AE4Eull, kItemInfo = 0x4023EC4D016F5443ull;  // (item, 0); (item, 40 bytes*, 0)
constexpr uint64_t kSlotCount = 0xA86288EFBB6EAF97ull, kSlotInfo = 0x817C893075642F24ull;  // (group, 0); (group, i, 12 bytes*, 0)
constexpr uint64_t kInSlot = 0x60C53ABAFCC11B47ull;      // (inventory, guid*, slot) -> how many
constexpr uint32_t kStockPreset = 0xA9A65866u;
constexpr uint64_t kInventoryOf = 0x5C09919CEC2DCB5Dull;  // (ped) -> inventory
constexpr int kRegisteredDecor = 0x05C88851;             // the game's mark on a car registered with it

struct Car {
    uint64_t guid[2] = {}, parent[2] = {};  // parent: its garage's
    uint32_t item = 0, slot = 0, property = 0, record = 0;
    int garage = 0, spot = 0;  // from 1; garage 0: it's out
    bool out() const { return !garage; }
    uint32_t serial = 0;       // the item's own number, as its data has it
    uint64_t model = 0;        // the item's model
    std::string name;          // "": a version the list has no name for
    std::string was;           // replaced: what the item and the phone still call it (name is what it is)
};
std::vector<Car> g_cars;
std::vector<Car> g_out;  // yours, but out of their garages. slot and property: the place they came from, as their data has it
struct Garage { uint64_t guid[2] = {}; uint32_t item = 0, property = 0; int number = 0; };
std::vector<Garage> g_garages;
std::string g_why;  // the list is empty: why
double g_readAt = -100;
int g_page = -1, g_ask = -1;
Car g_pick;

struct Pending { bool on = false; Vehicle v; Car car; double at = 0; bool add = false; Car goes; };  // goes: one that's out, replaced
Pending g_pending;

// What was replaced, kept in garage.ini: a record, its item's model, the model put in. Only a hint of where to look: what a
// record holds is asked of the game (realOf) once for each time you're loaded in, since an older save has the old vehicle back.
struct Swap { uint64_t item = 0, model = 0; };
std::map<uint32_t, Swap> g_swaps;
std::map<uint32_t, uint64_t> g_real;  // record -> the model in it, asked since you were loaded in; 0: the game didn't say
Ped g_realFor;
bool g_swapsRead = false;
std::wstring swapsPath() { return util::dataDir() + L"garage.ini"; }
void readSwaps() {
    if (g_swapsRead) return;
    g_swapsRead = true;
    util::Ini ini;
    ini.load(swapsPath());
    for (const auto& kv : ini.kv) {
        unsigned r = 0;
        unsigned long long a = 0, b = 0;
        if (sscanf(kv.first.c_str(), "%x", &r) == 1 && sscanf(kv.second.c_str(), "%llx %llx", &a, &b) == 2 && r && a && b) g_swaps[r] = {a, b};
    }
}
void keepSwap(uint32_t record, uint64_t item, uint64_t model) {
    readSwaps();
    const auto f = g_swaps.find(record);
    if (item == model ? f == g_swaps.end() : f != g_swaps.end() && f->second.item == item && f->second.model == model) return;
    if (item == model) g_swaps.erase(f);
    else g_swaps[record] = {item, model};
    util::Ini ini;
    for (const auto& s : g_swaps)
        ini.kv.push_back({util::fmt("%08X", s.first), util::fmt("%016llX %016llX", (unsigned long long)s.second.item, (unsigned long long)s.second.model)});
    ini.save(swapsPath(), "# Kerosene: garage vehicles replaced with another (record = the old model, the new one)\n");
}
// The one model a setup is of; 0 when the game says none, or more than one.
uint64_t modelOfSetup(uint32_t setup) {
    uint64_t found = 0;
    if (!setup || !game::nativeOk(kSetupIsFor)) return 0;
    for (const models::Model& m : models::list(models::VEHICLES)) {
        if (m.key == found || !vh::invoke<BOOL>(kSetupIsFor, Any(m.key), int(setup))) continue;
        if (found) return 0;
        found = m.key;
    }
    return found;
}
// The model a record really holds. Each look makes the game a setup it only frees by putting it on a vehicle, so it's asked
// for a vehicle known to be replaced or picked on the page, never for the whole list.
uint64_t realOf(uint32_t record, bool again) {
    const Ped p = game::me();
    if (!(p == g_realFor)) g_real.clear(), g_realFor = p;
    const auto f = g_real.find(record);
    if (f != g_real.end() && !again) return f->second;
    if (!record || !game::nativeOk(kSetupOf)) return 0;
    const uint32_t setup = vh::invoke<Hash>(kSetupOf, int(record), 0, Any(0));
    const uint64_t model = modelOfSetup(setup);
    util::log("garage: record %08X holds %s (setup %08X)", record, model ? models::vehicleName(model).c_str() : "a model the game doesn't name", setup);
    return g_real[record] = model;
}

bool canDo() {
    for (uint64_t n : {kAllRecords, kUpdate, kKeepsDamage})
        if (!game::nativeOk(n)) return false;
    return true;
}
std::vector<uint32_t> records() {
    alignas(16) uint64_t buf[8] = {};
    vh::invoke<void>(kAllRecords, reinterpret_cast<Any>(buf), TRUE);
    std::vector<uint32_t> ids = vpresets::hashList(buf[0]);
    // A small number could be anything: a record's id is a hash
    ids.erase(std::remove_if(ids.begin(), ids.end(), [](uint32_t i) { return i < 0x10000u; }), ids.end());
    return ids;
}
const std::unordered_map<uint32_t, uint64_t>& modelOfItem() {
    static std::unordered_map<uint32_t, uint64_t> m;
    if (m.empty())
        for (const models::Model& v : models::list(models::VEHICLES))
            m.emplace(util::joaat(("vehiclespec_" + v.name + "_base_spec_item").c_str()), v.key);
    return m;
}
int spotOf(uint32_t slot) {
    static std::unordered_map<uint32_t, int> m;
    if (m.empty())
        for (int i = 0; i < 40; ++i) m[util::joaat(util::fmt("slotid_vehicle_%d", i).c_str())] = i;
    const auto f = m.find(slot);
    return f == m.end() ? -1 : f->second;
}
bool isGarage(uint32_t item) {
    static const std::vector<uint32_t> g = [] {
        std::vector<uint32_t> v;
        for (int i = 1; i <= 9; ++i) v.push_back(util::joaat(util::fmt("garage_0%d", i).c_str()));
        return v;
    }();
    return std::find(g.begin(), g.end(), item) != g.end();
}
// The one id of the list found in a block of the game's data; two different ones are no answer.
uint32_t idIn(const uint8_t* p, size_t n, const std::vector<uint32_t>& ids) {
    uint32_t found = 0;
    for (size_t o = 0; o + 4 <= n; o += 4) {
        uint32_t v;
        memcpy(&v, p + o, 4);
        if (v == found || std::find(ids.begin(), ids.end(), v) == ids.end()) continue;
        if (found) return 0;
        found = v;
    }
    return found;
}
// What the game knows of an item: [1] its group, [2] what it is (joaat("Vehicle")), [6] its model.
bool infoOf(uint32_t item, uint32_t (&f)[16]) {
    memset(f, 0, sizeof f);
    for (uint64_t n : {kItemValid, kItemInfo})
        if (!game::nativeOk(n)) return false;
    alignas(16) uint32_t b[16] = {};
    if (!item || !vh::invoke<BOOL>(kItemValid, Hash(item), 0) || !vh::invoke<BOOL>(kItemInfo, Hash(item), Any(reinterpret_cast<uint64_t>(b)), 0)) return false;
    memcpy(f, b, sizeof f);
    return true;
}
bool isVehicle(uint32_t item) { uint32_t f[16]; return infoOf(item, f) && f[2] == util::joaat("Vehicle"); }
uint32_t plainItem(uint64_t model) {
    const models::Model* m = models::find(models::VEHICLES, model);
    const uint32_t item = m ? util::joaat(("vehiclespec_" + m->name + "_base_spec_item").c_str()) : 0;
    return isVehicle(item) ? item : 0;
}
// The item a shop would register this vehicle as; 0: the game has none for it.
uint32_t itemFor(const Vehicle& v) {
    if (game::nativeOk(kVariantOf) && game::nativeOk(kItemOfVariant)) {
        const uint32_t variant = vh::invoke<Hash>(kVariantOf, v);
        const uint32_t item = variant ? vh::invoke<Hash>(kItemOfVariant, Hash(variant)) : 0;
        util::log("garage: its variant %08X, the item for that %08X", variant, item);
        if (isVehicle(item)) return item;
    }
    return plainItem(game::modelOf(v));
}
// Whether a garage has this spot at all.
bool hasSlot(const Garage& at, uint32_t slot) {
    uint32_t f[16];
    if (!game::nativeOk(kSlotCount) || !game::nativeOk(kSlotInfo) || !infoOf(at.item, f)) return false;
    const int n = std::min(vh::invoke<int>(kSlotCount, Hash(f[1]), 0), 64);
    for (int i = 0; i < n; ++i) {
        alignas(16) uint32_t b[4] = {};
        if (vh::invoke<BOOL>(kSlotInfo, Hash(f[1]), i, Any(reinterpret_cast<uint64_t>(b)), 0) && b[0] == slot) return true;
    }
    return false;
}
// The first of a garage's spots with nothing in it; 0: it's full.
uint32_t freeSlot(int inventory, const Garage& at) {
    uint32_t f[16];
    for (uint64_t n : {kSlotCount, kSlotInfo, kInSlot})
        if (!game::nativeOk(n)) return 0;
    if (!infoOf(at.item, f)) return 0;
    const int n = std::min(vh::invoke<int>(kSlotCount, Hash(f[1]), 0), 64);
    for (int i = 0; i < n; ++i) {
        alignas(16) uint32_t b[4] = {};
        alignas(16) uint64_t g[4] = {at.guid[0], at.guid[1], 0, 0};
        if (vh::invoke<BOOL>(kSlotInfo, Hash(f[1]), i, Any(reinterpret_cast<uint64_t>(b)), 0) && spotOf(b[0]) >= 0 &&
            vh::invoke<int>(kInSlot, inventory, g, Hash(b[0])) <= 0)
            return b[0];
    }
    return 0;
}
// An item's data; false: the game gives none.
bool dataOf(int inventory, const uint64_t guid[2], uint32_t (&d)[16], uint64_t* object = nullptr) {
    memset(d, 0, sizeof d);
    if (!game::nativeOk(kFullItem)) return false;
    alignas(16) uint64_t g[4] = {guid[0], guid[1], 0, 0};
    const uint64_t at = uint64_t(vh::invoke<Any>(kFullItem, inventory, g));
    if (!vpresets::readable(at, sizeof(d))) return false;
    memcpy(d, reinterpret_cast<const void*>(at), sizeof(d));
    if (object) *object = at;
    return true;
}
// The item's data (a script object: 8 bytes of its class, then the fields): +0x0C slot, +0x14 the car's serial, +0x20 record,
// +0x24 flags, +0x28 property, +0x38 the preset (joaat of the stock one: A9A65866).
uint32_t recordOf(int inventory, Car& c, const inv::PartRec& rec, const std::vector<uint32_t>& ids, bool say) {
    uint32_t d[16];
    dataOf(inventory, c.guid, d);
    if (say) {
        std::string s;
        for (uint32_t v : d) s += util::fmt("%08X ", v);
        util::log("garage: item data %s", s.c_str());
    }
    c.serial = d[5];
    if (d[3] == c.slot && d[10] == c.property && c.slot && c.property) return d[8];  // 0: the game has none for it
    const auto listed = [&](uint32_t id) { return id && std::find(ids.begin(), ids.end(), id) != ids.end(); };
    if (game::nativeOk(kParkedAt)) {
        alignas(16) uint64_t out[2] = {};
        vh::invoke<BOOL>(kParkedAt, Hash(c.property), Hash(c.slot), reinterpret_cast<Any>(out));
        if (say) util::log("garage: place %08X in %08X: %08X", c.slot, c.property, uint32_t(out[0]));
        if (listed(uint32_t(out[0]))) return uint32_t(out[0]);
    }
    return idIn(rec.b + 0x28, sizeof(rec.b) - 0x28, ids);
}

void nameIt(Car& c, bool again);
void modelOf(Car& c) {
    const auto f = modelOfItem().find(c.item);
    uint32_t of[16];
    if (f != modelOfItem().end()) c.model = f->second;
    else if (infoOf(c.item, of))  // a version of a model, named as the model
        for (const models::Model& v : models::list(models::VEHICLES))
            if (util::joaat(v.name.c_str()) == of[6]) { c.model = v.key; break; }
    if (c.model) c.name = models::vehicleName(c.model);
}
void read() {
    g_cars.clear();
    g_out.clear();
    g_garages.clear();
    g_why.clear();
    g_readAt = util::now();
    if (!canDo()) { g_why = "The game version you're on can't do this"; return; }
    const Ped p = game::me();
    const int id = p.valid() ? vh::invoke<int>(kInventoryOf, p) : -1;
    uint64_t root[2];
    if (id == -1 || !inv::rootOf(id, root)) { g_why = "Your garages can't be read now: be Jason or Lucia, out of a mission"; return; }
    const std::vector<uint32_t> ids = records();
    struct Node { uint64_t g[2]; uint32_t item, parent, grand; int depth; };
    std::vector<Node> stack{{{root[0], root[1]}, 0, 0, 0, 0}};
    int seen = 0, garages = 0;
    while (!stack.empty() && seen < 20000) {
        const Node n = stack.back();
        stack.pop_back();
        inv::PartRec cur;
        if (!inv::recOf(id, n.g, &cur)) continue;
        const bool garage = isGarage(n.item);
        if (garage) {
            Garage at;
            memcpy(at.guid, n.g, 16);
            at.item = n.item, at.property = n.grand, at.number = ++garages;
            g_garages.push_back(at);
        }
        for (uint32_t i = 0; i < cur.kids(); ++i) {
            inv::PartRec k;
            if (!inv::childOf(id, n.g, i, &k)) continue;
            ++seen;
            const int spot = garage ? spotOf(k.slot()) : -1;
            if (spot >= 0) {
                Car c;
                memcpy(c.guid, k.b, 16), memcpy(c.parent, n.g, 16);
                c.item = k.item(), c.slot = k.slot(), c.property = n.grand, c.garage = garages, c.spot = spot + 1;
                modelOf(c);
                c.record = recordOf(id, c, k, ids, false);
                g_cars.push_back(c);
                continue;
            }
            // One that's out is moved from its garage to a place of its own; its data stays with it
            if (!garage && !isGarage(k.item()) && isVehicle(k.item())) {
                Car c;
                uint32_t d[16];
                memcpy(c.guid, k.b, 16), memcpy(c.parent, n.g, 16);
                c.item = k.item();
                const bool has = dataOf(id, c.guid, d) && (d[5] || d[8]);
                util::log("garage: outside: item %08X, slot %08X in %08X, serial %08X, record %08X, from %08X in %08X", c.item, k.slot(), n.item, d[5], d[8], d[3], d[10]);
                if (has) {
                    c.serial = d[5], c.record = d[8], c.slot = d[3], c.property = d[10];
                    modelOf(c);
                    g_out.push_back(c);
                    continue;
                }
            }
            // Not the wardrobe, the weapon locker, the ammo or the pockets: thousands of records, no garage in them
            const uint32_t item = k.item();
            if ((!k.kids() && !isGarage(item)) || n.depth >= 8 || item == 0x350BCC77u || item == 0x7A2BBA25u || item == 0xB0117842u || item == 0xDFB35A06u) continue;
            Node m;
            memcpy(m.g, k.b, 16);
            m.item = item, m.parent = n.item, m.grand = n.parent, m.depth = n.depth + 1;
            stack.push_back(m);
        }
    }
    // One record, one vehicle: anything else was read wrong
    for (size_t i = 0; i < g_cars.size(); ++i)
        for (size_t j = i + 1; j < g_cars.size(); ++j)
            if (g_cars[i].record && g_cars[i].record == g_cars[j].record) g_cars[i].record = g_cars[j].record = 0;
    util::log("garage: %d garages, %d vehicles, %d stored records, %d inventory records read", garages, int(g_cars.size()), int(ids.size()), seen);
    for (const Car& c : g_cars)
        util::log("garage: %d, spot %d: item %08X (%s), property %08X, record %08X", c.garage, c.spot, c.item, c.name.c_str(), c.property, c.record);
    for (Car& c : g_cars) nameIt(c, false);
    for (Car& c : g_out) nameIt(c, false);
    if (g_cars.empty()) g_why = garages ? "Your garages are empty" : "No garage found";
}
// A replaced vehicle by its real name.
void nameIt(Car& c, bool again) {
    readSwaps();
    if (!c.record || !c.model || (!again && !g_swaps.count(c.record))) return;
    const uint64_t real = realOf(c.record, again);
    if (!real) return;
    keepSwap(c.record, c.model, real);
    c.was = real == c.model ? std::string() : models::vehicleName(c.model);
    c.name = models::vehicleName(real);
}
std::string label(const Car& c) {
    return c.name.empty() ? util::fmt(i18n::tr("Vehicle %08X").c_str(), c.item) : c.name;
}
bool flies(uint64_t key) {
    const models::Model* m = models::find(models::VEHICLES, key);
    if (!m) return false;
    for (const char* no : {"Boats", "Helicopters", "Planes", "Trailers & Trains"})
        if (m->category == no) return true;
    return false;
}

// The item in a garage's spot made another: tried first (one bit of the data of the item there written), then the spot cleared, the
// item put in and its data written, each looked for in the inventory before the next. A step that fails has the old item
// put back the same way; for a spot that was free, it's cleared again.
struct Goal { uint32_t item = 0, d[16] = {}; };
struct Job {
    enum Step { Off, Try, Clear, Put, Write, Drop } step = Off;
    enum What { Replace, Rename, Add } what = Replace;
    Car c;            // the spot (parent, slot) and who was in it
    Goal now, old;    // old.item 0: the spot was free
    bool undo = false, sent = false;
    uint32_t request = 0;
    int tries = 0;
    double until = 0, next = 0;
    Vehicle v;        // the vehicle put in, when there is one
    Ped me;
    uint64_t model = 0;
    std::string in, out;
    Car goes;         // Add: one that's out, taken out once the new one is in (Drop)
    bool kept = false;  // it couldn't be
};
Job g_job;
// Put in a garage from here: the car itself has no mark of the game's until it's brought out, so Make It My Personal Vehicle would
// have the game register it a second time.
std::vector<Vehicle> g_putIn;
void wentIn(const Vehicle& v) {
    if (!v.valid()) return;
    if (g_putIn.size() >= 16) g_putIn.erase(g_putIn.begin());
    g_putIn.push_back(v);
}
bool atWork() { return g_pending.on || g_job.step != Job::Off || personalVehicle::running(); }  // the garage is being changed
constexpr double kPatience = 5.0;

int myInventory() { const Ped p = game::me(); return p.valid() ? vh::invoke<int>(kInventoryOf, p) : -1; }
bool inSpot(int inventory, const uint64_t parent[2], uint32_t slot, inv::PartRec* out) {
    inv::PartRec up;
    if (!inv::recOf(inventory, parent, &up)) return false;
    for (uint32_t i = 0; i < up.kids(); ++i)
        if (inv::childOf(inventory, parent, i, out) && out->slot() == slot) return true;
    return false;
}
bool recordThere(uint32_t record) { return record && game::nativeOk(kSetupOf) && vh::invoke<Hash>(kSetupOf, int(record), 0, Any(0)) != 0; }
uint32_t presetOf(const Vehicle& v) {
    const uint32_t p = game::nativeOk(kPresetOf) ? vh::invoke<Hash>(kPresetOf, v) : 0;
    return p ? p : kStockPreset;
}
void holds(uint32_t record, uint64_t item, uint64_t model) {
    if (!item || !model) return;
    if (!(game::me() == g_realFor)) g_real.clear(), g_realFor = game::me();
    g_real[record] = model;  // seen going in, whatever the game says of the setup
    keepSwap(record, item, model);
}
constexpr uint64_t kDecorExists = 0xCB9B2320262E3240ull, kDecorInt = 0x889D0264BB249D8Dull;
constexpr int kSerialDecor = 0x45EEBD7D;  // the scripts' mark on a car of yours that's out: its number
constexpr float kNear = 150.f;
uint32_t serialOf(const Vehicle& v) {
    if (!game::nativeOk(kDecorExists) || !game::nativeOk(kDecorInt) || !DECORATOR::DECOR_EXIST_ON(v, kSerialDecor)) return 0;
    return uint32_t(DECORATOR::DECOR_GET_INT(v, kSerialDecor));
}
bool goneFrom(int inventory, const Car& c) {
    inv::PartRec up, k;
    if (!inv::recOf(inventory, c.parent, &up)) return false;  // can't tell
    for (uint32_t i = 0; i < up.kids(); ++i)
        if (inv::childOf(inventory, c.parent, i, &k) && !memcmp(k.b, c.guid, 16)) return false;
    return true;
}
// The car itself, when it's near you: by its number, never by its model.
void removeNear(const Car& c) {
    int n = 0;
    if (c.serial)
        for (Vehicle v : game::nearbyVehicles(kNear, 256)) {
            if (v == g_job.v || v == game::vehicle() || serialOf(v) != c.serial) continue;
            ++n;
            const bool gone = game::deleteEntity(v);
            util::log("garage: %s (%08X) near you: %s", c.name.c_str(), c.serial, gone ? "removed" : "the game kept it");
        }
    if (!n) util::log("garage: %s (%08X) isn't within %.0f m", c.name.c_str(), c.serial, kNear);
}
void to(Job::Step step) { g_job.step = step, g_job.sent = false, g_job.request = 0, g_job.tries = 0, g_job.until = 0; }
void over(bool done, bool lost) {
    Job& j = g_job;
    const char *in = j.in.c_str(), *out = j.out.c_str();
    j.step = Job::Off;
    g_readAt = -100;
    util::log("garage: %s, garage %d, spot %d: %s", in, j.c.garage, j.c.spot, lost ? "failed, and not put back" : done ? "done" : j.undo ? "undone" : "not taken");
    if (lost) return util::answer("That went wrong: don't save. Load your last save, and send ViceHook.log");
    if (j.what == Job::Add) {
        if (!done) {
            if (j.now.d[8] && game::nativeOk(kForget)) vh::invoke<void>(kForget, int(j.now.d[8]));
            return util::answer("The game didn't take it: nothing was added. Please send ViceHook.log");
        }
        wentIn(j.v);
        if (!j.goes.item) return util::answer("%s is in garage %d, spot %d. Save to a new slot and load it before you bring it out", in, j.c.garage, j.c.spot);
        if (j.kept) return util::answer("%s is in garage %d, spot %d, but %s couldn't be taken out: you have both. Please send ViceHook.log", in, j.c.garage, j.c.spot, out);
        removeNear(j.goes);
        return util::answer("%s took the place of %s: garage %d, spot %d. Save to a new slot and load it before you bring it out", in, out, j.c.garage, j.c.spot);
    }
    const uint64_t item = done ? j.model : j.c.model;
    holds(j.undo || !done ? j.old.d[8] : j.now.d[8], item, j.model);
    if (j.what == Job::Rename) return done ? util::answer("The phone app calls it %s now. Save to a new slot and load it before you bring it out", in)
                                           : util::answer("The game didn't take the new name: nothing changed. Please send ViceHook.log");
    if (done) util::answer("%s took the place of %s, by name too. Save to a new slot and load it before you bring it out", in, out);
    else util::answer("%s took the place of %s, but the phone app keeps the old name. Please send ViceHook.log", in, out);
}
void failed() {
    Job& j = g_job;
    util::log("garage: step %d failed%s, request %08X, state %d", int(j.step), j.undo ? " while undoing" : "", j.request, itemreq::state(myInventory(), j.request));
    if (j.step == Job::Drop) return j.kept = true, over(true, false);  // the new one is in: that stays
    if (j.undo) return over(false, true);
    if (j.step == Job::Try) return over(false, false);  // nothing was changed
    j.undo = true;
    to(j.step == Job::Clear ? Job::Write : Job::Clear);  // not taken out: only its data to put back
}
void work(double now) {
    Job& j = g_job;
    if (now < j.next) return;
    j.next = now + 0.1;
    const int id = myInventory();
    if (!(game::me() == j.me) || id == -1) { util::log("garage: you changed during it: step %d left", int(j.step)); return over(false, j.step != Job::Try); }
    Goal& goal = j.undo ? j.old : j.now;
    inv::PartRec there;
    const bool full = inSpot(id, j.c.parent, j.c.slot, &there);
    uint32_t d[16];
    // What the game says of the one sent: 5 done, 6 failed, 0 or less: it no longer knows it
    const int state = j.sent ? itemreq::state(id, j.request) : 5;
    const bool wait = state > 0 && state != 5 && state != 6 && now <= j.until;
    const bool gone = state == 6 || now > j.until;
    const auto ask = [&](uint32_t request) {
        j.sent = true, j.request = request, j.until = now + kPatience;
        if (!request) failed();
    };
    switch (j.step) {
        case Job::Try: {
            if (!full || there.item() != j.old.item) return failed();
            uint64_t g[2];
            memcpy(g, there.b, 16);
            Goal other = j.old;
            other.d[14] ^= 1;  // one bit of its preset, so it shows that the game wrote it; put back with whatever comes next
            if (!j.sent) return ask(itemreq::setData(id, g, j.old.item, other.d));
            if (wait) return;
            if (dataOf(id, g, d) && d[14] == other.d[14] && d[8] == other.d[8]) return to(Job::Clear);
            if (gone) return failed();
            return;
        }
        case Job::Clear: {
            if (wait) return;
            if (!full) return goal.item ? to(Job::Put) : over(false, false);
            uint64_t g[2];
            memcpy(g, there.b, 16);
            if (!j.sent) return ask(itemreq::remove(id, g, there.item()));
            if (gone) return failed();
            return;
        }
        case Job::Put:
            if (wait) return;
            if (full && there.item() == goal.item) {
                if (!recordThere(goal.d[8])) {  // gone with the old item: stored again, if the vehicle is still here
                    const uint32_t again = !j.undo && game::exists(j.v) && game::nativeOk(kStore) ? uint32_t(vh::invoke<int>(kStore, j.v, FALSE)) : 0;
                    util::log("garage: record %08X is gone, stored again as %08X", goal.d[8], again);
                    if (!again) return over(false, true);
                    j.now.d[8] = j.old.d[8] = again;
                }
                return to(Job::Write);
            }
            if (!j.sent) return ask(itemreq::add(id, goal.item, j.c.parent, j.c.slot));
            if (gone) return failed();
            return;
        case Job::Write: {
            if (wait) return;
            if (!full || there.item() != goal.item) return failed();
            uint64_t g[2];
            memcpy(g, there.b, 16);
            if (j.sent && dataOf(id, g, d)) {
                bool same = true;
                for (int i : {3, 5, 8, 10}) same = same && d[i] == goal.d[i];  // slot, serial, record, property
                if (same) return j.goes.item && !j.undo ? to(Job::Drop) : over(!j.undo, false);
            }
            if (j.sent && !gone) return;
            if (j.tries++ >= 3) return failed();
            j.request = itemreq::setData(id, g, goal.item, goal.d);
            j.sent = j.request != 0, j.until = now + kPatience;  // refused: again the next time
            return;
        }
        case Job::Drop:
            if (wait) return;
            if (j.sent && goneFrom(id, j.goes)) return over(true, false);
            if (!j.sent) return ask(itemreq::remove(id, j.goes.guid, j.goes.item));
            if (gone) return failed();
            return;
        default: return;
    }
}
// c's item made one for model (item), its record left as it is. False: can't be done here, and nothing was changed.
bool begin(Job::What what, const Car& c, uint32_t item, uint64_t model, const Vehicle& v, const std::string& in, const std::string& out) {
    uint64_t object = 0;
    Job j;
    const int id = myInventory();
    if (!item || id == -1 || !dataOf(id, c.guid, j.old.d, &object) || j.old.d[3] != c.slot || j.old.d[10] != c.property || !itemreq::ready(object)) {
        util::log("garage: %s not made its own entry: item %08X, data for %08X in %08X", in.c_str(), item, j.old.d[3], j.old.d[10]);
        return false;
    }
    j.old.item = c.item, j.now = j.old, j.now.item = item;
    j.now.d[8] = j.old.d[8] = c.record;
    if (what == Job::Replace) j.old.d[14] = j.now.d[14] = presetOf(v);
    j.what = what, j.c = c, j.model = model, j.v = v, j.me = game::me(), j.in = in, j.out = out;
    g_job = j;
    to(Job::Try);
    return true;
}

bool mayGoIn(const Vehicle& v) {
    if (atWork()) return util::answer("Wait: the last one isn't done yet"), false;
    if (!game::exists(v)) return util::answer("Get in a vehicle first"), false;
    if (flies(game::modelOf(v))) return util::answer("Only cars, trucks and bikes go in a garage"), false;
    if (game::nativeOk(0xCB9B2320262E3240ull) && DECORATOR::DECOR_EXIST_ON(v, kRegisteredDecor))
        return util::answer("This vehicle is registered already"), false;
    const uint32_t serial = serialOf(v);
    if (serial) read();  // it may have become your personal vehicle a moment ago
    if (serial && std::any_of(g_out.begin(), g_out.end(), [&](const Car& c) { return c.serial == serial; }))
        return util::answer("This vehicle is yours already"), false;
    return true;
}
Car* again(const Car& want) {  // the garages as they are now
    read();
    for (std::vector<Car>* cars : {&g_cars, &g_out})
        for (Car& o : *cars)
            if (o.guid[0] == want.guid[0] && o.guid[1] == want.guid[1] && o.item == want.item && o.slot == want.slot) return &o;
    util::answer("Your garages changed: pick the vehicle again");
    return nullptr;
}
void startAdd(const Car* goes = nullptr);
// Asked and checked, then the tracker off, then the record: with the tracker on, the record would keep it.
void start() {
    const Vehicle v = game::vehicle();
    if (!mayGoIn(v)) return;
    Car* c = again(g_pick);
    if (!c) return;
    if (c->out()) { const Car goes = *c; return startAdd(&goes); }
    if (!c->record) {
        inv::PartRec rec;
        const int id = myInventory();
        if (inv::recOf(id, c->guid, &rec)) recordOf(id, *c, rec, records(), true);
        return util::answer("Nothing changed: the game's record of that vehicle can't be found");
    }
    vtrackers::watch(v, true, std::string(), true);
    util::answer("Replacing it: stay in the vehicle");
    g_pending = {true, v, *c, util::now() + 1.5, false};
}
// Another vehicle has this place, as the game knows places: a property and a slot in it, not which of its garages.
bool placeOf(const std::vector<Car>& cars, uint32_t property, uint32_t slot) {
    return std::any_of(cars.begin(), cars.end(), [&](const Car& c) { return c.property == property && c.slot == slot; });
}
// Whether the game's scripts look in this garage: of two for one property, the one with vehicles in it (see the top).
bool gameUses(const Garage& g) {
    const auto n = std::count_if(g_garages.begin(), g_garages.end(), [&](const Garage& o) { return o.property == g.property; });
    return n < 2 || std::any_of(g_cars.begin(), g_cars.end(), [&](const Car& c) { return c.parent[0] == g.guid[0] && c.parent[1] == g.guid[1]; });
}
// The next free spot, in the order of the garages; for one that replaces a car that's out, that car's own spot first.
void startAdd(const Car* goes) {
    const Vehicle v = game::vehicle();
    if (!mayGoIn(v)) return;
    if (!game::nativeOk(kStore) || !game::nativeOk(kForget)) return util::answer("The game version you're on can't do this");
    read();
    const int id = myInventory();
    const Garage* at = nullptr;
    bool passed = false, atHome = false, own = false;
    Car c;
    for (const Garage& g : g_garages) {
        uint32_t slot = freeSlot(id, g);
        inv::PartRec there;
        if (goes && goes->property == g.property && spotOf(goes->slot) >= 0 && gameUses(g) && !placeOf(g_cars, g.property, goes->slot) &&
            hasSlot(g, goes->slot) && !inSpot(id, g.guid, goes->slot, &there))
            slot = goes->slot, at = nullptr, atHome = own = true;
        else if (own) continue;
        const bool no = slot && (!gameUses(g) || placeOf(g_cars, g.property, slot));
        const bool home = slot && placeOf(g_out, g.property, slot);  // of one that's out: only when there's no other
        util::log("garage: %d (item %08X, property %08X): free %08X%s", g.number, g.item, g.property, slot, no ? ", not one the game uses" : home ? ", of one that's out" : "");
        passed = passed || no;
        if (!slot || no || (at && (home || !atHome))) continue;
        at = &g, atHome = home;
        memcpy(c.parent, g.guid, 16);
        c.slot = slot, c.property = g.property, c.garage = g.number, c.spot = spotOf(slot) + 1;
    }
    if (!at && passed) return util::answer("No free spot the game can use: replace a vehicle instead");
    if (!at) return util::answer(g_garages.empty() ? "No garage found" : "Every garage is full: replace a vehicle instead");
    vtrackers::watch(v, true, std::string(), true);
    util::answer(goes ? "Replacing it: stay in the vehicle" : "Adding it: stay in the vehicle");
    g_pending = {true, v, c, util::now() + 1.5, true, goes ? *goes : Car()};
}
void finishAdd(const Vehicle& v, const Car& c, const std::string& mine) {
    const int id = myInventory();
    Job j;
    uint64_t object = 0;
    // Laid out as the data of a vehicle you have in a garage; the fields as the game fills them
    for (const Car& o : g_cars)
        if (!object && (!dataOf(id, o.guid, j.now.d, &object) || j.now.d[3] != o.slot || j.now.d[10] != o.property)) object = 0;
    const uint32_t item = itemFor(v);
    if (!item) return util::answer("The game has no garage entry for this vehicle: replace one instead");
    if (!object || !itemreq::ready(object)) {
        util::log("garage: %s not added: item %08X, data %s", mine.c_str(), item, object ? "found" : "of no vehicle");
        return util::answer(g_cars.empty() ? "Put any car in a garage first: Kerosene needs one to go by" : "This can't be done yet. Please send ViceHook.log");
    }
    const uint32_t record = uint32_t(vh::invoke<int>(kStore, v, FALSE));
    if (!record || record == 0xFFFFFFFFu) return util::answer("The game refused to store it: nothing changed");
    uint32_t serial = record;
    for (bool taken = true; taken;) {
        serial = util::joaat(util::fmt("%08X %.3f", serial, util::now()).c_str());
        taken = !serial || serial == 0x58AA0CBEu || serial == 0xFBC312FDu || serial == 0xFDC63D86u;  // the game's own three
        for (const Car& o : g_cars) taken = taken || o.serial == serial;
        for (const Car& o : g_out) taken = taken || o.serial == serial;
    }
    const uint32_t d[14] = {0, c.slot, 0, serial, 0, 0, record, 0x30, c.property, 0, 0, 1, presetOf(v), 0};
    memcpy(j.now.d + 2, d, sizeof d);
    j.goes = g_pending.goes, j.out = label(j.goes);
    j.now.item = item, j.what = Job::Add, j.c = c, j.model = game::modelOf(v), j.v = v, j.me = game::me(), j.in = mine;
    util::log("garage: %s stored as %08X, item %08X, serial %08X, for garage %d, spot %d", mine.c_str(), record, item, serial, c.garage, c.spot);
    inv::PartRec there;
    if (inSpot(id, c.parent, c.slot, &there)) {
        vh::invoke<void>(kForget, int(record));
        return util::answer("Your garages changed: try again");
    }
    g_job = j;
    to(Job::Put);
}
void finish() {
    const Vehicle v = g_pending.v;
    const Car c = g_pending.car;
    g_pending.on = false;
    if (!game::exists(v) || !(game::vehicle() == v)) return util::answer("Nothing changed: stay in the vehicle until it's done");
    const std::string mine = models::vehicleName(game::modelOf(v));
    if (g_pending.add) return finishAdd(v, c, mine);
    const BOOL keeps = vh::invoke<BOOL>(kKeepsDamage, int(c.record));
    const bool done = vh::invoke<BOOL>(kUpdate, v, int(c.record), keeps) != FALSE;
    util::log("garage: %s over %s (record %08X, item %08X): %d", mine.c_str(), c.name.c_str(), c.record, c.item, done);
    if (!done) return util::answer("The game refused it: nothing changed. Its record of that vehicle isn't there");
    wentIn(v);
    const uint64_t model = game::modelOf(v);
    const uint32_t item = itemFor(v);
    g_readAt = -100;
    if (item == c.item) {
        holds(c.record, c.model, model);
        return util::answer("%s took the place of %s. Save to a new slot and load it before you bring it out", mine.c_str(), label(c).c_str());
    }
    if (begin(Job::Replace, c, item, model, v, mine, label(c))) return;
    holds(c.record, c.model, model);
    if (!item) return util::answer("%s took the place of %s. The game has no name for it, so its phone app keeps the old one", mine.c_str(), label(c).c_str());
    util::answer("%s took the place of %s, but the phone app keeps the old name. Please send ViceHook.log", mine.c_str(), label(c).c_str());
}
// One replaced before (beta 9 and older): its entry made one of what's really in it.
void rename() {
    if (atWork()) return util::answer("Wait: the last one isn't done yet");
    Car* c = again(g_pick);
    if (!c) return;
    const uint64_t real = realOf(c->record, false);
    if (!c->record || !real || real == c->model) return util::answer("Nothing to change: its name is right");
    const uint32_t item = plainItem(real);
    if (!item) return util::answer("The game has no garage entry for this vehicle: its name stays");
    if (begin(Job::Rename, *c, item, real, Vehicle(), c->name, c->was)) return util::answer("Changing its name");
    util::answer("This can't be done yet. Please send ViceHook.log");
}

void details() {
    read();
    if (!g_why.empty()) util::log("garage: %s", g_why.c_str());
    const int id = vh::invoke<int>(kInventoryOf, game::me());
    const std::vector<uint32_t> ids = records();
    for (Car& c : g_cars) {
        inv::PartRec rec;
        if (!inv::recOf(id, c.guid, &rec)) continue;
        std::string s;
        for (int o = 0; o < int(sizeof(rec.b)); o += 4) s += util::fmt("%08X ", rec.u32(o));
        util::log("garage: record %s", s.c_str());
        recordOf(id, c, rec, ids, true);
    }
    std::string list;
    for (uint32_t r : ids) list += util::fmt("%08X ", r);
    util::log("garage: the game's list of records: %s", list.c_str());
    for (const Garage& g : g_garages) util::log("garage: %d (item %08X, property %08X): free %08X", g.number, g.item, g.property, freeSlot(id, g));
    uint32_t d[16];
    uint64_t object = 0;
    if (!g_cars.empty() && dataOf(id, g_cars[0].guid, d, &object)) util::log("garage: the game's requests: %s", itemreq::ready(object) ? "found" : "not found");
    if (itemreq::typesWritten()) util::answer("Written: please send ViceHook.log and garage_types.bin from the Kerosene folder");
    else util::answer("Garage details written to the log: %d vehicles", int(g_cars.size()));
    ui::refresh();
}

void buildAsk(ui::Menu& m) {
    m.info("Out", "The vehicle in your garage that goes.", [] { return label(g_pick); })
        .info("In", "The vehicle you're in, which takes its place.", [] {
            const Vehicle v = game::vehicle();
            return game::exists(v) ? models::vehicleName(game::modelOf(v)) : i18n::tr("None");
        })
        .action("Replace It", "The garage vehicle is gone for good once the game saves. Make a separate save first: loading it is the only "
                "way back.", [] { start(); })
        .action("Good to Know", "Its entry in the garage is made new too, as a shop does it. The game goes through your garages again only when a "
                "save is loaded: save to a new slot and load it before you bring the vehicle out.", [] {});
    if (!g_pick.was.empty() && !g_pick.out())
        m.action("Correct Its Name", util::fmt(i18n::tr("The phone app still calls this %s. This gives it its real name there. Make a separate save first.").c_str(),
                                               g_pick.was.c_str()), [] { rename(); });
}
// The model that's really in it, for its picture.
uint64_t realModel(const Car& c) {
    const uint64_t real = c.was.empty() || !c.record ? 0 : realOf(c.record, false);
    return real ? real : c.model;
}
void build(ui::Menu& m) {
    if (util::now() - g_readAt > 5) read();
    m.action("How It Works", "Sit in the vehicle you want to keep and pick the garage vehicle it replaces. The shops aren't needed, so "
           "they can't refuse it.", [] {});
    for (const Car& c : g_cars)
        m.link(label(c), g_ask, util::fmt(i18n::tr("Garage %d, spot %d.").c_str(), c.garage, c.spot) +
               (c.was.empty() ? "" : " " + util::fmt(i18n::tr("The phone still calls it %s.").c_str(), c.was.c_str())),
               [c] { g_pick = c; nameIt(g_pick, true); if (g_pick.name != c.name) g_readAt = -100; })
            .picture("base_vehicle", realModel(c));
    if (g_cars.empty()) m.info(g_why, "Nothing to replace here.");
    for (const Car& c : g_out)
        m.link(util::fmt(i18n::tr("%s (outside)").c_str(), label(c).c_str()), g_ask, "Out of its garage. When it's replaced, the car itself is removed too if it's near you.",
               [c] { g_pick = c; })
            .picture("base_vehicle", realModel(c));
    m.action("Add to the Next Free Spot", "Puts a copy of the vehicle you're in into the first free spot of your garages, as if a shop "
             "registered it. Make a separate save first.", [] { startAdd(); });
    m.action("Read Again", "Looks through your garages again.", [] {
         read();
         ui::refresh();
         if (g_why.empty() || !g_out.empty()) util::answer("Looked again: %d vehicles in your garages, %d outside", int(g_cars.size()), int(g_out.size()));
         else util::answer("Looked again: %s", i18n::tr(g_why).c_str());  // the page looks the same when nothing changed
     })
        .action("Write Garage Details to the Log", "Changes nothing. If something here doesn't work, send ViceHook.log with it: "
                "it shows how your garage is stored.", [] { details(); });
}
}  // namespace

const char* clash(const Vehicle& v) {
    if (atWork()) return "Wait: the last one isn't done yet";
    if (v.valid() && std::find(g_putIn.begin(), g_putIn.end(), v) != g_putIn.end())
        return "This one is in your garage already. Save, load that save and bring it out, then make it your personal vehicle";
    return nullptr;
}

int buildMenu() {
    if (g_page >= 0) return g_page;
    g_page = ui::create("Replace a Garage Vehicle", "vehicle_shop");
    g_ask = ui::create("Replace It", "vehicle_shop");
    for (int id : {g_page, g_ask}) ui::get(id).remember = false;
    ui::get(g_page).rebuild = build;
    ui::get(g_ask).rebuild = buildAsk;
    return g_page;
}
// The vehicle to show for the one the phone app has highlighted: a replaced one is known to the phone by its old model. With
// two of that model in your garages, only the one whose number matches; else it's left as the phone has it.
uint64_t phoneModel(uint64_t key, uint32_t serial, uint32_t saveKey) {
    readSwaps();
    bool any = false;
    for (const auto& s : g_swaps) any = any || s.second.item == key;
    if (!any) return key;
    if (g_cars.empty() || !(game::me() == g_realFor)) read();
    const Car* only = nullptr;
    int same = 0;
    for (const Car& c : g_cars) {
        if (c.model != key) continue;
        ++same, only = &c;
        if (c.record && (c.record == serial || c.record == saveKey || (c.serial && (c.serial == serial || c.serial == saveKey)))) { same = 1; break; }
    }
    if (same != 1 || !only->record || !g_swaps.count(only->record)) return key;
    const uint64_t real = realOf(only->record, false);
    return real ? real : key;
}
void tick(double now) {
    if (g_pending.on && now >= g_pending.at) finish();
    if (g_job.step != Job::Off) work(now);
}
}  // namespace vgarage
