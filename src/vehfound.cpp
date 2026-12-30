// Kerosene - variants the game has and the shipped lists don't (0.15.0-pc-beta.4).
//
// The lists (data/vehicle_parts.txt, vehicles.txt) come from the shop catalog and each model's own kits, so a version the
// catalog doesn't sell (the NOOSE Rhino, kit 205A1DAC) isn't in them. Three places in the running game have more: its preset and
// kit catalogs (vmods), the presets it gives for a kit, and the preset a vehicle standing in the world was made from. What the
// last two add is kept in Kerosene\variants_found.ini, so it's listed in every vehicle of that model from then on.
#include "kerosene.h"

#include <algorithm>
#include <map>
#include <set>
#include <tuple>

namespace vfound {
namespace {
constexpr const char* kHeader =
    "# Kerosene: variants met in the game that its shipped lists don't have: model key = kit:preset,...\n";
constexpr size_t kMostPerModel = 200;
std::wstring path() { return util::dataDir() + L"variants_found.ini"; }

std::map<uint64_t, std::vector<vmods::PresetRef>>& met() {
    static std::map<uint64_t, std::vector<vmods::PresetRef>> s_met;
    static bool s_read = false;
    if (!s_read) {
        s_read = true;
        util::Ini ini;
        ini.load(path());
        for (const auto& kv : ini.kv) {
            const uint64_t key = strtoull(kv.first.c_str(), nullptr, 0);
            if (!key) continue;
            for (const std::string& one : util::split(kv.second, ',')) {
                const std::vector<std::string> f = util::split(one, ':');
                if (f.size() != 2) continue;
                const vmods::PresetRef r{uint32_t(strtoull(util::trim(f[1]).c_str(), nullptr, 16)),
                                         uint32_t(strtoull(util::trim(f[0]).c_str(), nullptr, 16))};
                if (r.preset && s_met[key].size() < kMostPerModel) s_met[key].push_back(r);
            }
        }
    }
    return s_met;
}

void save() {
    util::Ini ini;
    for (const auto& kv : met()) {
        std::string s;
        for (const vmods::PresetRef& r : kv.second) s += util::fmt("%s%08X:%08X", s.empty() ? "" : ",", r.kit, r.preset);
        ini.set(util::fmt("0x%016llX", (unsigned long long)kv.first), s);
    }
    if (!ini.save(path(), kHeader)) util::log("variants: couldn't write variants_found.ini");
}

bool has(const std::vector<vmods::PresetRef>& l, uint32_t preset) {
    return std::any_of(l.begin(), l.end(), [preset](const vmods::PresetRef& r) { return r.preset == preset; });
}

std::set<uint32_t> shipped(const models::Model& m) {
    std::set<uint32_t> out;
    for (const vshop::Kit& k : vshop::kitsOf(m.name)) out.insert(k.presets.begin(), k.presets.end());
    for (const models::Model& row : models::list(models::VEHICLES)) {
        if (row.key != m.key || row.setup.empty()) continue;
        const vpresets::Setup s = vpresets::decode(row.setup);
        if (s.preset) out.insert(s.preset);
        out.insert(s.presets.begin(), s.presets.end());
    }
    return out;
}
}  // namespace

std::vector<vmods::PresetRef> of(uint64_t modelKey) {
    const auto it = met().find(modelKey);
    return it == met().end() ? std::vector<vmods::PresetRef>{} : it->second;
}

int learn(const Vehicle& v) {
    vmods::Info in;
    if (!game::exists(v) || !vmods::inspect(Entity(v), &in)) return 0;
    const uint64_t key = game::modelOf(v);
    const uint32_t kit = vmods::kit(in), made = vmods::preset(in);
    const models::Model* m = models::find(models::VEHICLES, key);
    if (!m || !kit) return 0;
    static std::set<std::tuple<uint64_t, uint32_t, uint32_t>> s_done;  // once for each: the page asks on every rebuild
    if (s_done.count({key, kit, made})) return 0;
    vmods::meetKit(key, kit);
    std::vector<vmods::PresetRef> now, live;
    if (made) now.push_back({made, kit});
    for (uint32_t p : vpresets::possibleForItem(kit)) if (p && !has(now, p)) now.push_back({p, kit});
    if (now.empty()) return 0;  // nothing yet: asked again next time
    s_done.insert({key, kit, made});
    vmods::allPresetsForModel(key, &live);
    const std::set<uint32_t> known = shipped(*m);
    int added = 0;
    for (const vmods::PresetRef& r : now) {
        const std::vector<vmods::PresetRef> had = of(key);
        if (known.count(r.preset) || has(live, r.preset) || has(had, r.preset) || had.size() >= kMostPerModel) continue;
        met()[key].push_back(r);
        ++added;
        util::log("variants: met in the game: %s kit %08X preset %08X%s", m->name.c_str(), r.kit, r.preset, r.preset == made ? " (it was made from it)" : "");
    }
    if (added) save();
    return added;
}

void checkAll() {
    jobs::post(i18n::tr("Checking every vehicle").c_str(), [] {
        for (const Vehicle& v : game::nearbyVehicles(300.f, 64)) learn(v);
        vmods::rescan();
        WAIT(0);
        std::string text = "Kerosene: variants the running game has and the shipped lists don't\nmodel | name | mod kit | preset | from\n";
        std::set<uint64_t> done;
        int variants = 0, vehicles = 0, bare = 0, steps = 0;
        const std::vector<models::Model> all = models::list(models::VEHICLES);  // a copy: this waits frames
        for (const models::Model& m : all) {
            if (!m.key || !done.insert(m.key).second) continue;
            const std::set<uint32_t> known = shipped(m);
            std::set<uint32_t> knownKits, presetKits;
            for (const vshop::Kit& k : vshop::kitsOf(m.name)) knownKits.insert(k.kit);
            std::vector<vmods::PresetRef> live;
            vmods::allPresetsForModel(m.key, &live);
            const size_t fromScan = live.size();
            for (const vmods::PresetRef& r : of(m.key)) if (!has(live, r.preset)) live.push_back(r);
            int here = 0;
            for (size_t i = 0; i < live.size(); ++i) {
                presetKits.insert(live[i].kit);
                if (known.count(live[i].preset)) continue;
                ++here;
                text += util::fmt("%s | %s | %08X | %08X | %s\n", m.name.c_str(), models::vehicleName(m).c_str(), live[i].kit, live[i].preset,
                                  i < fromScan ? "the game's list" : "a vehicle in the world");
            }
            std::vector<uint32_t> kits;
            vmods::modelKits(m.key, &kits);
            for (uint32_t k : kits) {
                if (knownKits.count(k) || presetKits.count(k)) continue;
                ++bare;
                text += util::fmt("%s | %s | %08X | none | a mod kit with no preset\n", m.name.c_str(), models::vehicleName(m).c_str(), k);
            }
            variants += here, vehicles += here ? 1 : 0;
            if (++steps % 8 == 0) WAIT(0);
        }
        text += util::fmt("%d variants on %d vehicles, %d mod kits with no preset, %zu vehicles checked\n%s\n", variants, vehicles, bare, done.size(),
                          vmods::scanText().c_str());
        util::log("variants: check: %d variants on %d vehicles aren't in the shipped lists, %d kits with no preset; %s", variants, vehicles, bare,
                  vmods::scanText().c_str());
        const bool wrote = util::writeFile(util::dataDir() + L"variants_report.txt", text);
        if (!vmods::scanned()) util::notify("This game version's vehicle lists can't be read, so only vehicles near you were checked");
        else if (!variants) util::notify("Every variant in the game's lists is in the menu already");
        else util::notify("%d variants on %d vehicles weren't in the shipped lists. They're in Variants & Presets now", variants, vehicles);
        if (wrote) util::notify("The full list is in Kerosene\\variants_report.txt");
        ui::refresh();
    });
}
}  // namespace vfound
