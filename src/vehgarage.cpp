// Kerosene - Replace a Garage Vehicle (the PS5 build, beta 6): the vehicles in your garages, and one of them made the
// vehicle you're in, for models the shops won't register.
//
// How the game keeps an owned vehicle: an item in the story inventory (property > its garage > the vehicle, in the slot
// joaat("slotid_vehicle_N"), the item named vehiclespec_<model>_base_spec_item) and a record in the game's list of
// stored vehicles (its variant, parts and paint) that the item points to. Only the record is written here, with the call the
// game's scripts use to store a vehicle again: no item is added, moved or removed, so a garage can't lose a place.
// The item keeps the old model's name: what the game makes of the two together isn't known until it's tried on a console.
//
// Which record a vehicle has: its item's own data says, when the slot and property in it are the ones it was found under
// (read on a console, 28 Dec: 15 vehicles, and the game's list of records gave 4 ids, none of them the one picked, so beta 6,
// which took only ids on that list, refused every time). The other two ways still need the id on the list. Two vehicles with
// the same record, or one with none, are never written to, and the update call says no to a record that isn't there.
// An empty place can't be filled from here: VIModLoader can add the item, but nothing it has sets which record the item
// points to (the PC mods write that into the game's memory), and an item without one would be a broken entry in the save.
// Write Garage Details to the Log is for finding that out. Until then: any car a shop registers, parked, then replaced.
// The names of the slots and items: the inventory as the game files name it. Natives only.
#include "kerosene.h"

#include <algorithm>
#include <cstring>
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
constexpr uint64_t kInventoryOf = 0x5C09919CEC2DCB5Dull;  // (ped) -> inventory
constexpr int kRegisteredDecor = 0x05C88851;             // the game's mark on a car registered with it

struct Car {
    uint64_t guid[2] = {};
    uint32_t item = 0, slot = 0, property = 0, record = 0;
    int garage = 0, spot = 0;  // from 1
    std::string name;          // "": a version the list has no name for
};
std::vector<Car> g_cars;
std::string g_why;  // the list is empty: why
double g_readAt = -100;
int g_page = -1, g_ask = -1;
Car g_pick;

struct Pending { bool on = false; Vehicle v; Car car; double at = 0; };
Pending g_pending;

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
// The item's data (a script object: 8 bytes of its class, then the fields): +0x0C slot, +0x14 the car's serial, +0x20 record,
// +0x24 flags, +0x28 property, +0x38 the preset (joaat of the stock one: A9A65866).
uint32_t recordOf(int inventory, const Car& c, const inv::PartRec& rec, const std::vector<uint32_t>& ids, bool say) {
    uint32_t d[16] = {};
    if (game::nativeOk(kFullItem)) {
        alignas(16) uint64_t g[4] = {c.guid[0], c.guid[1], 0, 0};
        const uint64_t at = uint64_t(vh::invoke<Any>(kFullItem, inventory, g));
        if (vpresets::readable(at, sizeof(d))) memcpy(d, reinterpret_cast<const void*>(at), sizeof(d));
    }
    if (say) {
        std::string s;
        for (uint32_t v : d) s += util::fmt("%08X ", v);
        util::log("garage: item data %s", s.c_str());
    }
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

void read() {
    g_cars.clear();
    g_why.clear();
    g_readAt = util::now();
    if (!canDo()) { g_why = "VIModLoader can't do this on a PS5 yet"; return; }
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
        if (garage) ++garages;
        for (uint32_t i = 0; i < cur.kids(); ++i) {
            inv::PartRec k;
            if (!inv::childOf(id, n.g, i, &k)) continue;
            ++seen;
            const int spot = garage ? spotOf(k.slot()) : -1;
            if (spot >= 0) {
                Car c;
                memcpy(c.guid, k.b, 16);
                c.item = k.item(), c.slot = k.slot(), c.property = n.grand, c.garage = garages, c.spot = spot + 1;
                const auto f = modelOfItem().find(c.item);
                if (f != modelOfItem().end()) c.name = models::vehicleName(f->second);
                c.record = recordOf(id, c, k, ids, false);
                g_cars.push_back(c);
                continue;
            }
            // Not the wardrobe, the weapon locker, the ammo or the pockets: thousands of records, no garage in them
            const uint32_t item = k.item();
            if (!k.kids() || n.depth >= 8 || item == 0x350BCC77u || item == 0x7A2BBA25u || item == 0xB0117842u || item == 0xDFB35A06u) continue;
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
    if (g_cars.empty()) g_why = garages ? "Your garages are empty" : "No garage found";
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

// Asked and checked, then the tracker off, then the record: with the tracker on, the record would keep it.
void start() {
    const Vehicle v = game::vehicle();
    if (g_pending.on) return;
    if (!game::exists(v)) return util::answer("Get in a vehicle first");
    if (flies(game::modelOf(v))) return util::answer("Only cars, trucks and bikes go in a garage");
    if (game::nativeOk(0xCB9B2320262E3240ull) && DECORATOR::DECOR_EXIST_ON(v, kRegisteredDecor))
        return util::answer("This vehicle is registered already");
    const Car want = g_pick;
    read();  // the garages as they are now
    const Car* c = nullptr;
    for (const Car& o : g_cars)
        if (o.guid[0] == want.guid[0] && o.guid[1] == want.guid[1] && o.item == want.item && o.slot == want.slot) c = &o;
    if (!c) return util::answer("Your garages changed: pick the vehicle again");
    if (!c->record) {
        inv::PartRec rec;
        const int id = vh::invoke<int>(kInventoryOf, game::me());
        if (inv::recOf(id, c->guid, &rec)) recordOf(id, *c, rec, records(), true);
        return util::answer("Nothing changed: the game's record of that vehicle can't be found");
    }
    vtrackers::watch(v, true, std::string(), true);
    util::answer("Replacing it: stay in the vehicle");
    g_pending = {true, v, *c, util::now() + 1.5};
}
void finish() {
    const Vehicle v = g_pending.v;
    const Car c = g_pending.car;
    g_pending.on = false;
    if (!game::exists(v) || !(game::vehicle() == v)) return util::answer("Nothing changed: stay in the vehicle until it's done");
    const BOOL keeps = vh::invoke<BOOL>(kKeepsDamage, int(c.record));
    const bool done = vh::invoke<BOOL>(kUpdate, v, int(c.record), keeps) != FALSE;
    const std::string mine = models::vehicleName(game::modelOf(v));
    // What the record now makes, for the log. The setup is the game's to free, by putting the record on the vehicle it's of.
    uint32_t setup = 0, item = 0;
    if (done && game::nativeOk(kSetupOf) && game::nativeOk(kApplyRecord) && game::nativeOk(kSetupItem)) {
        setup = vh::invoke<Hash>(kSetupOf, int(c.record), 0, Any(0));
        if (setup) {
            item = uint32_t(vh::invoke<int>(kSetupItem, int(setup)));
            vh::invoke<BOOL>(kApplyRecord, v, int(c.record), int(setup), 3);
        }
    }
    util::log("garage: %s over %s (record %08X, item %08X): %d, setup %08X, its item %08X", mine.c_str(), c.name.c_str(), c.record, c.item,
              done, setup, item);
    if (!done) return util::answer("The game refused it: nothing changed. Its record of that vehicle isn't there");
    util::answer("%s took the place of %s. Take it out of that garage to check, before you save", mine.c_str(), label(c).c_str());
    g_readAt = -100;
}

void details() {
    read();
    if (!g_why.empty()) util::log("garage: %s", g_why.c_str());
    const int id = vh::invoke<int>(kInventoryOf, game::me());
    const std::vector<uint32_t> ids = records();
    for (const Car& c : g_cars) {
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
    util::answer("Garage details written to the log: %d vehicles", int(g_cars.size()));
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
        .action("Good to Know", "Not tried on a console yet. The game may still show the old name, or bring out the old model. If it "
              "does, load your save.", [] {});
}
void build(ui::Menu& m) {
    if (util::now() - g_readAt > 5) read();
    m.action("How It Works", "Sit in the vehicle you want to keep and pick the garage vehicle it replaces. The shops aren't needed, so "
           "they can't refuse it.", [] {});
    for (const Car& c : g_cars)
        m.link(label(c), g_ask, util::fmt(i18n::tr("Garage %d, spot %d.").c_str(), c.garage, c.spot), [c] { g_pick = c; });
    if (g_cars.empty()) m.info(g_why, "Nothing to replace here.");
    m.action("Empty Garage or Spot?", "A free spot can't be filled straight from here yet. Register any car a shop takes, park it in your "
           "garage, then come back in the vehicle you want and replace it.", [] {});
    m.action("Read Again", "Looks through your garages again.", [] { g_readAt = -100; ui::refresh(); })
        .action("Write Garage Details to the Log", "Changes nothing. Send VIModLoader.log with it: it shows how your garage is stored, "
                "which adding to a free spot needs.", [] { details(); });
}
}  // namespace

int buildMenu() {
    if (g_page >= 0) return g_page;
    g_page = ui::create("Replace a Garage Vehicle", "vehicle_shop");
    g_ask = ui::create("Replace It", "vehicle_shop");
    for (int id : {g_page, g_ask}) ui::get(id).remember = false;
    ui::get(g_page).rebuild = build;
    ui::get(g_ask).rebuild = buildAsk;
    return g_page;
}
void tick(double now) {
    if (g_pending.on && now >= g_pending.at) finish();
}
}  // namespace vgarage
