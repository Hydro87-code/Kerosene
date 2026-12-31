// The simulator's feature runs (KEROSENE_SIM_FEATURE=<what>): variants and their previews, the previews that go along with
// you, a meal's buffs, Replace a Garage Vehicle, and Noclip with the controller. Worked with the pad, as you would.
#include "kerosene.h"
#include "feature_harness.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <thread>
namespace personalVehicle { extern bool g_simRunning; }

namespace featsim {
Tally g_tally;

// A polygon as the overlay takes it: one strip per run of pixel rows with the same edges (half a pixel apart or less).
void poly(const float* xy, int n, uint32_t c) {
    if ((c & 0xFFu) == 0) return;
    ++g_tally.polys;
    float y0 = 1e9f, y1 = -1e9f;
    for (int i = 0; i < n; ++i) y0 = std::min(y0, xy[2 * i + 1] * 1080.f), y1 = std::max(y1, xy[2 * i + 1] * 1080.f);
    float l0 = -1e9f, r0 = -1e9f;
    for (float y = std::floor(y0 + .5f) + .5f; y < y1; y += 1.f) {
        float l = 1e9f, r = -1e9f;
        for (int i = 0; i < n; ++i) {
            const float ax = xy[2 * i] * 1920.f, ay = xy[2 * i + 1] * 1080.f;
            const float bx = xy[2 * ((i + 1) % n)] * 1920.f, by = xy[2 * ((i + 1) % n) + 1] * 1080.f;
            if ((ay <= y) == (by <= y)) continue;
            const float x = ax + (y - ay) * (bx - ax) / (by - ay);
            l = std::min(l, x), r = std::max(r, x);
        }
        ++g_tally.polyRows;
        if (r > l && (std::fabs(l - l0) >= .5f || std::fabs(r - r0) >= .5f)) ++g_tally.items, l0 = l, r0 = r;
    }
}
void maskOn(const uint8_t*, int, int) { ++g_tally.masks; }
void maskOff() {}
}  // namespace featsim

namespace ui { int testPageByTitle(const char* title); }
// With the menu open the game gets nothing of the d-pad; and flying has the whole pad.
static void padCheck(featsim::Harness& h) {
#define CHK(cond, ...) h.check(cond, util::fmt(__VA_ARGS__))
    constexpr int kUp = 1, kDown = 2, kLeft = 4, kRight = 8, kL1 = 0x100, kR1 = 0x200, kCross = 0x1000, kCircle = 0x2000, kSquare = 0x4000,
                  kTriangle = 0x8000, kTouch = 0x20;
    auto tap = [&](int b) { h.pad(b); h.frames(3); h.pad(0); h.frames(3); };
    auto hold = [&](int b, double s) { h.pad(b); h.frames(int(s * 60)); h.pad(0); h.frames(3); };
    auto saved = [](const char* key) { util::Ini ini; ini.load(util::dataDir() + L"settings.ini"); return ini.getf(key, -1.f); };
    auto is = [](const std::set<uint32_t>& s, const char* n) { return s.count(util::joaat(n)) != 0; };
    auto at = [] { return game::coords(game::me()); };

    printf("== the open menu has the d-pad\n");
    CHK(h.off().empty(), "menu closed: nothing of the game's is off");
    h.toggleMenu(); h.frames(20);
    CHK(ui::isOpen(), "RB + Left opens it");
    for (int b : {0, kUp, kDown, kLeft, kRight}) {
        h.pad(b); h.frames(2);
        const auto m = h.off();
        CHK(is(m, "INPUT_PHONE") && is(m, "INPUT_CHARACTER_WHEEL") && is(m, "INPUT_VEH_RADIO_WHEEL") && is(m, "INPUT_VEH_HEADLIGHT") && (h.blocked() & VH_BLOCK_PAD_NAV),
            "phone, character wheel, radio and headlights are off with %d held", b);
        CHK(!is(m, "INPUT_MOVE_LR") && !is(m, "INPUT_VEH_ACCELERATE") && !is(m, "INPUT_LOOK_LR"), "walking, driving and looking aren't");
        h.pad(0); h.frames(3);
    }
    ui::close(); h.frames(60);
    CHK(h.off().empty(), "closed: all of it is the game's again");

    printf("== the d-pad still held when the menu closes\n");
    for (int b : {kUp, kDown, kLeft, kRight}) {
        h.toggleMenu(); h.frames(20);
        h.pad(b); h.frames(20);
        ui::close(); h.frames(5);
        bool kept = true;
        for (int i = 0; i < 300; ++i) { const auto m = h.off(); kept = kept && is(m, "INPUT_PHONE") && is(m, "INPUT_PHONE_CAMERA") && (h.blocked() & VH_BLOCK_PAD_NAV); }
        CHK(kept, "five seconds on, %d is still kept from the game", b);
        h.pad(0); h.frames(30);
        CHK(h.off().empty() && !(h.blocked() & VH_BLOCK_PAD_NAV), "let go: the game's again");
        h.pad(b); h.frames(30);
        CHK(h.off().empty() && !(h.blocked() & VH_BLOCK_PAD_NAV), "and the next press is the game's");
        h.pad(0); h.frames(10);
    }
    noclip::setActive(true); h.frames(10);
    h.pad(kLeft); h.frames(20);
    noclip::setActive(false); h.frames(5);
    {
        bool kept = true;
        for (int i = 0; i < 300; ++i) { const auto m = h.off(); kept = kept && is(m, "INPUT_PHONE_CAMERA") && (h.blocked() & VH_BLOCK_PAD_NAV); }
        CHK(kept, "held when Noclip ends: kept too");
    }
    h.pad(0); h.frames(60);
    CHK(h.off().empty(), "and given back");

    printf("== Noclip has the whole controller\n");
    auto s = h.off();
    CHK(s.empty(), "not flying, menu closed: nothing of the game's is off (%zu)", s.size());
    noclip::setActive(true); h.frames(5);
    s = h.off();
    for (const char* n : {"INPUT_PHONE", "INPUT_SPRINT", "INPUT_JUMP", "INPUT_ENTER", "INPUT_COVER", "INPUT_ATTACK", "INPUT_AIM", "INPUT_CHARACTER_WHEEL",
                          "INPUT_OPEN_WHEEL_MENU", "INPUT_MOVE_LR", "INPUT_MOVE_UD", "INPUT_VEH_ACCELERATE", "INPUT_VEH_BRAKE", "INPUT_VEH_EXIT",
                          "INPUT_VEH_HORN", "INPUT_LOOK_BEHIND", "INPUT_RELOAD", "INPUT_DUCK"})
        CHK(is(s, n), "off while flying: %s", n);
    CHK(!is(s, "INPUT_LOOK_LR") && !is(s, "INPUT_LOOK_UD"), "the right stick still turns the camera");
    CHK(!is(s, "INPUT_FRONTEND_PAUSE"), "Options is still the pause menu");
    CHK((h.blocked() & VH_BLOCK_PAD_NAV) != 0, "the d-pad, Cross and Circle are kept from the game");
    CHK((h.blocked() & VH_BLOCK_MOUSE) != 0, "and mouse clicks: no shot");
    for (const char* n : {"INPUT_ATTACK2", "INPUT_VEH_ATTACK", "INPUT_VEH_ATTACK2", "INPUT_VEH_PASSENGER_ATTACK", "INPUT_VEH_FLY_ATTACK"}) CHK(is(s, n), "off while flying: %s", n);
    auto distance = [&](int buttons) {  // a second forward with these held
        h.pad(buttons); h.sticks(0, 32767, 0, 0, 0, 0); h.frames(30);
        const Vector3 a = at(); h.frames(60);
        const float d = game::dist(a, at());
        h.pad(0); h.sticks(0, 0, 0, 0, 0, 0); h.frames(40);
        return d;
    };
    const float plain = distance(0), fast = distance(kR1), slow = distance(kL1);
    CHK(plain > 5.f && std::fabs(fast / plain - 4.f) < 0.3f, "R1 held: four times as fast (%.1f m, %.1f m)", plain, fast);
    CHK(std::fabs(slow / plain - 0.25f) < 0.05f, "L1 held: a quarter (%.1f m)", slow);
    const float z0 = at().z;
    h.sticks(0, 0, 0, 0, 0, 255); h.frames(60); h.sticks(0, 0, 0, 0, 0, 0); h.frames(30);
    const float z1 = at().z;
    h.sticks(0, 0, 0, 0, 255, 0); h.frames(60); h.sticks(0, 0, 0, 0, 0, 0); h.frames(30);
    CHK(z1 > z0 + 5.f && at().z < z1 - 5.f, "R2 up, L2 down (%.1f, %.1f, %.1f)", z0, z1, at().z);
    tap(kUp); h.frames(90);
    CHK(std::fabs(saved("noclip_speed") - 1.5f) < 0.01f, "D-pad up: the speed a step up, saved (%.2f)", saved("noclip_speed"));
    tap(kDown); tap(kDown); h.frames(90);
    CHK(std::fabs(saved("noclip_speed") - 0.9f) < 0.01f, "down twice (%.2f)", saved("noclip_speed"));
    hold(kUp, 5.0); h.frames(90);
    CHK(std::fabs(saved("noclip_speed") - 10.f) < 0.01f, "held: it repeats, to 10x (%.2f)", saved("noclip_speed"));
    tap(kCircle); h.frames(20);
    CHK(noclip::active(), "a tap of Circle changes nothing");
    h.pad(kR1); h.frames(30); h.pad(kR1 | kLeft); h.frames(5); h.pad(0); h.frames(5);
    CHK(!ui::isOpen(), "Left while R1 has been held for speed doesn't open the menu");
    h.toggleMenu(); h.frames(10);
    CHK(ui::isOpen() && noclip::active(), "R1 + Left together still does");
    const float kept = saved("noclip_speed");
    tap(kDown); tap(kDown); h.frames(90);
    CHK(std::fabs(saved("noclip_speed") - kept) < 0.01f, "with the menu open the d-pad is the menu's");
    for (int i = 0; i < 6 && ui::isOpen(); ++i) { h.pad(kCircle); h.frames(60); h.pad(0); h.frames(10); }  // back out of the page it opened on
    CHK(!ui::isOpen() && noclip::active(), "Circle held to close the menu doesn't end the flight");
    h.pad(kCircle); h.frames(40);
    CHK(!noclip::active(), "Circle held: Noclip ends");
    s = h.off();
    CHK(is(s, "INPUT_MELEE_ATTACK_LIGHT") && (h.blocked() & VH_BLOCK_PAD_NAV), "Circle still held: the game doesn't get it");
    h.pad(0); h.frames(30);
    s = h.off();
    CHK(s.empty() && !(h.blocked() & VH_BLOCK_PAD_NAV), "let go: everything is the game's again (%zu)", s.size());

    (void)kCross, (void)kSquare, (void)kTriangle, (void)kTouch;
#undef CHK
}

namespace vmods { void simReset(bool on, uint32_t kit); extern std::map<uint64_t, std::vector<PresetRef>> g_simLive; extern uint32_t g_simMade; }
// Variants & Presets in one model: KEROSENE_SIM_FEATURE=preview-<model>.
static void previewCheck(featsim::Harness& h, const char* model) {
#define CHK(c, ...) h.check(bool(c), util::fmt(__VA_ARGS__))
    constexpr int kDown = 2, kCross = 0x1000;
    auto tap = [&](int b) { h.pad(b); h.frames(2); h.pad(0); h.frames(2); };
    auto noted = [&](const char* what) { return std::any_of(h.notes->begin(), h.notes->end(), [&](const std::string& s) { return s.find(what) != std::string::npos; }); };
    printf("== the variant preview\n");
    auto page = [](const std::string& start) {
        for (int id = 0; id < ui::menuCount(); ++id) if (ui::get(id).title.rfind(start, 0) == 0) return id;
        return -1;
    };
    const int variants = page("Variants & Presets"), liveries = page("Liveries & Factory Paints");
    auto presetIn = [](const std::string& text) {  // "... preset 1234ABCD)..."
        const size_t at = text.rfind("preset ");
        if (at == std::string::npos) return 0u;
        char* end = nullptr;
        const uint32_t v = uint32_t(strtoul(text.c_str() + at + 7, &end, 16));
        return end - (text.c_str() + at + 7) == 8 ? v : 0u;  // ("every preset for this vehicle" is no number)
    };
    {
        h.vehicle(false); h.frames(10);
        h.car(model); h.frames(20);
        const auto was = h.others();
        auto fresh = [&] {  // the cars that weren't there
            std::map<uint64_t, uint32_t> m;
            for (const auto& [id, preset] : h.others()) if (!was.count(id)) m[id] = preset;
            return m;
        };
        ui::open(); h.frames(10); ui::push(variants); h.frames(10);
        const auto& items = ui::get(variants).items;
        int rows = 0, right = 0, seen = 0, bodyless = 0, none = 0;
        bool rebuild = false;
        for (const ui::Item& it : items) {
            if (it.label == "Preview") CHK(it.offWhy.empty(), "%s: Preview can be used (%s)", model, it.offWhy.c_str());
            rebuild = rebuild || it.label.find("Rebuild Vehicle") != std::string::npos;
        }
        if (std::string(model) == "maverick") {  // one kit for all 18: only the one you're in is marked, and the kit isn't on each row
            vmods::simReset(true, 0xA02CF032u);
            auto marks = [&](const char* w) {
                int n = 0;
                for (const ui::Item& it : ui::get(variants).items) n += presetIn(it.desc) && it.value && it.value().rfind(w, 0) == 0;
                return n;
            };
            ui::refresh(); h.frames(5);
            CHK(marks("") >= 18 && marks("Current Kit") == 0 && marks("Kit") == 0, "maverick: no row says its kit (%d rows, %d, %d)", marks(""), marks("Current Kit"), marks("Kit"));
            CHK(h.select("Next Variant"), "maverick: Next Variant is there");
            tap(kCross); h.frames(200);
            CHK(marks("Active") == 1 && marks("Current Kit") == 0, "maverick: then one row is Active, the others blank (%d, %d)", marks("Active"), marks("Current Kit"));
            vmods::simReset(false, 0);
            ui::close(); h.frames(150);
            return;
        }
        CHK(rebuild, "%s: the switch for a rebuild is there", model);
        for (int i = 0; i < int(items.size()); ++i) {
            const uint32_t preset = presetIn(items[size_t(i)].desc);
            if (!preset || (rows >= 8 && !vpresets::bodyless(preset))) continue;
            for (int n = 0; n < 600 && ui::selected() != i; ++n) tap(kDown);
            h.frames(150);
            const auto now = fresh();
            if (vpresets::bodyless(preset)) { ++bodyless, none += now.empty(); continue; }
            ++rows;
            if (now.size() == 1 && now.begin()->second == preset) ++right, seen += h.seen(now.begin()->first);
            else printf("    row %d wants %08X: %zu cars, the first with %08X\n", i, preset, now.size(), now.empty() ? 0u : now.begin()->second);
        }
        CHK(rows > 1 && right == rows, "%s: each row shows one car, with that row's own preset (%d of %d)", model, right, rows);
        CHK(seen == rows, "%s: on show and out of the way (%d of %d)", model, seen, rows);
        CHK(none == bodyless && (bodyless > 0) == (std::string(model) == "stockade" || std::string(model) == "tempesta"), "%s: none for a preset without a body (%d of %d)", model, none, bodyless);
        ui::close(); h.frames(150);
        CHK(fresh().empty(), "%s: gone with the menu (%zu left)", model, fresh().size());
        ui::open(); h.frames(10); ui::push(liveries); h.frames(10);
        int looks = 0;
        for (const ui::Item& it : ui::get(liveries).items) looks += it.label.rfind("Look: ", 0) == 0;
        CHK(looks > 0, "%s: the factory looks are listed (%d)", model, looks);
        CHK(h.select("Look: "), "%s: and can be picked", model);
        h.frames(150);
        CHK(fresh().size() == 1, "%s: with their preview (%zu)", model, fresh().size());
        tap(kCross); h.frames(400);
        CHK(noted(" look: ") || noted("no paint or livery of its own"), "%s: picking one reads it and says what it did", model);
        ui::close(); h.frames(150);
        CHK(fresh().empty(), "%s: and nothing is left behind (%zu)", model, fresh().size());
    }
#undef CHK
}

// Rebuild Vehicle: a variant built whole is swapped in for the car you're in; switched off, or where the game can't build one,
// the car you have gets it instead.
static bool wholeCheck(featsim::Harness& h) {
#define CHK(c, ...) h.check(bool(c), util::fmt(__VA_ARGS__))
    auto tap = [&](int b) { h.pad(b); h.frames(2); h.pad(0); h.frames(2); };
    int variants = -1;
    for (int id = 0; id < ui::menuCount(); ++id) if (ui::get(id).title.rfind("Variants & Presets", 0) == 0) variants = id;
    h.vehicle(false); h.frames(10); h.car("apc"); h.frames(20);
    const auto was = h.others();
    float car[3], now[3];
    h.where(0, car);
    ui::open(); h.frames(10); ui::push(variants); h.frames(10);
    const uint64_t old = game::vehicle().a;
    auto rows = [&] { std::vector<int> v; const auto& it = ui::get(variants).items; for (int i = 0; i < int(it.size()); ++i) if (it[size_t(i)].desc.find("(kit ") != std::string::npos) v.push_back(i); return v; };
    auto pick = [&](size_t n) { const auto r = rows(); if (n >= r.size()) return false; for (int k = 0; k < 600 && ui::selected() != r[n]; ++k) tap(2); tap(0x1000); h.frames(500); return true; };
    CHK(rows().size() >= 2, "the APC's variants (%zu)", rows().size());
    CHK(pick(0) && game::vehicle().a == old && h.preset(), "the game can't build one: the variant goes on your APC (%08X)", h.preset());
    h.whole(true);
    CHK(pick(1) && game::vehicle().valid() && game::vehicle().a != old, "it can: you're in a new one, built whole (%08X)", h.preset());
    h.where(0, now);
    CHK(std::fabs(now[0] - car[0]) + std::fabs(now[1] - car[1]) + std::fabs(now[2] - car[2]) < 1.f, "where the old one was");
    const uint64_t mine = game::vehicle().a;
    const uint32_t had = h.preset();
    CHK(h.select("Rebuild Vehicle"), "the switch");
    tap(0x1000);
    CHK(pick(0) && game::vehicle().a == mine && h.preset() != had, "off: it goes on the one you're in (%08X)", h.preset());
    h.whole(false);
    ui::close(); h.frames(150);
    CHK(h.others().size() == was.size(), "nothing left behind (%zu, %zu before)", h.others().size(), was.size());
#undef CHK
    return true;
}

// Save Current as Variant: a Rhino on a kit no preset of the list is on, kept and put on another Rhino.
static bool ownCheck(featsim::Harness& h) {
#define CHK(c, ...) h.check(bool(c), util::fmt(__VA_ARGS__))
    auto tap = [&](int b) { h.pad(b); h.frames(2); h.pad(0); h.frames(2); };
    constexpr uint32_t kPaint = 0x11110001u, kBody = 0x11110002u, kNoose = 0x22220001u, kPlate = 0x22220002u;
    int variants = -1;
    for (int id = 0; id < ui::menuCount(); ++id) if (ui::get(id).title.rfind("Variants & Presets", 0) == 0) variants = id;
    auto page = [&] { ui::close(); h.frames(10); ui::open(); h.frames(10); ui::push(variants); h.frames(10); };
    auto value = [&](const std::string& name) { for (const ui::Item& it : ui::get(variants).items) if (it.label == name && it.value) return it.value(); return std::string("-"); };
    auto noted = [&](const char* t) { for (const std::string& n : *h.notes) if (n.find(t) != std::string::npos) return true; return false; };
    auto rhino = [&](const char* model, uint32_t kit) { ui::close(); h.vehicle(false); h.frames(10); h.car(model); h.parts(kit); h.frames(20); };
    h.shop({{kNoose, kPaint}, {kPlate, kBody}}, {kNoose, kPlate});
    rhino("rhino", 0x205A1DACu);
    h.fitted(kPaint, kNoose), h.fitted(kBody, kPlate);
    page();
    CHK(h.select("Save Current as Variant"), "the row"); tap(0x1000); h.frames(10);
    const auto mine = vsaved::variantsOf(game::modelOf(game::vehicle()));
    CHK(mine.size() == 1 && mine[0].kit == 0x205A1DACu && mine[0].parts.size() == 2, "saved with its kit and parts (%zu)", mine.size());
    const std::string name = mine.empty() ? "?" : mine[0].name;
    CHK(value(name) == "Saved by You, Active", "%s is listed as yours and on (%s)", name.c_str(), value(name).c_str());
    { util::Ini ini; ini.load(util::dataDir() + L"variants_saved.ini"); CHK(ini.get("variant.1").find("205A1DAC") != std::string::npos, "and kept in its file"); }

    rhino("apc", 0x1u); page();
    CHK(value(name) == "-", "not in another vehicle");
    rhino("rhino", 0x44A336BFu);
    const auto was = h.others();
    page();
    CHK(value(name) == "Saved by You", "in another Rhino it's there again (%s)", value(name).c_str());
    CHK(h.select(name), "onto it"); h.frames(150);
    int ghosts = 0;
    for (const auto& [id, p] : h.others()) ghosts += !was.count(id) && h.seen(id);
    CHK(ghosts == 1 && !noted("parts on"), "it has a preview, with nothing said (%d)", ghosts);
    tap(0x1000); h.frames(300);
    CHK(h.fitted(kPaint, -1) == kNoose && h.fitted(kBody, -1) == kPlate, "picked: its parts are on (%08X %08X)", h.fitted(kPaint, -1), h.fitted(kBody, -1));
    CHK(noted("2 of 2 parts on") && noted("kept the vehicle's own mod kit"), "it says so, and that the kit stayed");

    h.whole(true);  // one that came from a preset is built whole from it, then gets its parts
    std::string listed;
    for (const ui::Item& it : ui::get(variants).items) if (it.desc.find("(kit ") != std::string::npos && listed.empty()) listed = it.label;
    CHK(h.select(listed), "a listed one (%s)", listed.c_str()); tap(0x1000); h.frames(500);
    const uint32_t preset = h.preset();
    h.fitted(kPaint, kNoose);
    page(); h.select("Save Current as Variant"); tap(0x1000); h.frames(10);
    const auto two = vsaved::variantsOf(game::modelOf(game::vehicle()));
    CHK(two.size() == 2 && two[1].preset == preset && two[1].name != two[0].name, "a second one, with its preset (%zu)", two.size());
    rhino("rhino", 0x44A336BFu); page();
    const uint64_t old = game::vehicle().a;
    CHK(two.size() == 2 && h.select(two[1].name), "onto a fresh Rhino"); tap(0x1000); h.frames(500);
    CHK(game::vehicle().a != old && h.preset() == preset && h.fitted(kPaint, -1) == kNoose, "built whole, and dressed");
    const uint64_t again = game::vehicle().a;  // the same preset already: still built anew
    page(); CHK(h.select(two[1].name), "once more"); tap(0x1000); h.frames(500);
    CHK(game::vehicle().a != again && h.fitted(kPaint, -1) == kNoose, "rebuilt although it's that preset already");
    rhino("rhino", 0x44A336BFu); page();  // the first one has no preset
    const uint64_t plain = game::vehicle().a;
    CHK(h.select(two[0].name), "the one without a preset"); tap(0x1000); h.frames(500);
    CHK(game::vehicle().a != plain && h.fitted(kPaint, -1) == kNoose, "is rebuilt too, from another of the model's");
    rhino("rhino", 0x205A1DACu); page();
    const uint64_t kit = game::vehicle().a;
    h.notes->clear();
    CHK(h.select(two[0].name), "on a vehicle with its kit"); tap(0x1000); h.frames(500);
    CHK(game::vehicle().a == kit && noted("couldn't be rebuilt"), "none to build it from: the kit isn't given up, and it says so");
    h.whole(false);

    CHK(vsaved::renameVariant(1, "NOOSE | Rhino"), "renamed"); page();
    CHK(value("NOOSE   Rhino") != "-", "under its new name");
    CHK(h.select("Rename or Delete Saved Variants"), "the page for it"); tap(0x1000); h.frames(10);
    CHK(h.select("Delete NOOSE   Rhino"), "delete"); tap(0x1000); h.frames(10);
    CHK(vsaved::variantsOf(game::modelOf(game::vehicle())).size() == 1, "one left");
    ui::close(); h.frames(150);
    ghosts = 0;
    for (const auto& [id, p] : h.others()) ghosts += h.seen(id);
    CHK(!ghosts, "no preview left behind");
    vmods::simReset(false, 0);
#undef CHK
    return true;
}

// Variants the game has and the shipped lists don't: met on the vehicle you're in, kept, and found for every vehicle.
static bool foundCheck(featsim::Harness& h) {
#define CHK(c, ...) h.check(bool(c), util::fmt(__VA_ARGS__))
    auto tap = [&](int b) { h.pad(b); h.frames(2); h.pad(0); h.frames(2); };
    int variants = -1;
    for (int id = 0; id < ui::menuCount(); ++id) if (ui::get(id).title.rfind("Variants & Presets", 0) == 0) variants = id;
    auto page = [&] { ui::close(); h.frames(10); ui::open(); h.frames(10); ui::push(variants); h.frames(10); };
    auto value = [&](const std::string& name) { for (const ui::Item& it : ui::get(variants).items) if (it.label.rfind(name, 0) == 0 && it.value) return it.value(); return std::string("-"); };
    auto noted = [&](const char* t) { for (const std::string& n : *h.notes) if (n.find(t) != std::string::npos) return true; return false; };
    auto sit = [&](const char* model, uint32_t kit, uint32_t made) { ui::close(); h.vehicle(false); h.frames(10); h.car(model); vmods::simReset(true, kit); vmods::g_simMade = made; h.frames(20); };
    sit("rhino", 0x44A336BFu, 0x74D01722u); page();
    CHK(value("NOOSE Rhino Tank") == "-" && value("Rhino Tank 1") == "Active", "a plain Rhino: nothing new (%s)", value("Rhino Tank 1").c_str());
    CHK(vfound::of(game::modelOf(game::vehicle())).empty(), "and nothing kept: it's a listed one");
    sit("rhino", 0x205A1DACu, 0xABCD0001u); page();
    CHK(value("NOOSE Rhino Tank") == "Active", "in the NOOSE one it's listed by name (%s)", value("NOOSE Rhino Tank").c_str());
    { util::Ini ini; ini.load(util::dataDir() + L"variants_found.ini"); CHK(ini.kv.size() == 1 && ini.kv.begin()->second == "205A1DAC:ABCD0001", "kept in its file, once"); }
    sit("rhino", 0x44A336BFu, 0x74D01722u); page();
    CHK(value("NOOSE Rhino Tank") == "Kit 205A1DAC", "and there in a plain Rhino (%s)", value("NOOSE Rhino Tank").c_str());
    sit("apc", 0xCF29880Cu, 0x823F16EEu); page();
    CHK(value("NOOSE Rhino Tank") == "-", "not in another vehicle");
    const uint64_t apc = game::modelOf(game::vehicle());
    vmods::g_simMade = 0;  // the stand-in is one value for every car
    vmods::g_simLive[apc] = {{0x823F16EEu, 0xCF29880Cu}, {0xABCD0002u, 0x33330001u}};
    h.notes->clear();
    CHK(h.select("Find Missing Variants"), "the check"); tap(0x1000); h.frames(400);
    CHK(noted("2 variants on 2 vehicles"), "both are counted (%s)", h.notes->empty() ? "nothing said" : h.notes->front().c_str());
    std::string text;
    for (const std::string& l : util::readLines(util::dataDir() + L"variants_report.txt")) text += l + "\n";
    CHK(text.find("205A1DAC | ABCD0001 | a vehicle in the world") != std::string::npos && text.find("33330001 | ABCD0002 | the game's list") != std::string::npos, "and in the report");
    CHK(text.find("823F16EE") == std::string::npos, "a listed one isn't");
    page();
    CHK(value("APC (Variant 2)") != "-", "the APC's is in the menu");
    vmods::g_simLive.clear(), vmods::g_simMade = 0, vmods::simReset(false, 0);
    ui::close(); h.frames(150);
#undef CHK
    return true;
}

// Replace a Garage Vehicle: the one picked becomes the one you're in, the others stay, and one the game can't place is refused.
static bool garageCheck(featsim::Harness& h) {
#define CHK(c, ...) h.check(bool(c), util::fmt(__VA_ARGS__))
    auto tap = [&](int b) { h.pad(b); h.frames(2); h.pad(0); h.frames(2); };
    int shop = -1;
    for (int id = 0; id < ui::menuCount(); ++id) if (ui::get(id).title == "Vehicle" && shop < 0) shop = id;
    bool console = false;
    auto garage = [&](const char* mine) {
        ui::close(); h.frames(10);
        h.garage({{"tempesta", 0xAAAA0001u}, {"banshee", 0xAAAA0002u}, {"stockade", 0u}}, console);
        h.newYou();  // as after a load
        h.car(mine); h.frames(400);
        ui::open(); h.frames(10); ui::push(shop); h.frames(60);
        CHK(h.select("Replace a Garage Vehicle"), "Replace a Garage Vehicle, in a %s", mine);
        tap(0x1000); h.frames(10);
    };
    auto pick = [&](const std::string& name) {
        CHK(h.select(name), "%s in the list", name.c_str());
        tap(0x1000); h.frames(10);
        CHK(h.select("Good to Know"), "the warning can be read");
        CHK(h.select("Replace It"), "Replace It");
        tap(0x1000); h.frames(150);
    };
    auto nameOf = [](const char* model) { for (const models::Model& m : models::list(models::VEHICLES)) if (m.name == model) return models::vehicleName(m); return std::string("?"); };
    h.registered(false);
    garage("patriot3");
    pick(nameOf("banshee"));
    CHK(h.stored(0xAAAA0002u, "patriot3", false) && h.stored(0xAAAA0001u, "tempesta", true), "the Banshee's place has the Patriot (1992), the other car stays");
    console = true;  // from here as a console gave it (28 Dec)
    h.requests(0, 0, 0, 0, false);  // the game's requests not found: the vehicle is replaced, the phone's name stays
    garage("patriot3");
    pick(nameOf("banshee"));
    CHK(h.stored(0xAAAA0002u, "patriot3", false) && h.stored(0xAAAA0001u, "tempesta", true), "the same when only the item's data has the record");
    {
        const uint64_t banshee = util::modelKey("banshee"), patriot = util::modelKey("patriot3"), tempesta = util::modelKey("tempesta");
        CHK(vgarage::phoneModel(banshee, 0, 0) == patriot && vgarage::phoneModel(tempesta, 0, 0) == tempesta, "the phone's card shows what's really in it");
        tap(0x2000); h.frames(400);
        CHK(h.select(nameOf("patriot3")) && !h.select(nameOf("banshee")), "the list has its real name");
        garage("patriot3");  // an older save: the Banshee is back
        CHK(h.select(nameOf("banshee")), "loaded in again: asked again, its own name");
        CHK(vgarage::phoneModel(banshee, 0, 0) == banshee, "and on the card");
        CHK(h.entries() == "tempesta:AAAA0001 banshee:AAAA0002 stockade:00000000 -", "the entries as they were: %s", h.entries().c_str());
    }
    {   // As a shop registers one: the entry itself is the new model's, with the same record
        const std::string before = "tempesta:AAAA0001 banshee:AAAA0002 stockade:00000000 -";
        const char* const after = "tempesta:AAAA0001 patriot3:AAAA0002 stockade:00000000 -";
        const uint64_t banshee = util::modelKey("banshee");
        auto said = [&](const char* what) { return !h.notes->empty() && h.notes->back().find(what) != std::string::npos; };
        auto last = [&] { return h.notes->empty() ? std::string() : h.notes->back(); };
        h.requests(1, 0, 0, 0, false);
        garage("patriot3");
        pick(nameOf("banshee")); h.frames(200);
        CHK(h.entries() == after, "replaced: %s", h.entries().c_str());
        CHK(h.stored(0xAAAA0002u, "patriot3", false) && h.records() == 2, "and the record has it");
        CHK(said("by name too"), "said so: %s", last().c_str());
        CHK(vgarage::phoneModel(banshee, 0, 0) == banshee, "the card has nothing to put right");
        tap(0x2000); h.frames(400);
        CHK(h.select(nameOf("patriot3")) && !h.select(nameOf("banshee")), "the list has it");
        // The record goes with the old entry: stored again
        h.requests(1, 0, 0, 0, true);
        garage("patriot3"); pick(nameOf("banshee")); h.frames(200);
        CHK(h.entries() == "tempesta:AAAA0001 patriot3:BBBB0001 stockade:00000000 -" && h.stored(0xBBBB0001u, "patriot3", false), "record gone with the entry: %s", h.entries().c_str());
        // Whatever goes wrong, once: the old entry is there after it, with its record
        const char* const kind[] = {"add", "remove", "data"};
        for (int k = 0; k < 3; ++k)
            {
                h.requests(1, k, k == 2 ? 2 : 1, 3, false);
                garage("patriot3"); pick(nameOf("banshee")); h.frames(1500);
                const bool again = k == 2;  // the data's write is tried again
                CHK(h.entries() == (again ? after : before.c_str()), "the %s refused once: %s", kind[k], h.entries().c_str());
                CHK(h.stored(0xAAAA0002u, "patriot3", false), "the record is kept");
                CHK(said(again ? "by name too" : "keeps the old name"), "said: %s", last().c_str());
            }
        for (int how = 0; how <= 2; ++how) {
            h.requests(1, 2, 1, how, false);  // the first write, before anything is taken out
            garage("patriot3"); pick(nameOf("banshee")); h.frames(1500);
            CHK(h.entries() == before && said("keeps the old name"), "the data never taken (%d): nothing taken out: %s", how, h.entries().c_str());
            h.requests(1, 1, 1, how, false);
            garage("patriot3"); pick(nameOf("banshee")); h.frames(1500);
            CHK(h.entries() == before && said("keeps the old name"), "never taken out (%d): %s", how, h.entries().c_str());
            h.requests(1, 0, 1, how, false);
            garage("patriot3"); pick(nameOf("banshee")); h.frames(1500);
            CHK(said("don't save"), "gone and can't be put back (%d): %s", how, last().c_str());
        }
        // No entry of that model in the game
        h.requests(1, 0, 0, 0, false); h.noItem("patriot3", true);
        garage("patriot3"); pick(nameOf("banshee")); h.frames(200);
        CHK(h.entries() == before && said("has no name for it"), "a model without an entry: %s", last().c_str());
        h.noItem("patriot3", false);
        // One replaced on beta 9: its entry put right
        CHK(vgarage::phoneModel(banshee, 0, 0) == util::modelKey("patriot3"), "replaced as on beta 9");
        tap(0x2000); h.frames(400);
        CHK(h.select(nameOf("patriot3")), "in the list by its real name"); tap(0x1000); h.frames(10);
        CHK(h.select("Correct Its Name"), "Correct Its Name"); tap(0x1000); h.frames(200);
        CHK(h.entries() == after && h.stored(0xAAAA0002u, "patriot3", false), "put right: %s", h.entries().c_str());
        CHK(said("calls it"), "said: %s", last().c_str());
        CHK(vgarage::phoneModel(banshee, 0, 0) == banshee, "and forgotten");
        // The next free spot
        auto add = [&](const char* mine) { garage(mine); CHK(h.select("Add to the Next Free Spot"), "Add to the Next Free Spot"); tap(0x1000); h.frames(700); };
        add("patriot3");
        CHK(h.entries() == "tempesta:AAAA0001 banshee:AAAA0002 stockade:00000000 patriot3:BBBB0001" && h.stored(0xBBBB0001u, "patriot3", false), "added: %s", h.entries().c_str());
        CHK(said("spot 5"), "said: %s", last().c_str());
        h.select("Add to the Next Free Spot"); tap(0x1000); h.frames(300);
        CHK(said("full") && h.records() == 3, "every spot taken: %s", last().c_str());
        // A property's second garage isn't one the game looks in (the crash of 29 Dec); another property's is
        garage("patriot3"); h.twin(false);
        CHK(h.select("Add to the Next Free Spot"), "Add, with two garages of one property"); tap(0x1000); h.frames(700);
        CHK(h.inTwin() == 0 && h.entries() == "tempesta:AAAA0001 banshee:AAAA0002 stockade:00000000 patriot3:BBBB0001", "put in the one in use: %s, %d in the other", h.entries().c_str(), h.inTwin());
        h.select("Add to the Next Free Spot"); tap(0x1000); h.frames(700);
        CHK(h.inTwin() == 0 && h.records() == 3 && said("the game can use"), "that one full: nothing added: %s", last().c_str());
        garage("patriot3"); h.twin(true);
        h.select("Add to the Next Free Spot"); tap(0x1000); h.frames(700);
        CHK(h.records() == 3, "another property's garage is still used");
        // One that's out: listed; its spot left alone while there's another; replaced as an entry of its own, the car near you removed
        const std::string thrax = nameOf("thrax") + " (outside)", added = "tempesta:AAAA0001 banshee:AAAA0002 stockade:00000000 patriot3:BBBB0001";
        auto outside = [&](int spot, float away) { garage("patriot3"); h.out("thrax", 0xAAAA0009u, spot, away); h.select("Read Again"); tap(0x1000); h.frames(20); };
        auto again = [&] { h.select("Read Again"); tap(0x1000); h.frames(20); };
        auto swap = [&] { CHK(h.select(thrax), "the one outside is in the list"); tap(0x1000); h.frames(10); CHK(h.select("Replace It"), "Replace It"); tap(0x1000); h.frames(900); };
        outside(4, 30.f);
        CHK(said("3 vehicles in your garages, 1 outside"), "counted: %s", last().c_str());
        h.select("Add to the Next Free Spot"); tap(0x1000); h.frames(700);
        CHK(h.entries() == added && h.outThere().first, "its spot is taken only as the last one: %s", h.entries().c_str());
        outside(4, 30.f); h.twin(true);
        h.select("Add to the Next Free Spot"); tap(0x1000); h.frames(700);
        CHK(h.inTwin() == 1 && h.entries() == before, "another garage first: %s, %d there", h.entries().c_str(), h.inTwin());
        outside(4, 30.f); h.twin(true); swap();
        CHK(h.entries() == added && h.inTwin() == 0 && said("took the place of"), "replaced, in its own spot: %s: %s", h.entries().c_str(), last().c_str());
        CHK(!h.outThere().first && h.outThere().second, "the car near you is gone, the other one of its model stays");
        tap(0x2000); h.frames(400); again();
        CHK(said("4 vehicles in your garages, 0 outside"), "and its entry: %s", last().c_str());
        outside(4, 400.f); swap();
        CHK(h.entries() == added && h.outThere().first, "far away: replaced, the car left alone");
        outside(2, -1.f); swap();  // its spot has another by now
        CHK(h.entries() == added, "not there, its spot taken: the next free one: %s", h.entries().c_str());
        outside(4, 30.f); h.isOut(true); swap(); h.isOut(false);
        CHK(h.entries() == before && said("yours already"), "in that very car: %s", last().c_str());
        for (int how = 0; how <= 2; ++how) {
            h.requests(1, 1, 1, how, false);
            outside(4, 30.f); swap();
            CHK(h.entries() == added && h.outThere().first && said("you have both"), "the old one not taken out (%d): %s", how, last().c_str());
            h.requests(1, 0, 1, how, false);
            outside(4, 30.f); swap(); h.frames(600);
            CHK(h.entries() == before && h.outThere().first && said("nothing was added"), "the new one not taken (%d): the old one stays: %s", how, last().c_str());
        }
        h.requests(1, 0, 0, 0, false);
        for (int k : {0, 2})
            for (int how = 0; how <= 2; ++how) {
                h.requests(1, k, 1, how, false);
                add("patriot3"); h.frames(1000);
                CHK(h.entries() == before && h.records() == 2 && said("nothing was added"), "not taken (%s, %d): %s, %d records", kind[k], how, h.entries().c_str(), h.records());
            }
        h.requests(0, 0, 0, 0, false);
        add("patriot3");
        CHK(h.entries() == before && h.records() == 2, "requests not found: nothing done");
        h.requests(1, 0, 0, 0, false); h.registered(true); add("patriot3"); h.registered(false);
        CHK(h.entries() == before && said("registered already"), "a registered one isn't added");
    }
    garage("patriot3");
    pick(nameOf("stockade"));
    CHK(h.stored(0xAAAA0001u, "tempesta", true) && h.stored(0xAAAA0002u, "banshee", false), "no record found: nothing changed");
    CHK(!h.notes->empty() && h.notes->back().find("can't be found") != std::string::npos, "and it says so");
    garage("patriot3"); h.registered(true);
    pick(nameOf("tempesta"));
    CHK(h.stored(0xAAAA0001u, "tempesta", true), "a registered car isn't put in twice");
    h.registered(false);
    std::string boat;
    for (const models::Model& m : models::list(models::VEHICLES)) if (boat.empty() && m.category == "Boats") boat = m.name;
    garage(boat.c_str());
    pick(nameOf("tempesta"));
    CHK(h.stored(0xAAAA0001u, "tempesta", true), "a boat isn't put in a garage");
    // Beside Make It My Personal Vehicle: never both at once, nor the same car registered by both
    garage("patriot3");
    auto mine = [&] { ui::close(); h.frames(10); ui::open(); h.frames(10); ui::push(shop); h.frames(60); h.notes->clear(); const bool there = h.select("Make It My Personal Vehicle"); tap(0x1000); h.frames(20); return there && !h.notes->empty() ? h.notes->back() : std::string(); };
    CHK(mine().find("unsupported game build") != std::string::npos, "personal vehicle: asked of the game for a car of nobody's");
    personalVehicle::g_simRunning = true;
    garage("patriot3"); h.notes->clear(); pick(nameOf("tempesta"));
    CHK(h.stored(0xAAAA0001u, "tempesta", true), "nothing is replaced while a personal vehicle is being registered");
    personalVehicle::g_simRunning = false;
    garage("patriot3"); pick(nameOf("tempesta"));
    CHK(h.stored(0xAAAA0001u, "patriot3", true), "then it is");
    CHK(mine().find("in your garage already") != std::string::npos, "and isn't registered a second time as the personal vehicle");
    // An empty garage: said so, with what to do; and the log button changes nothing
    ui::close(); h.frames(10); h.garage({}, true); h.car("patriot3"); h.frames(400);
    ui::open(); h.frames(10); ui::push(shop); h.frames(60);
    h.select("Replace a Garage Vehicle"); tap(0x1000); h.frames(10);
    CHK(h.select("Add to the Next Free Spot"), "an empty garage can be added to"); tap(0x1000); h.frames(300);
    CHK(h.records() == 0 && !h.notes->empty() && h.notes->back().find("Put any car in a garage") != std::string::npos, "with no car to go by, it says what to do (%d): %s", h.records(), h.notes->back().c_str());
    CHK(h.select("Read Again"), "Read Again, empty"); tap(0x1000); h.frames(20);
    CHK(!h.notes->empty() && h.notes->back().find("Looked again: Your garages are empty") != std::string::npos, "it says they're empty: %s", h.notes->back().c_str());
    garage("patriot3");
    h.garage({{"tempesta", 0xAAAA0001u}, {"stockade", 0u}}, true);  // one gone while the page is open
    CHK(h.select("Read Again"), "Read Again"); tap(0x1000); h.frames(20);
    CHK(!h.notes->empty() && h.notes->back().find("Looked again: 2 vehicles in your garages, 0 outside") != std::string::npos, "it says what it found: %s", h.notes->back().c_str());
    CHK(!h.select(nameOf("banshee")) && h.select(nameOf("tempesta")), "and the list is the new one");
    garage("patriot3");
    CHK(h.select("Write Garage Details to the Log"), "the log button");
    tap(0x1000); h.frames(20);
    CHK(h.stored(0xAAAA0001u, "tempesta", true) && h.stored(0xAAAA0002u, "banshee", false), "it changes nothing");
    ui::close(); h.frames(30);
#undef CHK
    return true;
}

// Heal & Restore Vitals gives a meal's three buffs, once each, and they end.
static bool buffCheck(featsim::Harness& h) {
#define CHK(c, ...) h.check(bool(c), util::fmt(__VA_ARGS__))
    const char* const kBuffs[] = {"_0xB47AFE1F79A7F3AB", "_0x5C7300FDB87C96D6", "_0x21568C7116B0B85B"};
    auto calls = [&](uint32_t on) { std::string s; for (const char* b : kBuffs) s += util::fmt("%d ", h.count(b, on)); return s; };
    int page = -1;
    for (int id = 0; id < ui::menuCount(); ++id) for (const ui::Item& it : ui::get(id).items) if (it.label == "Heal & Restore Vitals" && page < 0) page = id;
    ui::open(); h.frames(10); ui::push(page); h.frames(5);
    CHK(h.select("Heal & Restore Vitals"), "the row");
    CHK(calls(1) == "0 0 0 ", "nothing before (%s)", calls(1).c_str());
    h.pad(0x1000); h.frames(2); h.pad(0); h.frames(10);
    CHK(calls(1) == "1 1 1 ", "health, stamina and Focus on (%s)", calls(1).c_str());
    CHK(std::any_of(h.notes->begin(), h.notes->end(), [](const std::string& s) { return s.find("food buffs for 24 game hours") != std::string::npos; }), "and it says so");
    ui::close(); h.frames(120);
    h.clock(23 * 3600); h.frames(120);
    CHK(calls(0) == "0 0 0 ", "still on after 23 game hours (%s)", calls(0).c_str());
    h.clock(-6 * 3600); h.frames(120);
    CHK(calls(0) == "0 0 0 ", "the clock put back: still on (%s)", calls(0).c_str());
    h.clock(2 * 3600); h.frames(120);
    CHK(calls(0) == "1 1 1 ", "off after 24 (%s)", calls(0).c_str());
#undef CHK
    return true;
}

// The Ped Spawner's preview: the row you're on, along with you, never in the way and gone with the menu.
static bool pedCheck(featsim::Harness& h) {
#define CHK(c, ...) h.check(bool(c), util::fmt(__VA_ARGS__))
    auto tap = [&](int b) { h.pad(b); h.frames(2); h.pad(0); h.frames(1); };
    for (const char* m : {"cra_frog_bullamerican_m_00","cra_frog_bullcssmmghh_m_00","cra_frog_leopardsouthern_m_00","cra_frog_pig_m_00","cra_frog_treegreenamerican_m_00","cra_toad_cane_m_00","cra_toad_southern_m_00","crb_anhinga_anhinga_m_00"}) {
        h.animal(m);
        for (const models::Model& o : models::list(models::PEDS)) if (o.name == m) const_cast<models::Model&>(o).state = 1;
    }
    h.frames(20);
    const std::vector<uint64_t> was = h.people();
    auto ghosts = [&] { std::vector<uint64_t> v; for (uint64_t id : h.people()) if (std::find(was.begin(), was.end(), id) == was.end()) v.push_back(id); return v; };
    ui::open(); h.frames(10);
    ui::push(peds::spawnerMenu()); h.frames(10);
    CHK(h.select("Preview"), "its switch");
    CHK(h.select("Animals"), "the animals' page");
    tap(0x1000); h.frames(10);
    CHK(h.select("All Animals"), "all of them");
    tap(0x1000); h.frames(10);
    for (int i = 0; i < 3; ++i) { tap(2); h.frames(3); }
    h.frames(60);
    auto g = ghosts();
    CHK(g.size() == 1 && h.seen(g[0]), "one preview of the row you're on (%zu)", g.size());
    if (g.empty()) return true;
    float me[3], at[3];
    auto away = [&](uint64_t id) { h.where(0, me), h.where(id, at); return std::hypot(at[0] - me[0], at[1] - me[1]); };
    const float d = away(g[0]);
    CHK(d > 1.5f && d < 8.f && std::fabs(at[2] - me[2]) < 2.f, "in front of you (%.1f m, %.1f up)", d, at[2] - me[2]);
    bool listed = false;
    for (const Ped& p : game::nearbyPeds(60.f, 64)) listed = listed || p == peds::previewPed();
    CHK(!listed, "not one of the people around you (the NPC Inspector, aim assist)");
    const uint64_t first = g[0];
    int n = 2;
    h.pad(2); h.frames(2); h.pad(0);
    for (; n < 200; ++n) { h.frames(1); g = ghosts(); if (g.size() == 1 && g[0] != first && h.seen(g[0])) break; }
    CHK(n <= 24, "the next row's is there %d frames after the press", n);
    const uint64_t mine = g.empty() ? 0 : g[0];
    float x = me[0], y = me[1];
    int kept = 0;
    for (int i = 0; i < 120; ++i) { h.drive(x, y += 0.1f, 6.f); h.frames(1); g = ghosts(); kept += g.size() == 1 && g[0] == mine && away(mine) < d + 3.f; }
    CHK(kept == 120, "the same one keeps up while you run (%d of 120 frames)", kept);
    tap(0x1000); h.frames(120);
    g = ghosts();
    CHK(g.size() == 1 && g[0] != mine, "spawned: the real one alone (%zu)", g.size());
    tap(2); h.frames(60);
    CHK(ghosts().size() == 2, "the next row has its preview again (%zu with the real one)", ghosts().size());
    ui::close(); h.frames(120);
    CHK(ghosts().size() == 1, "gone with the menu, the real one stays (%zu)", ghosts().size());
#undef CHK
    return true;
}

// The game's own picture file (KEROSENE_SIM_TTPF), or without it a pictures folder.
static bool gamePictures() { const char* s = getenv("KEROSENE_SIM_TTPF"); return s && *s && util::fileExists(util::toWide(s)); }
static bool havePictures() { return gamePictures() || GetFileAttributesW((util::dataDir() + L"pictures").c_str()) != INVALID_FILE_ATTRIBUTES; }

// The Spawner's preview: soon there, further out for a big one, along with you while you drive; and the pictures.
static bool followCheck(featsim::Harness& h) {
#define CHK(c, ...) h.check(bool(c), util::fmt(__VA_ARGS__))
    auto tap = [&](int b) { h.pad(b); h.frames(2); h.pad(0); h.frames(1); };
    for (const char* m : {"emerus", "furia", "tempesta", "thrax", "vitello", "zorrusso"}) h.size(m, 1.f, 2.4f);
    h.size("furia", 30.f, 36.f);  // (a jumbo's size)
    h.vehicle(false); h.frames(10); h.car("lowline"); h.frames(20);
    const auto was = h.others();
    auto ghosts = [&] { std::vector<uint64_t> v; for (const auto& [id, p] : h.others()) if (!was.count(id) && h.seen(id)) v.push_back(id); return v; };
    int spawner = -1;
    for (int id = 0; id < ui::menuCount(); ++id) for (const ui::Item& it : ui::get(id).items) if (it.label == "Vehicle Pictures" && it.type != ui::Type::Info) spawner = id;
    ui::open(); h.frames(10);
    if (spawner < 0) for (int id = 0; id < ui::menuCount() && spawner < 0; ++id) if (ui::get(id).title == "Vehicle Spawner" || ui::get(id).title == "Spawner") spawner = id;
    CHK(spawner >= 0, "the Spawner's page");
    if (spawner < 0) return true;
    ui::push(spawner); h.frames(10);
    CHK(h.select("Police & Emergency"), "police and emergency in one category");
    CHK(h.select("Military"), "the military's own");
    CHK(h.select("Not in the List"), "a vehicle only the running game knows has a place too");
    {
        int odd = 0;
        for (const auto& c : models::categories(models::VEHICLES)) if (c.name == "Not in the List") odd = int(c.items.size());
        CHK(odd == 1, "that one only: not a listed one, nor what's no vehicle (%d)", odd);
        const models::Model* apc = models::find(models::VEHICLES, util::modelKey("apc")), *dinghy = models::find(models::VEHICLES, util::modelKey("dinghy"));
        CHK(apc && apc->category == "Military" && dinghy && dinghy->category == "Boats", "a model is known by its plain row, not its police version's");
    }
    CHK(h.select("Super"), "its Super category");
    tap(0x1000); h.frames(10);
    CHK(h.select("Emerus"), "a vehicle in it");
    h.frames(120);
    auto g = ghosts();
    CHK(g.size() == 1, "one preview (%zu)", g.size());
    float me[3], at[3];
    auto away = [&](uint64_t id) { h.where(0, me), h.where(id, at); return std::hypot(at[0] - me[0], at[1] - me[1]); };
    const float small = g.empty() ? 0.f : away(g[0]);
    CHK(small > 4.f && small < 12.f, "a car's stands near you (%.1f m)", small);
    // the picture beside the menu, if there are pictures here
    if (havePictures()) {
        const char* from = gamePictures() ? "mem:512x256" : "pictures";
        bool shown = false;
        for (int i = 0; i < 100 && !shown; ++i) {  // (read on a thread of its own)
            h.frames(1), std::this_thread::sleep_for(std::chrono::milliseconds(5));
            h.shot("card");
            std::ifstream in(h.root + "/card.txt");
            for (std::string s; std::getline(in, s);) shown = shown || (s[0] == 'I' && s.find(from) != std::string::npos);
        }
        CHK(shown, "its picture beside the menu, from the %s", gamePictures() ? "game's own file" : "pictures folder");
    }
    // where its card is: the top right corner; the left one with the menu on the right; beside the menu when it's in both ways
    {
        const auto& c = ui::g_simCard;
        const float ux = ui::settings.x, uy = ui::settings.y;
        h.frames(30);
        CHK(c[0] + c[2] > 0.97f && c[0] + c[2] < 1.f && c[1] > 0.f && c[1] < 0.05f && c[3] > 0.05f, "its card is in the top right corner (%.3f %.3f %.3f %.3f)", c[0], c[1], c[2], c[3]);
        CHK(c[0] > ui::settings.x + ui::settings.width, "clear of the menu");
        if (getenv("KEROSENE_SHOTS")) h.shot("card_corner");
        ui::settings.x = 0.98f - ui::settings.width, h.frames(30);
        CHK(c[0] > 0.f && c[0] < 0.03f && c[1] < 0.05f, "the menu on the right: the top left (%.3f %.3f)", c[0], c[1]);
        ui::settings.x = ux, ui::settings.y = uy, h.frames(30);
    }
    // where the camera looks
    {
        const float dist = small;
        auto look = [&](float yaw, float pitch) { h.look(yaw, pitch); h.frames(60); if (!g.empty()) away(g[0]); };
        look(0.f, -8.f);
        const float low = at[2];
        CHK(std::fabs(at[0] - me[0]) < 0.3f && at[1] - me[1] > 3.f, "looking north it's north of you (%.1f, %.1f)", at[0] - me[0], at[1] - me[1]);
        look(90.f, -8.f);
        CHK(at[0] - me[0] < -3.f && std::fabs(at[1] - me[1]) < 0.3f, "looking left it's to the left (%.1f, %.1f)", at[0] - me[0], at[1] - me[1]);
        look(-90.f, -8.f);
        CHK(at[0] - me[0] > 3.f && std::fabs(at[1] - me[1]) < 0.3f, "looking right it's to the right (%.1f, %.1f)", at[0] - me[0], at[1] - me[1]);
        look(0.f, 35.f);
        const float over = std::sqrt(std::pow(at[0] - me[0], 2.f) + std::pow(at[1] - me[1], 2.f) + std::pow(at[2] - me[2], 2.f));
        CHK(at[2] > low + 2.f && over > dist - 1.f && over < dist + 5.f, "looking up it's up there (%.1f higher, %.1f m from you)", at[2] - low, over);
        look(0.f, -50.f);
        CHK(std::fabs(at[2] - low) < 0.3f && away(g.empty() ? 0 : g[0]) > dist - 1.f, "looking down it's on the ground, not in it, and not in your car (%.2f, %.1f m)", at[2] - low, away(g.empty() ? 0 : g[0]));
        CHK(h.select("Emerus"), "back on its row");
        look(0.f, 0.f);
    }
    const uint64_t first = g.empty() ? 0 : g[0];
    int frames = 0;
    h.pad(2); h.frames(2); h.pad(0);
    for (frames = 2; frames < 200; ++frames) { h.frames(1); g = ghosts(); if (g.size() == 1 && g[0] != first) break; }
    CHK(frames <= 24, "the next row's is there %d frames after the press", frames);
    const float big = g.empty() ? 0.f : away(g[0]), reach = std::hypot(30.f, 36.f);
    CHK(big > reach + 15.f && big < reach + 45.f, "a jumbo's stands well clear of you (%.1f m, %.1f from its middle to a corner)", big, reach);
    h.pad(1); h.frames(2); h.pad(0); h.frames(60);
    g = ghosts();
    const uint64_t mine = g.empty() ? 0 : g[0];
    h.where(0, me);
    float x = me[0], y = me[1], least = 1e9f, most = 0.f;
    int kept = 0;
    for (int i = 0; i < 180; ++i) {
        h.drive(x, y += 0.5f, 30.f); h.frames(1);
        g = ghosts();
        kept += g.size() == 1 && g[0] == mine;
        if (!g.empty()) { const float d = away(g[0]); least = std::min(least, d), most = std::max(most, d); }
    }
    CHK(kept == 180, "the same one all along while you drive (%d of 180 frames)", kept);
    CHK(least > small - 2.f && most < small + 8.f, "it keeps up with you (%.1f to %.1f m)", least, most);
    CHK(at[1] - me[1] > 3.f && std::fabs(at[0] - me[0]) < 0.5f, "straight ahead of you, never to the side (%.1f ahead, %.1f right)", at[1] - me[1], at[0] - me[0]);
    h.drive(x, y, 0.f); h.frames(90); away(mine);
    CHK(std::fabs(at[0] - me[0]) < 0.5f, "straight ahead again once you stop (%.1f right)", at[0] - me[0]);
    // a train: the game refuses one off its rails, and crashed when it was asked again at once (PC beta 7)
    {
        h.size("quadtrailer", 1.f, 2.4f);
        tap(0x2000); h.frames(10);
        CHK(h.select("Trailers & Trains"), "the trains' category");
        tap(0x1000); h.frames(10);
        CHK(h.select("Freight Train"), "a freight train's row");
        const size_t before = h.others().size();
        h.frames(200);
        CHK(ghosts().empty() && h.others().size() <= before, "a train is never made for a preview");
        CHK(h.select("Quad Trailer"), "a trailer's row");
        h.frames(120);
        CHK(ghosts().size() == 1, "a trailer has its preview (%zu)", ghosts().size());
    }
    ui::close(); h.frames(120);
    CHK(ghosts().empty() && h.others().size() == was.size(), "gone with the menu");
    if (havePictures()) {
        std::string card;
        for (int i = 0; i < 100 && card.empty(); ++i) card = h.phoneCard(0xc5dfeb180225a12aull), h.frames(1), std::this_thread::sleep_for(std::chrono::milliseconds(5));
        CHK(card.find(gamePictures() ? "mem:512x256" : "vehicles") != std::string::npos, "the ScooterBros card has the vehicle's picture (%s)", card.c_str());
        ui::settings.scooterPreview = false;
        CHK(h.phoneCard(0xc5dfeb180225a12aull).empty(), "and none with its switch off");
        ui::settings.scooterPreview = true;
    }
#undef CHK
    return true;
}

// Text that doesn't fit its row: a value uses the room a short name leaves, and on the selected row the rest slides past.
static bool slideCheck(featsim::Harness& h) {
#define CHK(c, ...) h.check(bool(c), util::fmt(__VA_ARGS__))
    struct T { float x, y; int align; std::string s; };
    auto texts = [&] {
        h.shot("slide");
        std::vector<T> out;
        std::ifstream in(h.root + "/slide.txt");
        for (std::string l; std::getline(in, l);) {
            T t; float size; unsigned col; int at = 0;
            if (sscanf(l.c_str(), "T %f %f %f %x %d %n", &t.x, &t.y, &size, &col, &t.align, &at) >= 5) t.s = l.substr(size_t(at)), out.push_back(t);
        }
        return out;
    };
    static int choice = 0;
    const int id = ui::create("Slide Test");
    const std::string weather = "Heavy Clouds Autumn -> Light Rain Autumn", longer = "Heavy Clouds Autumn, then Light Rain Autumn, then Thunderstorm and Fog by the Coast until Midnight";
    ui::get(id).info("Weather", "", [=] { return weather; }).info("Weather Later", "", [=] { return longer; })
        .action("A row whose name is much too long for the menu however wide it is made, up to its last word", "", [] {})
        .list("Choice", &choice, {"Short", "An option with far more words than its box has room for"}, "");
    ui::open(); h.frames(5); ui::push(id); h.frames(20);
    const float left = ui::settings.x, right = left + ui::settings.width;
    auto has = [&](const std::vector<T>& v, const std::string& s) { for (const T& t : v) if (t.s == s) return true; return false; };
    CHK(has(texts(), weather), "a value a little long for a list's box is there whole, beside a short name");
    auto run = [&](const std::string& whole, const char* what) {
        const std::string first = whole.substr(0, 6), last = whole.substr(whole.size() - 6);
        bool begin = false, end = false, again = false, inside = true, cut = true;
        size_t distinct = 0, frames = 0;
        std::string before;
        float px = -1;
        for (int i = 0; i < 1500; ++i) {
            for (const T& t : texts()) {
                std::string s = t.s;
                const bool dots = s.size() > 3 && s.substr(s.size() - 3) == "...";
                if (dots) s.resize(s.size() - 3);
                if (s.size() < 6 || whole.find(s) == std::string::npos) continue;
                const float w = ui::textWidth(t.s, what[0] == 'v' ? ui::panelLook().textSmall : ui::panelLook().textRow);
                const float x0 = t.align == 0 ? t.x : t.align == 1 ? t.x - w / 2 : t.x - w;
                inside = inside && x0 > left && x0 + w < right;
                if (s.rfind(first, 0) == 0) { if (end) again = true; begin = true; }
                if (s.size() >= 6 && s.substr(s.size() - 6) == last) end = true;
                cut = cut && s != whole;
                ++frames;
                if (t.s != before || t.x != px) ++distinct;
                before = t.s, px = t.x;
                break;
            }
        }
        CHK(begin && end && again && cut, "%s: from its start to its end, and over again (%d %d %d %d)", what, begin, end, again, cut);
        CHK(inside, "%s: never outside the menu", what);
        CHK(frames == 1500 && distinct > 30 && distinct < 520, "%s: 20 steps a second at most (%zu in %zu frames)", what, distinct, frames);
    };
    h.frames(900);  // (the notice at the start is gone)
    const auto still = texts();
    h.frames(300);
    const auto later = texts();
    CHK(still.size() == later.size() && has(later, weather), "nothing moves on a row that fits, nor on the rows you aren't on");
    bool same = still.size() == later.size();
    for (size_t i = 0; same && i < still.size(); ++i) same = still[i].s == later[i].s && still[i].x == later[i].x;
    CHK(same, "the rest of the menu stays still");
    ui::select(1); run(longer, "value");
    ui::select(2); run(ui::get(id).items[2].label, "name");
    choice = 1; ui::select(3); run("An option with far more words than its box has room for", "choice");
#undef CHK
    return true;
}

// Main Menu > Switched On: what's on and wasn't from the start, working there.
static bool switchedCheck(featsim::Harness& h) {
#define CHK(c, ...) h.check(bool(c), util::fmt(__VA_ARGS__))
    auto tap = [&](int b) { h.pad(b); h.frames(2); h.pad(0); h.frames(1); };
    h.frames(400);
    ui::open(); h.frames(10);
    auto rows = [&] { std::string s; for (const ui::Item& it : ui::get(ui::currentMenu()).items) s += it.key + (it.b ? *it.b ? "=on; " : "=off; " : "; "); return s; };
    auto enter = [&](const char* r) { const bool ok = h.select(r); tap(0x1000); h.frames(20); return ok; };
    CHK(ui::get(0).items.back().key == "Switched On", "at the bottom of the Main Menu");
    CHK(enter("Switched On") && rows() == "Nothing is switched on; ", "nothing on: it says so (%s)", rows().c_str());
    tap(0x2000); h.frames(5);
    CHK(enter("Player") && enter("God Mode"), "God Mode on");
    tap(0x2000); h.frames(5);
    CHK(enter("World") && enter("Freeze Traffic & Peds"), "Freeze Traffic on, which isn't remembered");
    tap(0x2000); h.frames(5);
    CHK(enter("Switched On"), "the list again");
    const std::string on = rows();
    CHK(on == "God Mode=on; Freeze Traffic & Peds=on; ", "both, and nothing else (%s)", on.c_str());
    CHK(enter("God Mode") && rows() == "God Mode=off; Freeze Traffic & Peds=on; ", "switched off there, its row stays (%s)", rows().c_str());
    bool real = true;
    for (int id = 0; id < ui::menuCount(); ++id) if (!ui::get(id).copies) for (const ui::Item& it : ui::get(id).items) if (it.key == "God Mode" && it.b) real = *it.b;
    CHK(!real, "the real God Mode is off");
    remember::forget();
    tap(0x2000); h.frames(5);
    CHK(enter("Switched On") && rows() == "Freeze Traffic & Peds=on; ", "back in: only what's still on (%s)", rows().c_str());
    ui::close(); h.frames(20);
#undef CHK
    return true;
}

// Placement: beside you, on the closest road, at the preview (Spawn Inside off).
static bool placeCheck(featsim::Harness& h) {
#define CHK(c, ...) h.check(bool(c), util::fmt(__VA_ARGS__))
    auto tap = [&](int b) { h.pad(b); h.frames(2); h.pad(0); h.frames(1); };
    for (const char* m : {"emerus", "furia", "dinghy"}) h.size(m, 1.f, 2.4f);
    h.vehicle(false); h.frames(10); h.car("lowline"); h.drive(1800.f, -5015.f, 0.f); h.look(0.f, -8.f); h.frames(20);
    const auto was = h.others();
    auto find = [&](bool ghost) { std::vector<uint64_t> v; for (const auto& [id, p] : h.others()) if (!was.count(id) && bool(h.seen(id)) == ghost) v.push_back(id); return v; };
    int spawner = -1;
    for (int id = 0; id < ui::menuCount(); ++id) for (const ui::Item& it : ui::get(id).items) if (it.label == "Placement") spawner = id;
    ui::open(); h.frames(10);
    if (spawner < 0) for (int id = 0; id < ui::menuCount() && spawner < 0; ++id) if (ui::get(id).title == "Vehicle Spawner") spawner = id;
    ui::push(spawner); h.frames(10);
    CHK(h.select("Spawn Inside"), "Spawn Inside"); tap(0x1000);
    float me[3], g[3], at[3];
    auto page = [&](const char* cat, const char* row) { const bool ok = h.select(cat); tap(0x1000); h.frames(10); const bool ok2 = ok && h.select(row); h.frames(150); return ok2; };
    auto spawnIt = [&] { tap(0x1000); h.frames(200); const auto v = find(false); return v.size() == 1 && h.where(v[0], at); };
    auto back = [&] { tap(0x2000); h.frames(10); };

    CHK(h.select("Placement"), "Placement"); tap(8); tap(8); h.frames(5);
    CHK(page("Super", "Emerus"), "a row with a preview");
    h.look(60.f, 25.f); h.frames(90);  // to the left, and up
    auto gh = find(true);
    CHK(gh.size() == 1 && h.where(gh[0], g), "its preview");
    h.where(0, me);
    CHK(spawnIt(), "At the Preview: one is made");
    CHK(std::hypot(at[0] - g[0], at[1] - g[1]) < 0.5f && at[2] < g[2] - 1.f, "where the preview was (%.2f m off), on the ground (%.1f lower)", std::hypot(at[0] - g[0], at[1] - g[1]), g[2] - at[2]);
    CHK(at[0] < me[0] - 3.f, "so to the left, where the camera looks (%.1f)", at[0] - me[0]);
    CHK(h.select("Furia"), "another row"); h.frames(120);
    h.look(-90.f, -8.f); h.frames(90); gh = find(true);
    CHK(gh.size() == 1 && h.where(gh[0], g) && spawnIt() && std::hypot(at[0] - g[0], at[1] - g[1]) < 0.5f, "and again on the right");
    {   // something in the way
        h.select("Emerus"); h.frames(120); gh = find(true);
        const bool had = gh.size() == 1 && h.where(gh[0], g);
        h.parked(g[0], g[1]); h.frames(5);
        const size_t n0 = h.notes->size();
        tap(0x1000); h.frames(200);
        bool said = false; for (size_t i = n0; i < h.notes->size(); ++i) said = said || (*h.notes)[i].find("in the way there") != std::string::npos;
        bool on = false; int made = 0;
        for (uint64_t id : find(false)) { h.where(id, at); const float d = std::hypot(at[0] - g[0], at[1] - g[1]); if (d < 0.1f) continue; ++made; on = on || d < 2.f; }
        CHK(had && said && made == 1 && !on, "with a vehicle there it goes beside you and says so (%d made, said %d)", made, said);
        h.parked(5000.f, 5000.f);
    }
    back();
    CHK(h.select("Placement"), "Placement again"); tap(4); h.frames(5);
    auto was2 = h.others();
    auto newest = [&] { h.frames(200); int n = 0; for (const auto& [id, p] : h.others()) if (!was2.count(id) && !h.seen(id)) { ++n; h.where(id, at); } return n; };
    CHK(page("Super", "Furia"), "a car's row"); was2 = h.others(); tap(0x1000);
    CHK(newest() == 1 && std::fabs(at[1] + 5040.f) < 3.f, "On the Road: on the road, with Experimental Options off (y %.1f)", at[1]);
    back();
    CHK(page("Boats", "Como"), "a boat's row (%s)", h.selected().c_str());
    was2 = h.others(); tap(0x1000);
    h.where(0, me);
    const int boats = newest();
    CHK(boats == 1 && std::hypot(at[0] - me[0], at[1] - me[1]) < 8.f && std::fabs(at[1] + 5040.f) > 5.f, "a boat goes beside you (%d, %.1f m)", boats, std::hypot(at[0] - me[0], at[1] - me[1]));
    ui::close(); h.frames(30);
#undef CHK
    return true;
}

// What the menu costs a frame: calls into the game, and time on this machine. No action of the game's is switched off twice.
static bool costCheck(featsim::Harness& h) {
    auto measure = [&](const char* where) {
        h.frames(120);
        std::map<std::string, int> before, after;
        h.callCounts(before);
        const auto t0 = std::chrono::steady_clock::now();
        h.frames(200);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 200;
        h.callCounts(after);
        std::vector<std::pair<int, std::string>> top;
        int total = 0;
        for (const auto& kv : after) if (const int n = kv.second - before[kv.first]) top.push_back({n, kv.first}), total += n;
        std::sort(top.rbegin(), top.rend());
        std::string said;
        for (size_t i = 0; i < top.size() && i < 9; ++i) said += util::fmt(" %s %.1f", top[i].second.c_str(), top[i].first / 200.0);
        printf("COST %-28s %7.1f calls a frame, %.3f ms:%s\n", where, total / 200.0, ms, said.c_str());
        int redraws = 0;  // an idle picture that changes makes the overlay paint everything again
        std::string last;
        for (int i = 0; i < 40; ++i) {
            h.frames(1), h.shot("idle");
            std::string now;
            for (const std::string& l : util::readLines(util::dataDir() + L"..\\..\\idle.txt")) now += l + "\n";
            redraws += i && now != last, last = now;
        }
        printf("DRAW %-28s %zu bytes, changed on %d of 39 idle frames\n", where, last.size(), redraws);
        const int offs = after["DISABLE_CONTROL_ACTION"] - before["DISABLE_CONTROL_ACTION"];
        const size_t each = h.off().size();
        h.check(size_t(offs) == each * 200, util::fmt("%s: each action once a frame (%d for %zu)", where, offs / 200, each));
    };
    measure("closed");
    ui::open(); measure("Main Menu");
    std::vector<int> pages;
    for (int id = 0; id < ui::menuCount(); ++id)
        for (const char* t : {"Vehicle Spawner", "Vehicle", "Player", "Switched On", "Weapons", "Settings"}) if (ui::get(id).title == t) pages.push_back(id);
    h.car("rhino");
    for (int id = 0; id < ui::menuCount(); ++id) if (ui::get(id).title.rfind("Variants & Presets", 0) == 0) pages.push_back(id);
    for (int id : pages) {
        const std::string t = ui::get(id).title;
        ui::close(); h.frames(60); ui::open(); ui::push(id); measure(t.c_str());
    }
    ui::close(); h.frames(60);
    noclip::setActive(true); h.frames(30);
    std::map<std::string, int> a, b;
    h.callCounts(a); h.frames(60); h.callCounts(b);
    for (const char* n : {"SET_ENTITY_COORDS", "SET_ENTITY_HEADING"}) h.check(b[n] == a[n], util::fmt("hovering: no %s (%d)", n, b[n] - a[n]));
    h.check(b["FREEZE_ENTITY_POSITION"] - a["FREEZE_ENTITY_POSITION"] <= 6, util::fmt("still held, now and then (%d)", b["FREEZE_ENTITY_POSITION"] - a["FREEZE_ENTITY_POSITION"]));
    measure("Noclip");
    ui::open(); measure("Noclip and the menu");
    noclip::setActive(false);
    return true;
}

#define CHK(c, ...) h.check(bool(c), util::fmt(__VA_ARGS__))
static bool nearestCheck(featsim::Harness& h) {
    printf("== get in the nearest vehicle\n");
    auto noted = [&](const char* w) { return std::any_of(h.notes->begin(), h.notes->end(), [&](const std::string& s) { return s.find(w) != std::string::npos; }); };
    int page = -1;
    for (int id = 0; id < ui::menuCount(); ++id)
        for (const ui::Item& it : ui::get(id).items) if (it.label == "Get in Nearest Vehicle") page = id;
    CHK(page >= 0, "the row is there");
    auto press = [&] {
        h.notes->clear();
        ui::open(); h.frames(5); ui::push(page); h.frames(5);
        const bool there = h.select("Get in Nearest Vehicle");
        h.pad(0x1000); h.frames(2); h.pad(0); h.frames(60);
        ui::close(); h.frames(30);
        return there;
    };
    float me[3] = {}; h.car("banshee"); h.where(0, me); h.cleared();
    CHK(press() && !h.yours() && noted("No vehicle near you"), "nothing around: it says so");
    const uint64_t far = h.stands("rhino", me[0] + 30.f, me[1], false, 0), near = h.stands("banshee", me[0] + 6.f, me[1], false, 0);
    CHK(press() && h.yours() == near && noted("You're in: Banshee"), "the closest one, at the wheel");
    CHK(press() && h.yours() == far, "again, in it: the next closest");
    h.cleared();
    h.stands("banshee", me[0] + 6.f, me[1], true, 0);
    const uint64_t taxi = h.stands("rhino", me[0] + 12.f, me[1], true, 1);
    CHK(press() && h.yours() == taxi && noted("You're a passenger in"), "a full one is passed over; with a driver you're a passenger");
    h.cleared();
    h.stands("banshee", me[0] + 140.f, me[1], false, 0);
    CHK(press() && !h.yours(), "140 m away is too far");
    return true;
}
// What came from pull request #608: there, once each, and the workshop gives everything back.
static bool shopCheck(featsim::Harness& h) {
    printf("== standout vehicles, colors, workshop, test room\n");
    const auto page = [](const std::string& title) {
        for (int id = 0; id < ui::menuCount(); ++id) if (ui::get(id).title == title) return id;
        return -1;
    };
    const auto rows = [](int id, const std::string& label) {
        int n = 0;
        for (const ui::Item& it : ui::get(id).items) n += it.label == label;
        return n;
    };
    h.car("banshee"); h.frames(5);
    const int vehicle = page("Vehicle");
    CHK(vehicle >= 0, "the Vehicle page");
    ui::open(); h.frames(5); ui::push(vehicle); h.frames(5);
    std::map<std::string, int> seen;
    for (const ui::Item& it : ui::get(vehicle).items) if (++seen[it.label] == 2) CHK(false, "%s is there twice", it.label.c_str());
    for (const char* r : {"Mod Shop", "3D Vehicle Workshop", "Variants & Presets", "Make It My Personal Vehicle", "Replace a Garage Vehicle", "Get in Nearest Vehicle"})
        CHK(seen[r] == 1, "%s, once (%d)", r, seen[r]);
    const auto& top = ui::get(vehicle).items;
    CHK(top.size() > 1 && top[0].label == "Instant Repair" && top[1].label == "Get in Nearest Vehicle", "Instant Repair first, then Get in Nearest Vehicle");
    CHK(!seen["Test Room"] && page("Test Room") < 0, "no Test Room");
    CHK(!rows(page("Vehicle Modifications"), "Paint"), "no second paint page");
    int units = 0;
    for (int id = 0; id < ui::menuCount(); ++id) units += rows(id, "Speed Units");
    CHK(!units, "one switch for the units");
    int standouts = 0; std::set<std::string> ids;
    for (const models::Model& m : models::list(models::VEHICLES)) if (m.category == models::kStandout) ++standouts, ids.insert(m.setup);
    CHK(standouts == 286 && ids.size() == 286, "286 standout vehicles, each once (%d)", standouts);
    {  // Standout Vehicles: Class and the game's own Category, together
        const auto item = [&](const char* label) -> ui::Item* { for (ui::Item& it : ui::get(ui::currentMenu()).items) if (it.label == label) return &it; return nullptr; };
        const auto cars = [&] { std::vector<std::string> v; for (const ui::Item& it : ui::get(ui::currentMenu()).items) if (it.thing) v.push_back(it.label); return v; };
        const auto key = [&](int b) { h.pad(b); h.frames(2); h.pad(0); h.frames(3); };
        ui::push(page("Vehicle Spawner") >= 0 ? page("Vehicle Spawner") : page("Spawner")); h.frames(10);
        CHK(h.select("Standout Vehicles"), "the standout vehicles' category");
        key(0x1000); h.frames(10);
        const size_t all = cars().size();
        CHK(item("Class") && item("Category") && all == 286, "a class and a category row, over all of them (%zu)", all);
        CHK(item("Category") && item("Category")->opts.size() == 27, "All, the game's 25 and the ones in none (%zu)", item("Category") ? item("Category")->opts.size() : 0);
        h.select("Category"); key(8);  // right: the first one
        CHK(cars().size() == 19, "Ultra-Luxe: 19 (%zu)", cars().size());
        for (int i = 0; i < 5; ++i) key(8);
        CHK(cars().size() == 6 && item("Love Buggy Outlaw") && item("Mud Crasher Rancher"), "Mudder: 6 (%zu)", cars().size());
        const size_t classes = item("Class")->opts.size();
        CHK(classes > 1 && classes < 7, "only the classes these 6 are in (%zu)", classes);
        h.select("Class"); key(8);
        const size_t both = cars().size();
        CHK(both > 0 && both < 6, "a class within it (%zu)", both);
        h.select("Class"); key(4);
        h.select("Category"); for (int i = 0; i < 6; ++i) key(4);
        CHK(cars().size() == 286, "all of them again (%zu)", cars().size());
        key(4);
        CHK(cars().size() == 5 && item("Pete's Dodo"), "in none of them: 5 (%zu)", cars().size());
        ui::pop(); ui::pop(); h.frames(5);
    }
    const int shop = page("Mod Shop");
    ui::push(shop); h.frames(10);
    CHK(rows(shop, "Colors") == 1, "Colors in the Mod Shop, once (%d)", rows(shop, "Colors"));
    ui::pop(); h.frames(5);
    const int on = h.count("FREEZE_ENTITY_POSITION", 1), off = h.count("FREEZE_ENTITY_POSITION", 0);
    ui::push(page("3D Vehicle Workshop")); h.frames(90);
    CHK(showroom::active(), "the workshop is on");
    CHK(h.count("FREEZE_ENTITY_POSITION", 1) > on, "your vehicle is held still");
    for (int i = 0; i < 12; ++i) { h.pad(2); h.frames(3); h.pad(0); h.frames(20); }
    ui::close(); h.frames(60);
    CHK(!showroom::active() && h.count("FREEZE_ENTITY_POSITION", 0) > off, "closed: off, and your vehicle is let go");
    CHK(h.off().empty() && !h.blocked(), "and the game has its controls again");
    return true;
}
#undef CHK

// Flying Car: Noclip's controls, solid, no damage, and the speed kept when it's switched off.
#define CHK(cond, ...) h.check(cond, util::fmt(__VA_ARGS__))
static bool flyCheck(featsim::Harness& h) {
    printf("== Flying Car\n");
    float wall = 1e9f;  // y: solid from there on
    const auto fly = [&](int n) {  // the game's physics: it goes as fast as it was told to, up to the wall
        for (int i = 0; i < n; ++i) {
            h.frames(1);
            const std::vector<float> v = h.speed();
            float p[3] = {}; h.where(0, p);
            h.put(p[0] + v[0] / 60.f, std::min(wall, p[1] + v[1] / 60.f), p[2] + v[2] / 60.f);
        }
    };
    const auto len = [](const std::vector<float>& v) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); };
    const auto start = [&] { noclip::setSolid(true); fly(10); };
    h.look(0.f, 0.f);
    noclip::setSolid(true); h.frames(5);
    CHK(!noclip::active() && h.notes && !h.notes->empty() && h.notes->back().find("driver's seat") != std::string::npos, "on foot: it says to get in the driver's seat");
    h.car("banshee"); h.airborne(true); h.frames(5);
    start();
    CHK(noclip::active() && noclip::solid(), "in a car: on");
    CHK(h.last("SET_ENTITY_COLLISION") != 0 && h.last("FREEZE_ENTITY_POSITION") == 0, "it stays solid and isn't frozen");
    CHK(h.last("SET_ENTITY_HAS_GRAVITY") == 0 && len(h.speed()) < 0.01f, "nothing pressed: it hovers");
    CHK(h.last("SET_ENTITY_INVINCIBLE") == 1 && h.last("SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED") == 0 && h.last("SET_VEHICLE_CAN_BREAK") == 0 &&
        h.last("SET_VEHICLE_TYRES_CAN_BURST") == 0, "no damage, dents, lost parts or flat tyres");
    CHK(!h.off().empty() && (h.blocked() & VH_BLOCK_KEYBOARD), "the game gets none of the controls, as in Noclip");
    // The controls: Noclip's
    h.sticks(0, 32767, 0, 0, 0, 0); fly(150);
    CHK(std::fabs(h.speed()[1] - 30.f) < 0.5f && std::fabs(h.speed()[0]) < 0.1f, "left stick: ahead, 3x is 30 m/s (%.1f)", h.speed()[1]);
    h.pad(0x0200); fly(150); CHK(std::fabs(h.speed()[1] - 120.f) < 2.f, "R1: four times (%.1f)", h.speed()[1]);
    h.pad(0x0100); fly(150); CHK(std::fabs(h.speed()[1] - 7.5f) < 0.5f, "L1: a quarter (%.1f)", h.speed()[1]);
    h.pad(0); fly(60);
    h.pad(1); fly(4); h.pad(0); fly(150); CHK(std::fabs(h.speed()[1] - 35.f) < 0.5f, "d-pad up: a step faster (%.1f)", h.speed()[1]);
    h.pad(2); fly(4); h.pad(0); fly(10);
    h.sticks(0, 0, 0, 0, 0, 255); fly(150); CHK(std::fabs(h.speed()[2] - 30.f) < 0.5f, "R2: up (%.1f)", h.speed()[2]);
    h.sticks(0, 0, 0, 0, 255, 0); fly(150); CHK(std::fabs(h.speed()[2] + 30.f) < 0.5f, "L2: down (%.1f)", h.speed()[2]);
    h.sticks(0, 0, 0, 0, 0, 0); fly(150); CHK(len(h.speed()) < 0.05f, "let go: it stops (%.2f)", len(h.speed()));
    h.key('W', true); fly(150); CHK(std::fabs(h.speed()[1] - 30.f) < 0.5f, "W: ahead (%.1f)", h.speed()[1]); h.key('W', false); fly(150);
    // The nose
    h.look(90.f, 30.f); h.sticks(0, 32767, 0, 0, 0, 0); fly(200);
    CHK(std::fabs(h.speed()[0] + 26.f) < 1.f && std::fabs(h.speed()[2] - 15.f) < 1.f, "it goes where the camera looks (%.1f %.1f)", h.speed()[0], h.speed()[2]);
    std::vector<float> t = h.turned();
    CHK(std::fabs(t[2] - 90.f) < 1.f && std::fabs(t[0] - 30.f) < 1.f && std::fabs(t[1]) < 1.f, "and points there (%.1f %.1f %.1f)", t[0], t[1], t[2]);
    const int turns = h.count("SET_ENTITY_ROTATION", 0); fly(60);
    CHK(h.count("SET_ENTITY_ROTATION", 0) == turns, "looking the same way: it isn't turned again");
    h.sticks(0, 0, 0, 0, 0, 0); fly(200); CHK(std::fabs(h.turned()[0] - 30.f) < 1.f, "hovering: it still follows the camera (%.1f)", h.turned()[0]);
    h.look(90.f, 10.f); h.sticks(0, 32767, 0, 0, 0, 0); fly(100);
    { bool up = true; float was = h.speed()[2];
      for (int i = 0; i < 30; ++i) { h.look(90.f, 10.f + float(i)); fly(4); up = up && h.speed()[2] > was; was = h.speed()[2]; }
      CHK(up && was > 15.f, "the camera slowly up: it climbs more and more, like a plane (%.1f)", was); }
    h.sticks(0, 0, 0, 0, 0, 0); fly(100);
    h.look(0.f, 0.f); fly(100);
    // Off at speed
    h.sticks(0, 32767, 0, 0, 0, 0); h.pad(0x0200); fly(200);
    noclip::setSolid(false); fly(1);
    CHK(!noclip::active() && std::fabs(h.speed()[1] - 120.f) < 2.f, "off at speed: it keeps it (%.1f)", h.speed()[1]);
    CHK(h.last("SET_ENTITY_HAS_GRAVITY") == 1 && h.last("SET_ENTITY_INVINCIBLE") == 1, "gravity again, and no damage until it's down");
    h.sticks(0, 0, 0, 0, 0, 0); h.pad(0); h.airborne(false); fly(10);
    CHK(h.last("SET_ENTITY_INVINCIBLE") == 1, "nor from the touchdown");
    fly(60);
    CHK(h.last("SET_ENTITY_INVINCIBLE") == 0 && h.last("SET_VEHICLE_CAN_BREAK") == 1 && h.last("SET_VEHICLE_TYRES_CAN_BURST") == 1, "then damage works again");
    // Against a wall
    h.airborne(true); start();
    float p[3] = {}; h.where(0, p); wall = p[1] + 20.f;
    h.sticks(0, 32767, 0, 0, 0, 0); fly(200);
    CHK(noclip::solid(), "against a wall: still flying");
    noclip::setSolid(false); fly(1);
    CHK(len(h.speed()) < 3.f, "off there: no speed it didn't have (%.1f)", len(h.speed()));
    wall = 1e9f; h.sticks(0, 0, 0, 0, 0, 0); fly(5);
    // From one to the other, and Circle
    start(); noclip::setActive(true); fly(5);
    CHK(noclip::active() && !noclip::solid() && h.last("SET_ENTITY_COLLISION") == 0 && h.last("SET_ENTITY_HAS_GRAVITY") == 1, "Noclip on: Flying Car goes off");
    start();
    CHK(noclip::solid() && h.last("SET_ENTITY_COLLISION") == 1 && h.last("SET_ENTITY_HAS_GRAVITY") == 0 && h.last("SET_ENTITY_INVINCIBLE") == 1, "and back: solid again");
    h.pad(0x2000); fly(45); h.pad(0); fly(5);
    CHK(!noclip::active(), "Circle held: off");
    start(); h.vehicle(false); h.frames(5);
    CHK(!noclip::active(), "out of the car: off");
    // Its hotkey, as Noclip's: a row on the Hotkeys page, a key and two buttons
    { std::vector<std::string> rows;
      for (int id = 0; id < ui::menuCount(); ++id) if (ui::get(id).title == "Hotkeys") for (const ui::Item& it : ui::get(id).items) rows.push_back(it.label);
      const auto at = std::find(rows.begin(), rows.end(), "Flying Car");
      CHK(at != rows.end() && at != rows.begin() && *(at - 1) == "Noclip", "Settings > Hotkeys: Flying Car, right under Noclip"); }
    const int me = int(ui::Hotkey::FlyingCar);
    h.car("banshee"); h.frames(5);
    const auto press = [&](int k) { h.key(k, true); h.frames(3); h.key(k, false); h.frames(5); };
    ui::settings.keys[me] = VK_DELETE;
    press(VK_DELETE); CHK(noclip::solid(), "its key: on");
    press(VK_DELETE); CHK(!noclip::active(), "again: off");
    ui::settings.keys[me] = 0; ui::settings.pads[me] = 0x0100 | 0x0002;
    const auto combo = [&] { h.pad(0x0100); h.frames(2); h.pad(0x0102); h.frames(4); h.pad(0); h.frames(20); };
    combo(); CHK(noclip::solid(), "L1 + d-pad down: on");
    combo(); CHK(!noclip::active(), "again: off");
    ui::settings.pads[me] = 0;
    return true;
}
#undef CHK

bool featureTest(const std::string& what, featsim::Harness& h) {
    h.frames(300);
    if (what == "pad") return padCheck(h), true;
    if (what == "buffs") return buffCheck(h);
    if (what == "whole") return wholeCheck(h);
    if (what == "people") return pedCheck(h);
    if (what == "follow") return followCheck(h);
    if (what == "own") return ownCheck(h);
    if (what == "found") return foundCheck(h);
    if (what == "cost") return costCheck(h);
    if (what == "switched") return switchedCheck(h);
    if (what == "fly") return flyCheck(h);
    if (what == "nearest") return nearestCheck(h);
    if (what == "slide") return slideCheck(h);
    if (what == "shop608") return shopCheck(h);
    if (what == "place") return placeCheck(h);
    if (what == "garage") return garageCheck(h);
    if (what.rfind("preview-", 0) == 0) return previewCheck(h, what.c_str() + 8), true;
    printf("no such run: %s\n", what.c_str());
    return false;
}
