// Kerosene - Owned Vehicles (Scooter Bros) read-only record scanner and part-restore planner.
//
// Reads the game's live vehicle save-record table (Xbox Series 1.0.2.1, PE timestamp 1794606036)
// strictly read-only, with instruction-signature verification and torn-read checks, so Kerosene can
// list and spawn every owned car registered in the Scooter Bros app with its full saved kit, paint,
// wheels, body mods, liveries, and performance parts.
//
// Pure C++17 header (no Windows headers) so unit tests run directly on Linux with -Wall -Wextra -Werror.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace scooter {

// Build 1794606036 (Xbox Series 1.0.2.1) RVAs and verified 16-byte instruction prefixes.
constexpr uint32_t kOwnedCountRva = 0x0A4B9C2Cu;
constexpr uint32_t kOwnedTableRva = 0x0A4B9C30u;
constexpr uint32_t kOwnedLookupRva = 0x024EF550u;
constexpr uint32_t kOwnedTableLoadRva = 0x024EF562u;

constexpr std::array<uint8_t, 16> kOwnedLookupSig = {
    0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x8B,
    0x05, 0xCF, 0xA6, 0xFC, 0x07, 0x48, 0x85, 0xC0};
constexpr std::array<uint8_t, 16> kOwnedTableLoadSig = {
    0x4C, 0x8B, 0x15, 0xC7, 0xA6, 0xFC, 0x07, 0x48,
    0xC1, 0xE0, 0x03, 0x45, 0x31, 0xDB, 0x4B, 0x8B};

// Kit catalog RVAs (same item database verified by vmods at 0x0381673A).
constexpr uint32_t kCatalogSigRva = 0x0381673Au;
constexpr std::array<uint8_t, 14> kCatalogSig = {
    0x4C, 0x8B, 0x25, 0x77, 0xD7, 0x36, 0x07,
    0x4C, 0x8B, 0x2D, 0x78, 0xD7, 0x36, 0x07};
constexpr uint32_t kItemDbBaseRva = 0x0AB83EC0u;
constexpr uint32_t kKitCatalogRva = 0x0A922F20u;

// Known paint & tracker slot hashes (data/vehicle_parts.txt, trackers.cpp).
constexpr uint32_t kPrimaryPaintSlot = 0xFDB508CBu;
constexpr uint32_t kSecondaryPaintSlot = 0x96853611u;
constexpr uint32_t kLiverySlot = 0x805D8F10u;
constexpr uint32_t kRimsSlot = 0x975AC445u;
constexpr uint32_t kTrackerSlot = 0x8C570222u;
constexpr std::array<uint32_t, 5> kTrackerParts = {
    0x8BC8BE8Du, 0x3A402C7Eu, 0xBCD8A25Fu, 0x6CFDDD3Eu, 0x2147F71Cu};

constexpr uint32_t kMaxOwnedRecords = 1024;
constexpr uint32_t kMaxOwnedParts = 2048;

inline bool isTrackerPart(uint32_t hash) {
    return std::find(kTrackerParts.begin(), kTrackerParts.end(), hash) != kTrackerParts.end();
}

inline bool plausibleAddr(uintptr_t p, size_t align = 8) {
    return p >= 0x10000ull && p < 0x00007FFFFFFE0000ull && (p % align) == 0;
}

struct RawOwnedRecord {
    uint32_t saveKey;
    uint32_t reserved;
    uint32_t kit;
    uint32_t model32;
    uint32_t capacity;
    uint32_t count;
    uintptr_t parts;
};
static_assert(sizeof(RawOwnedRecord) == 32 && offsetof(RawOwnedRecord, parts) == 24);

struct OwnedRecord {
    uint32_t saveKey = 0;
    uint32_t kit = 0;
    uint32_t model32 = 0;
    uint64_t modelKey = 0;
    std::vector<uint32_t> parts;
};

enum class ScanStatus {
    Ok,
    UnsupportedBuild,
    SignatureMismatch,
    TableUnreadable,
    Empty,
};

struct ScanResult {
    ScanStatus status = ScanStatus::Empty;
    std::vector<OwnedRecord> cars;
    uint32_t totalRows = 0;
    uint32_t skippedRows = 0;
};

// Resolves a 32-bit mod kit hash to its 64-bit model key via the game's sorted kit catalog.
// Returns 0 if the signature fails, the catalog is dirty/unreadable, or the kit is not found.
template <class Read>
uint64_t lookupKitModel(Read read, uintptr_t base, uint32_t kitHash) {
    if (!kitHash || kitHash == UINT32_MAX || !plausibleAddr(base)) return 0;
    std::array<uint8_t, 14> sig{};
    if (!read(base + kCatalogSigRva, sig.data(), sig.size()) || sig != kCatalogSig) return 0;

    uintptr_t db = 0, catalog = 0;
    if (!read(base + kItemDbBaseRva, &db, sizeof(db)) || !plausibleAddr(db)) return 0;
    if (!read(base + kKitCatalogRva, &catalog, sizeof(catalog)) || !plausibleAddr(catalog)) return 0;

    uint8_t sorted = 0, dirty = 1;
    uint32_t count = 0;
    uintptr_t offsets = 0;
    if (!read(catalog + 0x20, &sorted, 1) || sorted != 1) return 0;
    if (!read(catalog + 0x21, &dirty, 1) || dirty != 0) return 0;
    if (!read(catalog + 0x14, &count, sizeof(count)) || count == 0 || count > 1000000u) return 0;
    if (!read(catalog + 0x18, &offsets, sizeof(offsets)) || !plausibleAddr(offsets, 4)) return 0;

    uint32_t lo = 0, hi = count;
    while (lo < hi) {
        const uint32_t mid = lo + (hi - lo) / 2;
        uint32_t off = 0;
        if (!read(offsets + uintptr_t(mid) * 4u, &off, sizeof(off)) || !off) return 0;
        const uintptr_t obj = db + off;
        if (!plausibleAddr(obj)) return 0;
        uint32_t hash = 0;
        if (!read(obj + 0x20, &hash, sizeof(hash))) return 0;
        if (hash == kitHash) {
            uint8_t validFlag = 0;
            uintptr_t meta = 0;
            uint64_t modelKey = 0;
            if (!read(obj + 0x19, &validFlag, 1) || validFlag != 1) return 0;
            if (!read(obj + 0x10, &meta, sizeof(meta)) || !plausibleAddr(meta)) return 0;
            if (!read(meta + 0x18, &modelKey, sizeof(modelKey))) return 0;
            return modelKey;
        }
        if (hash < kitHash) lo = mid + 1;
        else hi = mid;
    }
    return 0;
}

// Scans the live vehicle save-record table for all owned Scooter Bros vehicles.
// Safe against torn reads: verifies table pointers, record header, and part array twice.
template <class Read>
ScanResult scanOwnedRecords(Read read, uintptr_t base, bool resolveKits = true) {
    ScanResult out;
    if (!plausibleAddr(base)) {
        out.status = ScanStatus::TableUnreadable;
        return out;
    }

    std::array<uint8_t, 16> s1{}, s2{};
    if (!read(base + kOwnedLookupRva, s1.data(), s1.size()) || s1 != kOwnedLookupSig ||
        !read(base + kOwnedTableLoadRva, s2.data(), s2.size()) || s2 != kOwnedTableLoadSig) {
        out.status = ScanStatus::SignatureMismatch;
        return out;
    }

    uint32_t count = 0;
    uintptr_t table = 0;
    if (!read(base + kOwnedCountRva, &count, sizeof(count))) {
        out.status = ScanStatus::TableUnreadable;
        return out;
    }
    if (count == 0) {
        out.status = ScanStatus::Empty;
        return out;
    }
    if (count > kMaxOwnedRecords || !read(base + kOwnedTableRva, &table, sizeof(table)) || !plausibleAddr(table)) {
        out.status = ScanStatus::TableUnreadable;
        return out;
    }

    std::vector<uintptr_t> refs(count);
    if (!read(table, refs.data(), refs.size() * sizeof(uintptr_t))) {
        out.status = ScanStatus::TableUnreadable;
        return out;
    }

    out.totalRows = count;
    std::unordered_set<uint32_t> seenKeys;

    for (uint32_t i = 0; i < count; ++i) {
        const uintptr_t row = refs[i];
        if (!plausibleAddr(row)) {
            ++out.skippedRows;
            continue;
        }

        bool captured = false;
        OwnedRecord rec;
        for (int attempt = 0; attempt < 2 && !captured; ++attempt) {
            RawOwnedRecord raw{};
            if (!read(row + 0x10, &raw, sizeof(raw))) break;
            if (!raw.saveKey || raw.saveKey == UINT32_MAX ||
                !raw.model32 || raw.model32 == UINT32_MAX ||
                raw.count == 0 || raw.count > kMaxOwnedParts || raw.count > raw.capacity ||
                !plausibleAddr(raw.parts, 4)) {
                break;
            }

            std::vector<uint32_t> a(raw.count), b(raw.count);
            if (!read(raw.parts, a.data(), a.size() * sizeof(uint32_t))) break;

            // Verify nothing moved or tore while reading the record.
            uint32_t countAfter = 0;
            uintptr_t tableAfter = 0, rowAfter = 0;
            RawOwnedRecord verify{};
            if (!read(base + kOwnedCountRva, &countAfter, sizeof(countAfter)) || countAfter != count ||
                !read(base + kOwnedTableRva, &tableAfter, sizeof(tableAfter)) || tableAfter != table ||
                !read(table + uintptr_t(i) * sizeof(uintptr_t), &rowAfter, sizeof(rowAfter)) || rowAfter != row ||
                !read(row + 0x10, &verify, sizeof(verify)) ||
                verify.saveKey != raw.saveKey || verify.kit != raw.kit || verify.model32 != raw.model32 ||
                verify.capacity != raw.capacity || verify.count != raw.count || verify.parts != raw.parts ||
                !read(raw.parts, b.data(), b.size() * sizeof(uint32_t)) || a != b) {
                continue;  // retry once on torn read
            }

            rec.saveKey = raw.saveKey;
            rec.kit = raw.kit;
            rec.model32 = raw.model32;
            rec.modelKey = resolveKits ? lookupKitModel(read, base, raw.kit) : 0;
            rec.parts = std::move(a);
            captured = true;
        }

        if (!captured) {
            ++out.skippedRows;
            continue;
        }
        if (!seenKeys.insert(rec.saveKey).second) {
            ++out.skippedRows;
            continue;
        }
        out.cars.push_back(std::move(rec));
    }

    out.status = out.cars.empty() ? ScanStatus::Empty : ScanStatus::Ok;
    return out;
}

// Plan for restoring an owned Scooter Bros car's parts 1:1 onto a freshly spawned vehicle.
struct RestorePlan {
    // (slot, part) pairs in apply order: removals (part == 0) first, then fits (part != 0).
    std::vector<std::pair<uint32_t, uint32_t>> slotChanges;
    // Parts with no slot (slotOf == 0), to be added via vmods::addPart if missing.
    std::vector<uint32_t> looseParts;
};

template <class SlotLookup>
RestorePlan buildRestorePlan(const std::vector<uint32_t>& ownedParts,
                             const std::vector<std::pair<uint32_t, uint32_t>>& currentSlots,
                             SlotLookup slotOf,
                             bool skipTracker) {
    RestorePlan plan;
    std::unordered_set<uint32_t> ownedSet;
    ownedSet.reserve(ownedParts.size());

    std::vector<uint32_t> slotOrder;
    std::unordered_map<uint32_t, uint32_t> wantedBySlot;
    std::unordered_set<uint32_t> looseSeen;

    for (uint32_t part : ownedParts) {
        if (!part || part == UINT32_MAX) continue;
        if (skipTracker && isTrackerPart(part)) continue;
        ownedSet.insert(part);
        const uint32_t slot = slotOf(part);
        if (slot != 0 && slot != UINT32_MAX) {
            if (skipTracker && slot == kTrackerSlot) continue;
            if (!wantedBySlot.count(slot)) slotOrder.push_back(slot);
            wantedBySlot[slot] = part;
        } else if (looseSeen.insert(part).second) {
            plan.looseParts.push_back(part);
        }
    }

    std::unordered_map<uint32_t, uint32_t> currentBySlot;
    currentBySlot.reserve(currentSlots.size());
    for (const auto& kv : currentSlots) currentBySlot[kv.first] = kv.second;

    // 1. Removals first: strip stock parts in slots that the owned car left empty,
    //    only when slotOf() succeeded for at least one part (so we never strip everything off-build).
    if (!wantedBySlot.empty()) {
        for (const auto& kv : currentSlots) {
            const uint32_t slot = kv.first;
            const uint32_t cur = kv.second;
            if (!slot || !cur) continue;
            if (skipTracker && slot == kTrackerSlot) continue;
            if (wantedBySlot.count(slot)) continue;
            if (ownedSet.count(cur)) continue;
            plan.slotChanges.emplace_back(slot, 0u);
        }
    }

    // 2. Fits next: apply every slot where the owned car's part differs from the current vehicle.
    for (uint32_t slot : slotOrder) {
        const uint32_t want = wantedBySlot[slot];
        const auto it = currentBySlot.find(slot);
        if (it != currentBySlot.end() && it->second == want) continue;
        plan.slotChanges.emplace_back(slot, want);
    }

    return plan;
}

// Formats numbered menu labels, adding (#1), (#2)... when the player owns multiple cars of the same model.
inline std::vector<std::string> formatOwnedLabels(const std::vector<std::string>& displayNames) {
    std::unordered_map<std::string, int> totals;
    for (const auto& name : displayNames) ++totals[name];

    std::unordered_map<std::string, int> seen;
    std::vector<std::string> out;
    out.reserve(displayNames.size());
    for (size_t i = 0; i < displayNames.size(); ++i) {
        const std::string& name = displayNames[i];
        char buf[256];
        if (totals[name] > 1) {
            const int n = ++seen[name];
            std::snprintf(buf, sizeof(buf), "%zu. %s (#%d)", i + 1, name.c_str(), n);
        } else {
            std::snprintf(buf, sizeof(buf), "%zu. %s", i + 1, name.c_str());
        }
        out.emplace_back(buf);
    }
    return out;
}

// Story VM garage item metadata used to bind a spawned Scooter Bros vehicle back to its
// existing personal-vehicle entry (so GTA VI recognizes ownership, blip, trunk, and tracking).
struct GarageBinding {
    uint32_t owner = 0;     // kJason (0x072B3FF4) or kLucia (0xD058819F)
    uint32_t serial = 0;    // personal vehicle serial (decorator 0x45EEBD7D)
    uint32_t saveKey = 0;   // vehicle save-record key (0x0A4B9C30 table)
    uint64_t itemA = 0;     // garage ItemId low/first cell
    uint64_t itemB = 0;     // garage ItemId high/second cell
    bool equipped = false;

    bool valid() const { return owner != 0 && serial != 0 && (itemA != 0 || itemB != 0); }
};

// Matches an owned vehicle save record against the Story VM garage items, preferring an exact
// saveKey match on the active character, then saveKey on the other character, then phone-observed serial.
inline const GarageBinding* matchGarageBinding(uint32_t saveKey,
                                               uint32_t phoneSerial,
                                               uint32_t preferredOwner,
                                               const std::vector<GarageBinding>& items) {
    const GarageBinding* fallbackBySaveKey = nullptr;
    const GarageBinding* fallbackBySerial = nullptr;
    for (const GarageBinding& b : items) {
        if (!b.valid()) continue;
        if (saveKey && b.saveKey == saveKey) {
            if (preferredOwner && b.owner == preferredOwner) return &b;
            if (!fallbackBySaveKey) fallbackBySaveKey = &b;
        }
        if (phoneSerial && b.serial == phoneSerial) {
            if (preferredOwner && b.owner == preferredOwner && !fallbackBySaveKey) {
                fallbackBySerial = &b;
            } else if (!fallbackBySerial) {
                fallbackBySerial = &b;
            }
        }
    }
    return fallbackBySaveKey ? fallbackBySaveKey : fallbackBySerial;
}

inline bool realSerial(uint32_t serial) { return serial != 0 && serial != UINT32_MAX; }

// Like the Scooter Bros app, one owned car per character is out at a time. What an order knows when it looks at a car
// that might be the previous one.
struct Order {
    uint32_t lead = 0;           // who you play
    uint32_t owner = 0;          // whose car was ordered
    uint32_t serial = 0;         // the ordered car's
    uint32_t trackedBefore = 0;  // the lead's personal vehicle before this order (the story's vehicle manager), or 0
};
struct OutCar {
    uint32_t serial = 0;      // its serial decorator, or 0
    bool delivered = false;   // the car this menu last delivered for the lead (still the same vehicle)
    bool isNew = false;       // the car just ordered
    bool mission = false;     // a story mission's vehicle now
};

// True: this car is an owned car of the lead's that's still out (or another copy of the one just ordered), so it goes. Any
// other car stays: no serial and not delivered here, a serial no garage of the lead's has, the other character's, or a mission's.
inline bool replacedByOrder(const Order& o, const OutCar& car, const std::vector<GarageBinding>& garages) {
    if (car.isNew || car.mission) return false;
    if (realSerial(car.serial) && car.serial == o.serial) return true;
    if (!o.lead || o.owner != o.lead) return false;
    if (realSerial(car.serial)) {
        bool leads = false, others = false;
        for (const GarageBinding& b : garages) {
            if (b.serial != car.serial) continue;
            (b.owner == o.lead ? leads : others) = true;
        }
        if (others && !leads) return false;
        if (leads) return true;  // one owned car is out at a time, whichever way the last one was ordered
    }
    return car.delivered || (realSerial(car.serial) && car.serial == o.trackedBefore);
}

// Alpha (0-255) of a car fading in or out, `t` seconds into a fade of `length` seconds.
inline int fadeAlpha(double t, double length, bool in) {
    double f = length > 0 ? t / length : 1.0;
    f = f < 0 ? 0 : f > 1 ? 1 : f;
    return int(255.0 * (in ? f : 1.0 - f) + 0.5);
}

}  // namespace scooter

