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

    std::puts("PASS: Vehicle Variants & Presets cross-kit collector, live catalog discovery, deduplication, and cycling");
    return 0;
}
