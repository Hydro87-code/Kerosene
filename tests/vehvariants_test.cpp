// g++ -std=c++17 -O2 -Wall -Wextra -Werror tests/vehvariants_test.cpp -o vehvariants_test && ./vehvariants_test
#include "../src/vehvariants.h"

#include <cassert>
#include <cstdio>

int main() {
    using namespace vvariants;

    // 1. Rhino Tank: 3 presets on its single kit (military / news / etc.)
    {
        const std::vector<KitSource> kits = {
            {0x44A336BFu, "Rhino Tank", {0x74D01722u, 0xB8EEA7C8u, 0xAA278A3Au}},
        };
        const Catalog cat = collect("Rhino Tank", kits, {}, {0x74D01722u, 0xB8EEA7C8u, 0xAA278A3Au});
        assert(cat.kitCount == 1);
        assert(cat.entries.size() == 3);
        assert(cat.entries[0].label == "Rhino Tank 1" && cat.entries[0].preset == 0x74D01722u);
        assert(cat.entries[1].label == "Rhino Tank 2" && cat.entries[1].preset == 0xB8EEA7C8u);
        assert(cat.entries[2].label == "Rhino Tank 3" && cat.entries[2].preset == 0xAA278A3Au);
    }

    // 2. APC: 2 unnamed main-kit presets (turret / no-turret) + Police APC merged from vehicles.txt
    {
        const std::vector<KitSource> kits = {
            {0xCF29880Cu, "", {0x823F16EEu, 0xACE2C9DFu}},
        };
        const std::vector<NamedPresetGroup> extras = {
            {"Police APC", {0xC1445B20u}},
        };
        const Catalog cat = collect("APC", kits, extras, {});
        assert(cat.kitCount == 2);
        assert(cat.entries.size() == 3);
        assert(cat.entries[0].label == "APC 1" && cat.entries[0].kit == 0xCF29880Cu);
        assert(cat.entries[1].label == "APC 2" && cat.entries[1].kit == 0xCF29880Cu);
        assert(cat.entries[2].label == "Police APC" && cat.entries[2].preset == 0xC1445B20u);
    }

    // 3. Lowline: plain kit (4 presets) + Police Lowline kit (6 county/department presets)
    {
        const std::vector<KitSource> kits = {
            {0xA547B790u, "Lowline", {0xFC1EFAC3u, 0x06540D01u, 0x661679D0u, 0x1A465A63u}},
            {0x5542604Eu, "Police Lowline", {0x25A217E7u, 0xFEB8CA15u, 0xF8C7DE61u, 0xA8CE1EF9u, 0x8FAD92A8u, 0xAA183385u}},
        };
        const std::vector<NamedPresetGroup> extras = {
            {"Police Lowline", {0x25A217E7u, 0xFEB8CA15u, 0xF8C7DE61u, 0xA8CE1EF9u, 0x8FAD92A8u, 0xAA183385u}},
        };
        const Catalog cat = collect("Lowline", kits, extras, {});
        assert(cat.kitCount == 2);
        assert(cat.entries.size() == 10);
        assert(cat.entries[0].label == "Lowline 1");
        assert(cat.entries[4].label == "Police Lowline 1" && cat.entries[4].kit == 0x5542604Eu);
        assert(cat.entries[9].label == "Police Lowline 6");

        // Cycling across all kits wraps cleanly forward and backward.
        assert(findPresetIndex(cat.entries, 0x1A465A63u) == 3);
        assert(nextVariantIndex(int(cat.entries.size()), 3, +1) == 4);  // plain 4 -> Police Lowline 1
        assert(nextVariantIndex(int(cat.entries.size()), 0, -1) == 9);  // plain 1 -> Police Lowline 6
        assert(nextVariantIndex(int(cat.entries.size()), -1, +1) == 0);
        assert(nextVariantIndex(int(cat.entries.size()), -1, -1) == 9);
    }

    // 4. Unnamed second kit (Buffalo 2019 D5B0C1FB) inherits "Police Buffalo" from vehicles.txt + extra live preset
    {
        const std::vector<KitSource> kits = {
            {0xE61A7EEBu, "Buffalo (2019)", {0xF47867E5u}},
            {0xD5B0C1FBu, "", {0x845C4327u, 0x84F29776u, 0x6FCFC207u}},
        };
        const std::vector<NamedPresetGroup> extras = {
            {"Police Buffalo", {0x845C4327u, 0x84F29776u, 0x6FCFC207u}},
        };
        const Catalog cat = collect("Buffalo (2019)", kits, extras, {0x845C4327u, 0xDEADBEEFu});
        assert(cat.kitCount == 2);
        assert(cat.entries.size() == 5);
        assert(cat.entries[0].label == "Buffalo (2019)");
        assert(cat.entries[1].label == "Police Buffalo 1");
        assert(cat.entries[2].label == "Police Buffalo 2");
        assert(cat.entries[3].label == "Police Buffalo 3");
        assert(cat.entries[4].label == "Buffalo (2019) (Game)" && cat.entries[4].preset == 0xDEADBEEFu);
    }

    // 5. Live g_VehiclePresetCatalog presets recover offset-0 and secondary-kit NOOSE presets (Rhino & APC)
    {
        const std::vector<KitSource> rhinoKits = {
            {0x44A336BFu, "Rhino Tank", {0x74D01722u, 0xB8EEA7C8u, 0xAA278A3Au}},
        };
        const std::vector<LivePreset> rhinoCatalog = {
            {0x74D01722u, 0x44A336BFu},  // duplicate of static
            {0x11112222u, 0x44A336BFu},  // offset-0 preset on main kit (missed by gen_vehicle_data.py)
            {0x33334444u, 0x99887766u},  // second NOOSE/Police kit not in vehicle_parts.txt
        };
        const Catalog cat = collect("Rhino Tank", rhinoKits, {}, {}, rhinoCatalog);
        assert(cat.kitCount == 2);
        assert(cat.entries.size() == 5);
        assert(cat.entries[3].preset == 0x11112222u && cat.entries[3].kit == 0x44A336BFu &&
               cat.entries[3].label == "Rhino Tank 4");
        assert(cat.entries[4].preset == 0x33334444u && cat.entries[4].kit == 0x99887766u &&
               cat.entries[4].label == "Rhino Tank (Variant 2)");
    }

    // 6. Liveries & Factory Paints > Show: factory-worn items against shop-only ones
    {
        assert(isTableName("Livery 37") && isTableName("Paint Type 6") && isTableName("Livery Layer 2 9"));
        assert(!isTableName("Mystery Paint Job") && !isTableName("Twin Stripe") && !isTableName("Racing 5"));
        assert(!isTableName("") && !isTableName("Livery") && !isTableName("Livery ") && !isTableName("Livery 3b"));

        PartFacts f;
        assert(originOf(f) == Origin::Unsure);           // nothing known: never passed off as either
        f.sold = true;
        assert(originOf(f) == Origin::Shop);
        f.onPreset = true;                               // a preset wearing it wins over the shop's name
        assert(originOf(f) == Origin::Factory);
        f = PartFacts{};
        f.allRead = true;                                // every preset read, none wears it: from a kit's list
        assert(originOf(f) == Origin::Shop);
        f = PartFacts{};
        f.listKnown = f.oneKit = true;                   // one kit and it isn't on it: from a preset
        assert(originOf(f) == Origin::Factory);
        f.listed = true;
        assert(originOf(f) == Origin::Unsure);
        f = PartFacts{};
        f.listKnown = true;                              // several kits: it may be another kit's
        assert(originOf(f) == Origin::Unsure);

        assert(originShown(kShowFactory, Origin::Factory, false) && !originShown(kShowFactory, Origin::Shop, false));
        assert(originShown(kShowShop, Origin::Shop, false) && !originShown(kShowShop, Origin::Factory, false));
        for (int filter : {int(kShowFactory), int(kShowShop), int(kShowAll), 7, -1}) {
            assert(originShown(filter, Origin::Unsure, false) == (filter != kShowFactory));  // Factory: only what's certain
            assert(originShown(filter, Origin::Shop, true) && originShown(filter, Origin::Factory, true));
        }
        assert(originShown(kShowAll, Origin::Factory, false) && originShown(kShowAll, Origin::Shop, false));
    }

    // Which one it is: by its parts, and whether the kits tell the rows apart.
    {
        const Catalog one = collect("Maverick", {{0xA0, "Maverick", {1, 2, 3}}}, {}, {});
        assert(one.entries.size() == 3 && !severalKits(one.entries) && !severalKits({}));
        assert(!severalKits(collect("Maverick", {{0xA0, "Maverick", {1, 2}}}, {}, {3, 4}).entries));  // two whose kit isn't known
        assert(severalKits(collect("Buffalo", {{0xA0, "Buffalo", {1}}, {0xB0, "Police Buffalo", {2}}}, {}, {}).entries));
        const std::vector<std::pair<uint32_t, std::vector<uint32_t>>> lists = {{1, {10, 11}}, {2, {10, 12}}, {3, {10, 12, 13, 13}}, {9, {10, 12, 13, 14}}};
        assert(wornPreset(one.entries, lists, {11, 10, 99}) == 1);       // parts of its own besides
        assert(wornPreset(one.entries, lists, {10, 12}) == 2);
        assert(wornPreset(one.entries, lists, {10, 12, 13, 14}) == 3);   // the longest listed one; 9 isn't listed
        assert(wornPreset(one.entries, lists, {10, 11, 12}) == 0);       // 1 and 2 fit equally
        assert(wornPreset(one.entries, lists, {10}) == 0 && wornPreset(one.entries, lists, {}) == 0);
        assert(wornPreset(one.entries, {{1, {}}, {2, {0}}}, {10}) == 0 && wornPreset({}, lists, {10, 11}) == 0);
    }

    // Its looks in words.
    {
        const auto is = [](int r, int g, int b, const char* want) { return std::string(colourName(r, g, b)) == want; };
        assert(is(0, 0, 0, "Black") && is(255, 255, 255, "White") && is(128, 128, 128, "Gray") && is(60, 60, 62, "Dark Gray") && is(200, 200, 205, "Silver"));
        assert(is(200, 20, 20, "Red") && is(80, 10, 10, "Dark Red") && is(240, 130, 20, "Orange") && is(110, 70, 35, "Brown") && is(225, 205, 165, "Beige"));
        assert(is(240, 220, 30, "Yellow") && is(30, 160, 50, "Green") && is(20, 60, 25, "Dark Green") && is(20, 150, 150, "Teal") && is(20, 60, 200, "Blue"));
        assert(is(15, 25, 80, "Dark Blue") && is(150, 190, 230, "Light Blue") && is(120, 40, 200, "Purple") && is(240, 90, 180, "Pink") && is(255, 0, 20, "Red"));
        PartLookup look;  // an item is its slot's number * 100 + n
        const uint32_t slots[] = {0, 0xFDB508CBu, 0x96853611u, 0x805D8F10u, 0x3DF45510u, 0x661831ADu, 0x45080836u, 0x1234u};
        look.slot = [&](uint32_t i) { return slots[i / 100]; };
        look.colour = [](uint32_t i) { return std::string(i % 100 == 1 ? "Red" : i % 100 == 2 ? "White" : ""); };
        look.name = [](uint32_t i) { return i == 301 ? std::string("Black Dragon") : std::string(); };
        look.slotName = [](uint32_t s) { return std::string(s == 0x3DF45510u ? "Light Bar" : "Snorkel"); };
        look.both = [](const std::string& a, const std::string& b) { return a + " and " + b; };
        auto d = describePresets({{1, {101, 202, 301, 501}}, {2, {102, 202, 401, 501, 0}}, {3, {103, 302, 501}}, {4, {103, 601, 501, 701}}}, look);
        assert(d.size() == 3 && d[1] == "Red and White, Black Dragon" && d[2] == "White, Light Bar" && d[4] == "Red" && !d.count(3));
        d = describePresets({{1, {101, 301}}, {2, {102, 301}}}, look);  // the livery is on both: it tells nothing
        assert(d[1] == "Red" && d[2] == "White" && describePresets({}, look).empty());
    }

    std::puts("PASS: Vehicle Variants & Presets cross-kit collector, live catalog discovery, deduplication, and cycling");
    return 0;
}
