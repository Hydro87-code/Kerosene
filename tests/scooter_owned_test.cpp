// g++ -std=c++17 -O2 -Wall -Wextra -Werror tests/scooter_owned_test.cpp -o scooter_owned_test && ./scooter_owned_test
#include "../src/scooter_owned.h"

#include <cassert>
#include <cstring>
#include <unordered_map>

namespace {

struct FakeMem {
    std::unordered_map<uintptr_t, std::vector<uint8_t>> regions;

    void put(uintptr_t addr, const void* data, size_t len) {
        std::vector<uint8_t> bytes(len);
        std::memcpy(bytes.data(), data, len);
        regions[addr] = std::move(bytes);
    }

    template <typename T>
    void putVal(uintptr_t addr, const T& val) {
        put(addr, &val, sizeof(T));
    }

    bool read(uintptr_t addr, void* dst, size_t len) const {
        for (const auto& kv : regions) {
            const uintptr_t start = kv.first;
            const size_t size = kv.second.size();
            if (addr >= start && len <= size && addr - start <= size - len) {
                std::memcpy(dst, kv.second.data() + (addr - start), len);
                return true;
            }
        }
        return false;
    }
};

}  // namespace

int main() {
    using namespace scooter;

    constexpr uintptr_t base = 0x10000000ull;
    FakeMem mem;

    // 1. Signature mismatch must fail closed.
    {
        std::array<uint8_t, 16> wrong{};
        mem.put(base + kOwnedLookupRva, wrong.data(), wrong.size());
        mem.put(base + kOwnedTableLoadRva, kOwnedTableLoadSig.data(), kOwnedTableLoadSig.size());
        const auto res = scanOwnedRecords([&](uintptr_t a, void* d, size_t n) { return mem.read(a, d, n); }, base);
        assert(res.status == ScanStatus::SignatureMismatch);
        assert(res.cars.empty());
    }

    // Install valid lookup signatures.
    mem.put(base + kOwnedLookupRva, kOwnedLookupSig.data(), kOwnedLookupSig.size());
    mem.put(base + kOwnedTableLoadRva, kOwnedTableLoadSig.data(), kOwnedTableLoadSig.size());

    // 2. Empty table returns ScanStatus::Empty.
    {
        mem.putVal<uint32_t>(base + kOwnedCountRva, 0);
        const auto res = scanOwnedRecords([&](uintptr_t a, void* d, size_t n) { return mem.read(a, d, n); }, base);
        assert(res.status == ScanStatus::Empty);
        assert(res.cars.empty());
    }

    // 3. Over-limit table count returns ScanStatus::TableUnreadable.
    {
        mem.putVal<uint32_t>(base + kOwnedCountRva, kMaxOwnedRecords + 1);
        const auto res = scanOwnedRecords([&](uintptr_t a, void* d, size_t n) { return mem.read(a, d, n); }, base);
        assert(res.status == ScanStatus::TableUnreadable);
    }

    // 4. Valid multi-car scan with kit catalog lookup, invalid row, and duplicate saveKey filtering.
    {
        // Set up sorted kit catalog with 2 kits: 0x11111111 -> modelA, 0x22222222 -> modelB.
        constexpr uintptr_t dbBase = 0x20000000ull;
        constexpr uintptr_t catalogAddr = 0x21000000ull;
        constexpr uintptr_t offsetsAddr = 0x21001000ull;
        constexpr uint32_t off1 = 0x100u, off2 = 0x200u;
        constexpr uintptr_t meta1 = 0x22000100ull, meta2 = 0x22000200ull;
        constexpr uint64_t modelA = 0x4A107770FE63D53Aull;
        constexpr uint64_t modelB = 0x9988776655443322ull;

        mem.put(base + kCatalogSigRva, kCatalogSig.data(), kCatalogSig.size());
        mem.putVal<uintptr_t>(base + kItemDbBaseRva, dbBase);
        mem.putVal<uintptr_t>(base + kKitCatalogRva, catalogAddr);

        std::vector<uint8_t> cat(0x30, 0);
        uint32_t kitCount = 2;
        std::memcpy(cat.data() + 0x14, &kitCount, 4);
        std::memcpy(cat.data() + 0x18, &offsetsAddr, 8);
        cat[0x20] = 1;  // sorted
        cat[0x21] = 0;  // clean
        mem.put(catalogAddr, cat.data(), cat.size());

        uint32_t offs[2] = {off1, off2};
        mem.put(offsetsAddr, offs, sizeof(offs));

        auto putKitObj = [&](uint32_t off, uint32_t hash, uintptr_t meta, uint64_t modelKey) {
            std::vector<uint8_t> obj(0x30, 0);
            std::memcpy(obj.data() + 0x10, &meta, 8);
            obj[0x19] = 1;
            std::memcpy(obj.data() + 0x20, &hash, 4);
            mem.put(dbBase + off, obj.data(), obj.size());

            std::vector<uint8_t> m(0x28, 0);
            std::memcpy(m.data() + 0x18, &modelKey, 8);
            mem.put(meta, m.data(), m.size());
        };
        putKitObj(off1, 0x11111111u, meta1, modelA);
        putKitObj(off2, 0x22222222u, meta2, modelB);

        // Table with 4 rows: car1, invalid (count > capacity), duplicate saveKey of car1, car2.
        constexpr uintptr_t tableAddr = 0x30000000ull;
        constexpr uintptr_t row1 = 0x31000000ull;
        constexpr uintptr_t rowBad = 0x31001000ull;
        constexpr uintptr_t rowDup = 0x31002000ull;
        constexpr uintptr_t row2 = 0x31003000ull;
        constexpr uintptr_t parts1Addr = 0x32000000ull;
        constexpr uintptr_t parts2Addr = 0x32001000ull;

        uintptr_t refs[4] = {row1, rowBad, rowDup, row2};
        mem.putVal<uint32_t>(base + kOwnedCountRva, 4);
        mem.putVal<uintptr_t>(base + kOwnedTableRva, tableAddr);
        mem.put(tableAddr, refs, sizeof(refs));

        uint32_t parts1[3] = {0xAA01u, 0xAA02u, 0xAA03u};
        uint32_t parts2[2] = {0xBB01u, 0xBB02u};
        mem.put(parts1Addr, parts1, sizeof(parts1));
        mem.put(parts2Addr, parts2, sizeof(parts2));

        RawOwnedRecord r1{101u, 0, 0x11111111u, 0x12345678u, 4, 3, parts1Addr};
        RawOwnedRecord rBad{102u, 0, 0x11111111u, 0x12345678u, 2, 5, parts1Addr};  // count > capacity
        RawOwnedRecord rDup{101u, 0, 0x11111111u, 0x12345678u, 4, 3, parts1Addr};  // duplicate saveKey
        RawOwnedRecord r2{202u, 0, 0x22222222u, 0x87654321u, 4, 2, parts2Addr};
        mem.putVal(row1 + 0x10, r1);
        mem.putVal(rowBad + 0x10, rBad);
        mem.putVal(rowDup + 0x10, rDup);
        mem.putVal(row2 + 0x10, r2);

        const auto res = scanOwnedRecords([&](uintptr_t a, void* d, size_t n) { return mem.read(a, d, n); }, base);
        assert(res.status == ScanStatus::Ok);
        assert(res.totalRows == 4);
        assert(res.skippedRows == 2);
        assert(res.cars.size() == 2);
        assert(res.cars[0].saveKey == 101u && res.cars[0].modelKey == modelA && res.cars[0].parts.size() == 3);
        assert(res.cars[1].saveKey == 202u && res.cars[1].modelKey == modelB && res.cars[1].parts.size() == 2);

        // 5. Dirty kit catalog falls back cleanly to modelKey = 0 (never fails scan).
        cat[0x21] = 1;  // dirty
        mem.put(catalogAddr, cat.data(), cat.size());
        const auto resDirty = scanOwnedRecords([&](uintptr_t a, void* d, size_t n) { return mem.read(a, d, n); }, base);
        assert(resDirty.status == ScanStatus::Ok);
        assert(resDirty.cars.size() == 2);
        assert(resDirty.cars[0].modelKey == 0);
        cat[0x21] = 0;
        mem.put(catalogAddr, cat.data(), cat.size());

        // 6. Torn read on first attempt succeeds on second attempt.
        int readsOfParts1 = 0;
        auto tornOnce = [&](uintptr_t a, void* d, size_t n) {
            if (!mem.read(a, d, n)) return false;
            if (a == parts1Addr && n == sizeof(parts1) && ++readsOfParts1 == 2) {
                // Corrupt the verification read on attempt 1 only.
                uint32_t* p = reinterpret_cast<uint32_t*>(d);
                p[0] ^= 0xFFu;
            }
            return true;
        };
        const auto resRetry = scanOwnedRecords(tornOnce, base);
        assert(resRetry.status == ScanStatus::Ok);
        assert(resRetry.cars.size() == 2);
        assert(resRetry.cars[0].parts[0] == 0xAA01u);

        // 7. Always-torn row is skipped while other valid rows remain.
        int tornCounter = 0;
        auto alwaysTornRow1 = [&](uintptr_t a, void* d, size_t n) {
            if (!mem.read(a, d, n)) return false;
            if (a == parts1Addr && n == sizeof(parts1)) {
                uint32_t* p = reinterpret_cast<uint32_t*>(d);
                p[0] += uint32_t(++tornCounter);
            }
            return true;
        };
        const auto resTorn = scanOwnedRecords(alwaysTornRow1, base);
        assert(resTorn.status == ScanStatus::Ok);
        assert(resTorn.cars.size() == 1);
        assert(resTorn.cars[0].saveKey == 202u);
    }

    // 8. buildRestorePlan: removals before fits, tracker filtering, loose parts, off-build safety.
    {
        constexpr uint32_t kSlotPaint = kPrimaryPaintSlot;
        constexpr uint32_t kSlotSpoiler = 0x10000001u;
        constexpr uint32_t kSlotBumper = 0x10000002u;
        constexpr uint32_t kSlotWheels = kRimsSlot;

        auto slotOf = [&](uint32_t part) -> uint32_t {
            switch (part) {
                case 0xA1u: case 0xA2u: return kSlotPaint;
                case 0xB1u: return kSlotSpoiler;
                case 0xC1u: return kSlotBumper;
                case 0xD1u: return kSlotWheels;
                case 0x8BC8BE8Du: return kTrackerSlot;
                default: return 0;
            }
        };

        // Owned car has: paint 0xA2, bumper 0xC1 (already on car), wheels 0xD1, tracker 0x8BC8BE8D, loose 0x9999.
        // Spawned car currently has: paint 0xA1, spoiler 0xB1 (should be removed!), bumper 0xC1 (matches!), tracker.
        const std::vector<uint32_t> ownedParts = {0xA2u, 0xC1u, 0xD1u, 0x8BC8BE8Du, 0x9999u, 0x9999u};
        const std::vector<std::pair<uint32_t, uint32_t>> curSlots = {
            {kSlotPaint, 0xA1u},
            {kSlotSpoiler, 0xB1u},
            {kSlotBumper, 0xC1u},
            {kTrackerSlot, 0x8BC8BE8Du},
        };

        // With skipTracker = true:
        const RestorePlan p1 = buildRestorePlan(ownedParts, curSlots, slotOf, true);
        // Expected slotChanges: removal of spoiler (0xB1 -> 0) first, then paint (0xA2), then wheels (0xD1).
        // Bumper 0xC1 already matches so skipped; tracker skipped.
        assert(p1.slotChanges.size() == 3);
        assert(p1.slotChanges[0] == std::make_pair(kSlotSpoiler, 0u));
        assert(p1.slotChanges[1] == std::make_pair(kSlotPaint, 0xA2u));
        assert(p1.slotChanges[2] == std::make_pair(kSlotWheels, 0xD1u));
        assert(p1.looseParts.size() == 1 && p1.looseParts[0] == 0x9999u);

        // With skipTracker = false (Owned Vehicles 1:1 Scooter Bros restore):
        // if an owned car has no tracker in its parts list, any factory tracker on the fresh spawn is removed automatically.
        const std::vector<uint32_t> ownedNoTracker = {0xA2u, 0xC1u, 0xD1u};
        const RestorePlan pOwned = buildRestorePlan(ownedNoTracker, curSlots, slotOf, false);
        assert(pOwned.slotChanges.size() == 4);
        assert(pOwned.slotChanges[0] == std::make_pair(kSlotSpoiler, 0u));
        assert(pOwned.slotChanges[1] == std::make_pair(kTrackerSlot, 0u));
        assert(pOwned.slotChanges[2] == std::make_pair(kSlotPaint, 0xA2u));
        assert(pOwned.slotChanges[3] == std::make_pair(kSlotWheels, 0xD1u));
        assert(pOwned.looseParts.empty());

        // Off-build safety: if slotOf returns 0 for every part, never strip current slots!
        const RestorePlan pOff = buildRestorePlan(ownedParts, curSlots, [](uint32_t) { return 0u; }, true);
        assert(pOff.slotChanges.empty());
        assert(pOff.looseParts.size() == 4);  // 0xA2, 0xC1, 0xD1, 0x9999 (tracker skipped)
    }

    // 9. formatOwnedLabels disambiguates duplicate model names cleanly.
    {
        const auto labels = formatOwnedLabels({"Elegy (1990)", "'70 Ganado", "Elegy (1990)", "Comet (1988)"});
        assert(labels.size() == 4);
        assert(labels[0] == "1. Elegy (1990) (#1)");
        assert(labels[1] == "2. '70 Ganado");
        assert(labels[2] == "3. Elegy (1990) (#2)");
        assert(labels[3] == "4. Comet (1988)");
    }

    // 10. matchGarageBinding prefers active protagonist saveKey, falls back cleanly to other lead or phone serial.
    {
        constexpr uint32_t kJason = 0x072B3FF4u, kLucia = 0xD058819Fu;
        const std::vector<GarageBinding> garage = {
            {kLucia, 0x1001u, 101u, 11, 22, false},
            {kJason, 0x2002u, 101u, 33, 44, true},
            {kLucia, 0x3003u, 202u, 55, 66, false},
            {kJason, 0x4004u, 0u, 77, 88, false},
        };
        const GarageBinding* m1 = matchGarageBinding(101u, 0u, kJason, garage);
        assert(m1 && m1->owner == kJason && m1->serial == 0x2002u && m1->itemA == 33 && m1->equipped);

        const GarageBinding* m2 = matchGarageBinding(202u, 0u, kJason, garage);
        assert(m2 && m2->owner == kLucia && m2->serial == 0x3003u);

        const GarageBinding* m3 = matchGarageBinding(999u, 0x4004u, kJason, garage);
        assert(m3 && m3->owner == kJason && m3->serial == 0x4004u && m3->itemA == 77);

        const GarageBinding* m4 = matchGarageBinding(999u, 0u, kJason, garage);
        assert(m4 == nullptr);
    }

    // 11. replacedByOrder: only the lead's previous owned car, or another copy of the ordered one, goes.
    {
        constexpr uint32_t kJason = 0x072B3FF4u, kLucia = 0xD058819Fu;
        const std::vector<GarageBinding> garage = {
            {kJason, 0x10u, 1u, 1, 1, true}, {kJason, 0x20u, 2u, 2, 2, false}, {kLucia, 0x30u, 3u, 3, 3, true}};
        const Order o{kJason, kJason, 0x20u, 0x10u};
        const auto car = [](uint32_t serial, bool delivered = false) { OutCar c; c.serial = serial; c.delivered = delivered; return c; };
        assert(replacedByOrder(o, car(0x10u), garage));         // the tracked one
        assert(replacedByOrder(o, car(0x10u), {}));             // garages unread: still the lead's tracked one
        assert(replacedByOrder(o, car(0x20u), garage));         // a copy of the ordered car
        assert(replacedByOrder(o, car(0u, true), garage));      // delivered here, no serial
        assert(!replacedByOrder(o, car(0u), garage));           // traffic
        assert(!replacedByOrder(o, car(UINT32_MAX), garage));   // no decorator
        assert(!replacedByOrder(o, car(0x40u), garage));        // a serial no garage has
        const Order untracked{kJason, kJason, 0x20u, 0u};
        assert(replacedByOrder(untracked, car(0x10u), garage)); // his, though the story didn't say which was out
        assert(!replacedByOrder(untracked, car(0x10u), {}));
        assert(!replacedByOrder(o, car(0x30u), garage));        // Lucia's
        assert(!replacedByOrder(o, car(0x30u, true), garage));  // Lucia's, even if delivered here
        OutCar fresh = car(0x20u); fresh.isNew = true;
        assert(!replacedByOrder(o, fresh, garage));             // never the new car
        OutCar mission = car(0x10u, true); mission.mission = true;
        assert(!replacedByOrder(o, mission, garage));
        // Lucia's car ordered while playing Jason: his stays; an old copy of hers goes.
        const Order hers{kJason, kLucia, 0x30u, 0x10u};
        assert(!replacedByOrder(hers, car(0x10u, true), garage));
        assert(replacedByOrder(hers, car(0x30u), garage));
        // Nothing known (you play a model): nothing goes, and unset serials never match each other.
        assert(!replacedByOrder(Order{}, car(0u, true), garage));
        assert(!replacedByOrder(Order{kJason, kJason, 0u, 0u}, car(0u), garage));
        assert(!replacedByOrder(Order{kJason, kJason, UINT32_MAX, UINT32_MAX}, car(UINT32_MAX), garage));
    }

    // 12. fadeAlpha runs 0 to 255 and back, clamped.
    {
        assert(fadeAlpha(0, 0.7, true) == 0 && fadeAlpha(0.7, 0.7, true) == 255 && fadeAlpha(0.35, 0.7, true) == 128);
        assert(fadeAlpha(0, 0.7, false) == 255 && fadeAlpha(9, 0.7, false) == 0 && fadeAlpha(-1, 0.7, false) == 255);
        assert(fadeAlpha(0, 0, true) == 255);
    }

    std::puts("PASS: Scooter Bros owned-vehicle scanner, kit catalog lookup, torn-read checks, restore plan, labels, garage matcher, previous-car rule, and fades");
    return 0;
}
