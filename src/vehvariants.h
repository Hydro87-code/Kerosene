// Kerosene - Vehicle Variants & Presets collector (pure C++17 header for unit testing).
//
// Collects every factory variant/preset across ALL mod kits for a vehicle model by merging:
//   1. Mod kits and presets from data/vehicle_parts.txt (vshop::kitsOf)
//   2. Named Police & Emergency / special presets from data/vehicles.txt (e.g. Police APC 0xC1445B20,
//      and friendly names for unnamed kits like Police Buffalo / Police Gauntlet)
//   3. Any additional live presets returned by the game's _GET_POSSIBLE_PRESETS_FOR_VEHICLE native
//
// Applying any preset via _APPLY_VEHICLE_PRESET_BY_HASH switches BOTH the vehicle's mod kit and
// its parts/livery/attachments (turret vs no-turret, news vs military, police county liveries, taxi...).
#pragma once

#include <cstdint>
#include <cstdio>
#include <functional>
#include <utility>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace vvariants {

struct KitSource {
    uint32_t kit = 0;
    std::string name;
    std::vector<uint32_t> presets;
};

struct NamedPresetGroup {
    std::string name;               // e.g. "Police APC", "Police Buffalo", "Taxi Stanier"
    std::vector<uint32_t> presets;
};

struct LivePreset {
    uint32_t preset = 0;
    uint32_t kit = 0;               // mod kit hash from _GET_VEHICLE_PRESET_MAKE_ITEM / g_ModKitCatalog
};

struct Entry {
    uint32_t preset = 0;
    uint32_t kit = 0;               // 0 when only known from vehicles.txt / live native
    std::string groupName;          // kit / variant family name (e.g. "Police Lowline", "Rhino Tank")
    std::string label;              // row label (e.g. "Police Lowline 2", "Police APC", "Rhino Tank 1")
    int indexInGroup = 0;           // 1-based index within groupName
    int groupTotal = 0;
};

struct Catalog {
    std::vector<Entry> entries;
    int kitCount = 0;
};

inline std::string fmtLabel(const std::string& group, int idx, int total) {
    if (total <= 1) return group;
    char buf[256];
    std::snprintf(buf, sizeof(buf), "%s %d", group.c_str(), idx);
    return buf;
}

inline std::string fmtFallbackGroup(const std::string& modelTitle, size_t kitIndex) {
    if (kitIndex == 0) return modelTitle;
    char buf[256];
    std::snprintf(buf, sizeof(buf), "%s (Variant %zu)", modelTitle.c_str(), kitIndex + 1);
    return buf;
}

inline Catalog collect(const std::string& modelTitle,
                       const std::vector<KitSource>& kits,
                       const std::vector<NamedPresetGroup>& extraGroups,
                       const std::vector<uint32_t>& livePresets,
                       const std::vector<LivePreset>& catalogPresets = {}) {
    Catalog out;
    std::unordered_set<uint32_t> seenPresets;
    std::unordered_set<uint32_t> seenKits;

    // Map preset hash -> friendly group name from vehicles.txt (e.g. Police & Emergency rows)
    // so unnamed kits in vehicle_parts.txt (like Police Buffalo D5B0C1FB) get proper names.
    std::unordered_map<uint32_t, std::string> extraNameByPreset;
    for (const auto& g : extraGroups) {
        if (g.name.empty()) continue;
        for (uint32_t p : g.presets) {
            if (p && !extraNameByPreset.count(p)) extraNameByPreset[p] = g.name;
        }
    }

    // Merge live-discovered catalog presets (from g_VehiclePresetCatalog / g_ModKitCatalog) into
    // matching static kits, and create new kit groups for any kits missing from vehicle_parts.txt.
    std::vector<KitSource> mergedKits = kits;
    std::unordered_map<uint32_t, size_t> kitIndexByHash;
    for (size_t k = 0; k < mergedKits.size(); ++k) {
        if (mergedKits[k].kit) kitIndexByHash[mergedKits[k].kit] = k;
    }
    std::vector<uint32_t> ungroupedCatalog;
    for (const LivePreset& lp : catalogPresets) {
        if (!lp.preset) continue;
        if (lp.kit) {
            const auto it = kitIndexByHash.find(lp.kit);
            if (it != kitIndexByHash.end()) {
                mergedKits[it->second].presets.push_back(lp.preset);
            } else {
                kitIndexByHash[lp.kit] = mergedKits.size();
                KitSource ks;
                ks.kit = lp.kit;
                ks.presets.push_back(lp.preset);
                mergedKits.push_back(std::move(ks));
            }
        } else {
            ungroupedCatalog.push_back(lp.preset);
        }
    }

    // 1. Every mod kit and its presets (static vehicle_parts.txt + live g_VehiclePresetCatalog).
    for (size_t k = 0; k < mergedKits.size(); ++k) {
        const KitSource& kit = mergedKits[k];
        std::vector<uint32_t> uniqueInKit;
        for (uint32_t p : kit.presets) {
            if (p && seenPresets.insert(p).second) uniqueInKit.push_back(p);
        }
        if (uniqueInKit.empty()) continue;
        if (kit.kit) seenKits.insert(kit.kit);

        std::string groupName = kit.name;
        if (groupName.empty() || (k > 0 && groupName == modelTitle)) {
            for (uint32_t p : uniqueInKit) {
                const auto it = extraNameByPreset.find(p);
                if (it != extraNameByPreset.end()) {
                    groupName = it->second;
                    break;
                }
            }
        }
        if (groupName.empty() || (k > 0 && groupName == modelTitle)) {
            groupName = fmtFallbackGroup(modelTitle, k);
        }

        const int total = int(uniqueInKit.size());
        for (int i = 0; i < total; ++i) {
            Entry e;
            e.preset = uniqueInKit[size_t(i)];
            e.kit = kit.kit;
            e.groupName = groupName;
            e.indexInGroup = i + 1;
            e.groupTotal = total;
            e.label = fmtLabel(groupName, i + 1, total);
            out.entries.push_back(std::move(e));
        }
    }

    // 2. Any extra named presets from vehicles.txt not listed in vehicle_parts.txt (e.g. Police APC).
    for (const auto& g : extraGroups) {
        std::vector<uint32_t> uniqueExtra;
        for (uint32_t p : g.presets) {
            if (p && seenPresets.insert(p).second) uniqueExtra.push_back(p);
        }
        if (uniqueExtra.empty()) continue;
        ++out.kitCount;
        const std::string groupName = g.name.empty() ? modelTitle : g.name;
        const int total = int(uniqueExtra.size());
        for (int i = 0; i < total; ++i) {
            Entry e;
            e.preset = uniqueExtra[size_t(i)];
            e.kit = 0;
            e.groupName = groupName;
            e.indexInGroup = i + 1;
            e.groupTotal = total;
            e.label = fmtLabel(groupName, i + 1, total);
            out.entries.push_back(std::move(e));
        }
    }

    // 3. Any additional live presets returned by the game native or ungrouped catalog scan.
    std::vector<uint32_t> uniqueLive;
    for (uint32_t p : livePresets) {
        if (p && seenPresets.insert(p).second) uniqueLive.push_back(p);
    }
    for (uint32_t p : ungroupedCatalog) {
        if (p && seenPresets.insert(p).second) uniqueLive.push_back(p);
    }
    if (!uniqueLive.empty()) {
        const int total = int(uniqueLive.size());
        const std::string groupName = modelTitle.empty() ? "Game Preset" : modelTitle + " (Game)";
        for (int i = 0; i < total; ++i) {
            Entry e;
            e.preset = uniqueLive[size_t(i)];
            e.kit = 0;
            e.groupName = groupName;
            e.indexInGroup = i + 1;
            e.groupTotal = total;
            e.label = fmtLabel(groupName, i + 1, total);
            out.entries.push_back(std::move(e));
        }
    }

    out.kitCount += int(seenKits.size());
    if (out.kitCount == 0 && !out.entries.empty()) out.kitCount = 1;
    return out;
}

// ---- Liveries & Factory Paints > Show: what a factory version of the model wears, against what only a shop puts on ----
enum class Origin {
    Factory,  // on the part list of one of the model's presets: some version of it leaves the factory (or spawns) with it
    Shop,     // the model's kits accept it, but no preset wears it
    Unsure,   // the presets' part lists couldn't all be read and nothing else tells: listed with the shop ones, marked
};

// A name tools/re/gen_vehicle_data.py made from a table and a number ("Livery 37"), for an item the game's catalog has no
// product name for. Any other name in these slots is the catalog's own: a shop sells it.
inline bool isTableName(const std::string& name) {
    static const char* const kTables[] = {
        "Livery", "Livery Layer 2", "Livery Control", "Factory Paint", "Factory Paint Color", "Factory Paints Dependant",
        "Factory Paints Livery", "Factory Paints Boat Layout", "Paint Type", "Paint Wear", "Paint"};
    const size_t sp = name.rfind(' ');
    if (sp == std::string::npos || sp + 1 >= name.size()) return false;
    for (size_t i = sp + 1; i < name.size(); ++i)
        if (name[i] < '0' || name[i] > '9') return false;
    const std::string table = name.substr(0, sp);
    for (const char* t : kTables)
        if (table == t) return true;
    return false;
}

struct PartFacts {
    bool onPreset = false;    // on a preset's part list that was read
    bool allRead = false;     // every preset of the model was read
    bool listKnown = false;   // the game listed what the car's kit takes in this slot
    bool listed = false;      // and the item is on that list
    bool sold = false;        // the catalog has a product name for it
    bool oneKit = false;      // the model has one mod kit, so that list is everything its kits take
};

// data/vehicle_model_parts.txt merges the kits' item lists with the presets' part lists. So with every preset read, an
// item on none of them can only come from a kit's list; and on a model with one kit, an item its list lacks can only
// come from a preset.
inline Origin originOf(const PartFacts& f) {
    if (f.onPreset) return Origin::Factory;
    if (f.allRead) return Origin::Shop;
    if (f.listKnown && f.oneKit && !f.listed) return Origin::Factory;
    if (f.sold) return Origin::Shop;
    return Origin::Unsure;
}

enum OriginFilter { kShowFactory = 0, kShowShop = 1, kShowAll = 2 };

// The fitted item always shows, so there's no list on which the car seems to wear nothing.
inline bool originShown(int filter, Origin o, bool fitted) {
    if (fitted || (filter != kShowFactory && filter != kShowShop)) return true;
    return (o == Origin::Factory) == (filter == kShowFactory);
}

inline int findPresetIndex(const std::vector<Entry>& entries, uint32_t preset) {
    if (!preset) return -1;
    for (size_t i = 0; i < entries.size(); ++i) {
        if (entries[i].preset == preset) return int(i);
    }
    return -1;
}

// Which preset the vehicle wears, told by its parts: the listed one whose whole part list is on it, the longest list when
// several are. 0 when none is, or when two equally long ones fit (then nothing tells them apart).
inline uint32_t wornPreset(const std::vector<Entry>& entries,
                           const std::vector<std::pair<uint32_t, std::vector<uint32_t>>>& lists,
                           const std::vector<uint32_t>& fitted) {
    const std::unordered_set<uint32_t> on(fitted.begin(), fitted.end());
    uint32_t best = 0;
    size_t most = 0;
    for (const auto& l : lists) {
        if (findPresetIndex(entries, l.first) < 0) continue;
        std::unordered_set<uint32_t> want;
        bool all = true;
        for (uint32_t h : l.second) {
            if (!h) continue;
            if (!on.count(h)) {
                all = false;
                break;
            }
            want.insert(h);
        }
        if (!all || want.empty() || want.size() < most) continue;
        best = want.size() == most ? 0 : l.first;
        most = want.size();
    }
    return best;
}

// Whether the rows' kits differ: on a model with one kit (all 18 Mavericks), a row's kit says nothing.
inline bool severalKits(const std::vector<Entry>& entries) {
    uint32_t first = 0;
    for (const Entry& e : entries) {
        if (!e.kit) continue;  // not known: no other kit for that
        if (first && e.kit != first) return true;
        first = e.kit;
    }
    return false;
}

// ---- What a version looks like ----
// The game files hold no words for a version, only its part list: its colours, livery and a few easily seen extras.
inline const char* colourName(int r, int g, int b) {
    const int hi = r > g ? (r > b ? r : b) : (g > b ? g : b), lo = r < g ? (r < b ? r : b) : (g < b ? g : b), d = hi - lo;
    if (hi < 38) return "Black";
    if (d * 100 < hi * 14 || d < 12) return hi < 90 ? "Dark Gray" : hi < 165 ? "Gray" : hi < 222 ? "Silver" : "White";
    const double part = hi == r ? double(g - b) / d : hi == g ? 2.0 + double(b - r) / d : 4.0 + double(r - g) / d;
    const double hue = part < 0 ? part * 60 + 360 : part * 60;
    const bool dark = hi < 110, pale = d * 100 < hi * 45;
    if (hue < 14 || hue >= 345) return dark ? "Dark Red" : pale && hi > 170 ? "Pink" : "Red";
    if (hue < 42) return hi < 165 ? "Brown" : pale ? "Beige" : "Orange";
    if (hue < 68) return pale ? "Beige" : hi < 130 ? "Olive" : "Yellow";
    if (hue < 160) return dark ? "Dark Green" : "Green";
    if (hue < 195) return "Teal";
    if (hue < 255) return dark ? "Dark Blue" : pale && hi > 150 ? "Light Blue" : "Blue";
    return hue < 295 ? "Purple" : "Pink";
}

using PresetLists = std::vector<std::pair<uint32_t, std::vector<uint32_t>>>;
struct PartLookup {
    std::function<uint32_t(uint32_t)> slot;         // the slot an item goes in
    std::function<std::string(uint32_t)> colour;    // a paint's colour in words, "" when it has none
    std::function<std::string(uint32_t)> name;      // the catalog's name for an item, "" when it has none
    std::function<std::string(uint32_t)> slotName;
    std::function<std::string(const std::string&, const std::string&)> both;  // "Red", "White" -> "Red and White"
};

// Each preset's looks in a few words: "Red and White, Black Dragon, Light Bar". What all of the model's versions have
// (one livery, a snorkel) tells nothing and is left out; a preset with nothing to say isn't in the answer.
inline std::unordered_map<uint32_t, std::string> describePresets(const PresetLists& lists, const PartLookup& look) {
    constexpr uint32_t kPaints[] = {0xFDB508CBu, 0x96853611u}, kFactoryPaint = 0x45080836u, kLivery = 0x805D8F10u;
    constexpr uint32_t kExtras[] = {0x3DF45510u, 0xA3F3538Au, 0x2F888063u, 0x7057084Cu, 0x661831ADu};  // light bar, searchlight, taxi number, bull bars, snorkel
    std::unordered_map<uint32_t, size_t> itemOn, slotOn;
    std::vector<std::unordered_map<uint32_t, uint32_t>> worn;  // slot -> item, a list each
    std::unordered_map<uint32_t, uint32_t> slotOf;  // asked for once per item: most are on several versions
    for (const auto& l : lists) {
        std::unordered_map<uint32_t, uint32_t> w;
        for (uint32_t item : l.second) {
            if (!item) continue;
            const auto known = slotOf.find(item);
            const uint32_t slot = known != slotOf.end() ? known->second : (slotOf[item] = look.slot(item));
            w.emplace(slot, item);
        }
        for (const auto& s : w) ++slotOn[s.first], ++itemOn[s.second];
        worn.push_back(std::move(w));
    }
    std::unordered_map<uint32_t, std::string> out;
    for (size_t i = 0; i < lists.size(); ++i) {
        const auto at = [&](uint32_t slot) {
            const auto it = worn[i].find(slot);
            return it == worn[i].end() ? 0u : it->second;
        };
        std::string text;
        const auto add = [&](const std::string& s) {
            if (!s.empty()) text += (text.empty() ? "" : ", ") + s;
        };
        std::string first = at(kPaints[0]) ? look.colour(at(kPaints[0])) : "";
        const std::string second = at(kPaints[1]) ? look.colour(at(kPaints[1])) : "";
        if (first.empty() && at(kFactoryPaint)) first = look.colour(at(kFactoryPaint));
        add(first.empty() ? second : second.empty() || second == first ? first : look.both(first, second));
        if (const uint32_t livery = at(kLivery); livery && itemOn[livery] < lists.size()) add(look.name(livery));
        for (uint32_t slot : kExtras)
            if (at(slot) && slotOn[slot] < lists.size()) add(look.slotName(slot));
        if (!text.empty()) out[lists[i].first] = text;
    }
    return out;
}

inline int nextVariantIndex(int count, int currentIdx, int dir) {
    if (count <= 0) return -1;
    if (currentIdx < 0) return dir >= 0 ? 0 : count - 1;
    return (currentIdx + (dir >= 0 ? 1 : -1) + count) % count;
}

}  // namespace vvariants
