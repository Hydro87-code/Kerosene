// The PS5 build's own checks (KEROSENE_PS5): KEROSENE_SIM_PS5=text goes through every page and lists what still speaks of a
// keyboard, a mouse or a PC; KEROSENE_SIM_PS5=check works the menu with the pad alone.
#include "kerosene.h"
#include "ps5_harness.h"
#include <chrono>
#include <fstream>
#include <thread>
namespace pads { bool drivingMask(unsigned int hide); }

#ifdef KEROSENE_PS5
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <regex>
#include <set>

namespace {
// Words that have no place on a PS5. Checked on what's shown (after ps5::text), so a new row with such words fails here.
// Any letter case, then as written: "Enter" is the key, "enter a value" isn't; "ESC" is stability control, "Esc" the key.
const char* const kWords =
    "\\b(keyboard|keyboards|keypress|mouse|wheel (?:up|down)|numpad|num [0-9+/*.-]|escape key|backspace|caps lock|left shift|shift ?\\+|"
    "tab key|space bar|spacebar|page up|page down|home key|end key|wasd|hotkey|hotkeys|a key|that key|its key|new key|any key|"
    "each key|key bindings?|clipboard|paste|pastes|desktop|your pc|emulator|vodka|darner|xbox|switch pads|steam|optiscaler|"
    "git\\.kerosene|github release|download(?:s|ed)?|internet|right[- ]click|left[- ]click|click|rb|lb|rt|lt|press a\\b(?! )|"
    "press b\\b|press y\\b)\\b|(?:^|[^A-Za-z0-9])[=/] (?:on|opens|adds|takes)|\\.exe|update\\.bat|install\\.bat|ViceHook\\.dll";
const char* const kExact = "\\bA button\\b|\\bpad [ABXY]\\b|\\bSpace /|\\(R /|\\bEnter\\b(?! (?:a |an |the |Animation))|\\bEsc\\b|\\bCtrl\\b|\\bAlt\\b|Shift [Kk]ey|\\bthe key\\b|\\bno key\\b|\\bInsert\\b|\\bWindows\\b|\\blarp\\b";
// What those find that is meant: a brand, a car's windows and keys, who did the research.
const char* const kFine[] = {"Doors & Windows", "CMD+CTRL", "Windows & Interior", "Methods and natives studied", "Search in the Browser",
                             "Opens the console's keyboard", "Windows build", "MSVC build"};

struct Seen { std::string page, label, what, text; };
std::vector<Seen> g_seen;
void see(const std::string& page, const std::string& label, const char* what, const std::string& raw) {
    if (!raw.empty()) g_seen.push_back({page, label, what, i18n::tr(raw)});
}
// The letters VIModLoader has: everything else shows as "?" (Circle's, Cross's, Square's and Triangle's signs among them).
bool drawable(const std::string& s) {
    static const std::set<int> kMore = {0x104, 0x105, 0x106, 0x107, 0x118, 0x119, 0x141, 0x142, 0x143, 0x144, 0x15A, 0x15B, 0x179, 0x17A, 0x17B, 0x17C,
                                        0x11E, 0x11F, 0x130, 0x131, 0x15E, 0x15F, 0x101, 0x14D, 0x10D, 0x148, 0x152, 0x153, 0x160, 0x161, 0x17D, 0x17E,
                                        0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x201E, 0x2022, 0x2026, 0x20AC, 0x2122, 0x2039, 0x203A, 0x2190,
                                        0x2191, 0x2192, 0x2193, 0xA1, 0xBF, 0xAA, 0xBA, 0xAB, 0xBB, 0xB0, 0xB2, 0xB7, 0xD7, 0xA9, 0xAE};
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = (unsigned char)s[i];
        const int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        int code = n == 1 ? c : c & (0x3F >> (n - 1));
        for (int k = 1; k < n && i + size_t(k) < s.size(); ++k) code = code << 6 | (s[i + size_t(k)] & 0x3F);
        i += size_t(n);
        if (code < 0x7F || (code >= 0xC0 && code <= 0xFF && code != 0xD0 && code != 0xDE && code != 0xF0 && code != 0xFE) || kMore.count(code)) continue;
        return false;
    }
    return true;
}
}  // namespace

static bool textCheck() {
    // A page's rows may open others: every page there is, the ones built when opened too.
    for (int id = 0; id < ui::menuCount(); ++id) {
        if (ui::get(id).title.find("Workshop") != std::string::npos) continue;  // nothing links to those pages
        if (ui::get(id).rebuild) ui::rebuildMenu(id);
        const ui::Menu& m = ui::get(id);
        see(m.title, "", "title", m.title);
        for (size_t i = 0; i < m.items.size(); ++i) {
            const ui::Item it = ui::get(id).items[i];
            see(m.title, it.label, "label", it.label);
            see(m.title, it.label, "about", it.desc);
            see(m.title, it.label, "right", it.rightHint);
            see(m.title, it.label, "off", it.offWhy);
            if (it.value) see(m.title, it.label, "value", it.value());
            for (const std::string& o : it.opts) see(m.title, it.label, "option", o);
        }
    }
    const std::regex bad(kWords, std::regex::icase | std::regex::optimize), exact(kExact, std::regex::optimize);
    std::set<std::string> said;
    int n = 0, signs = 0;
    for (const Seen& s : g_seen) {
        if (getenv("KEROSENE_SIM_SAY")) printf("SAY %s\n", s.text.c_str());
        if (!drawable(s.text)) ++signs, printf("SIGN %s > %s (%s): %s\n", s.page.c_str(), s.label.c_str(), s.what.c_str(), s.text.c_str());
        std::smatch hit;
        if (!std::regex_search(s.text, hit, bad) && !std::regex_search(s.text, hit, exact)) continue;
        if (std::any_of(std::begin(kFine), std::end(kFine), [&](const char* f) { return s.text.find(f) != std::string::npos; })) continue;
        if (!said.insert(s.what + s.text).second) continue;
        ++n;
        printf("WORD [%s] %s > %s (%s): %s\n", hit.str().c_str(), s.page.c_str(), s.label.c_str(), s.what.c_str(), s.text.c_str());
    }
    printf("TEXT %zu texts on %d pages, %d with words a PS5 has no use for, %d with signs the loader can't draw\n", g_seen.size(), ui::menuCount(), n, signs);
    return n == 0 && signs == 0;
}

// With the controller alone, as on a PS5: what the menu's buttons do, and that flying has the whole pad.
static void padCheck(ps5sim::Harness& h) {
#define CHK(cond, ...) h.check(cond, util::fmt(__VA_ARGS__))
    constexpr int kUp = 1, kDown = 2, kLeft = 4, kRight = 8, kL1 = 0x100, kR1 = 0x200, kCross = 0x1000, kCircle = 0x2000, kSquare = 0x4000,
                  kTriangle = 0x8000, kTouch = 0x20;
    auto tap = [&](int b) { h.pad(b); h.frames(3); h.pad(0); h.frames(3); };
    auto hold = [&](int b, double s) { h.pad(b); h.frames(int(s * 60)); h.pad(0); h.frames(3); };
    auto saved = [](const char* key) { util::Ini ini; ini.load(util::dataDir() + L"settings.ini"); return ini.getf(key, -1.f); };
    auto is = [](const std::set<uint32_t>& s, const char* n) { return s.count(util::joaat(n)) != 0; };
    auto at = [] { return game::coords(game::me()); };
    auto noted = [&](const char* what) { return std::any_of(h.notes->begin(), h.notes->end(), [&](const std::string& s) { return s.find(what) != std::string::npos; }); };

    printf("== labels\n");
    CHK(noted("v0.15.0 BETA 13, PS5 ONLY: R1 + Left opens the menu"), "the start notification: version, beta, PS5 only, the buttons");
    CHK(std::string(KEROSENE_VERSION_STRING).find("ps5-beta") != std::string::npos, "version text %s", KEROSENE_VERSION_STRING);

    printf("== the menu\n");
    h.toggleMenu(); h.frames(20);
    CHK(ui::isOpen(), "R1 + Left opens it");
    tap(kSquare); h.frames(5);
    CHK(search::onPage() && ui::textInputLiveActive(), "Square: Search All, typing");
    tap(kCircle); h.frames(5);
    CHK(!ui::textInputActive(), "Circle stops the typing");
    tap(kCircle); h.frames(5);
    CHK(ui::isOpen() && !search::onPage(), "and goes back");
    CHK(h.select("Player"), "the d-pad finds Player");
    const int before = favorites::count();
    tap(kTriangle); h.frames(3);
    CHK(favorites::count() == before + 1, "Triangle adds the row to Favorites (%d, was %d)", favorites::count(), before);
    tap(kTriangle); h.frames(3);
    CHK(favorites::count() == before, "and takes it off (%d)", favorites::count());
    tap(kCross); h.frames(10);
    hold(kTriangle, 0.9); h.frames(3);
    CHK(favorites::count() == before + 1 && favorites::pageIsFavorite(), "held: the page itself, once (%d)", favorites::count());
    hold(kTriangle, 0.9); h.frames(3);
    CHK(favorites::count() == before, "and off again (%d)", favorites::count());
    h.pad(kTriangle); h.frames(3); h.toggleMenu(); h.frames(40); h.toggleMenu(); h.frames(10);
    CHK(favorites::count() == before && ui::isOpen(), "a Triangle held as the menu closes adds nothing later (%d)", favorites::count());
    ui::close(); h.frames(40);

    printf("== a shortcut on the controller\n");
    auto shortcut = [&](ui::Hotkey hk) { return settingsm::hotkeyValue(hk); };
    CHK(shortcut(ui::Hotkey::Menu).find("R1+Left") != std::string::npos, "the menu's: %s", shortcut(ui::Hotkey::Menu).c_str());
    ui::open(); h.frames(10);
    settingsm::rebindHotkey(ui::Hotkey::VehicleJump); h.frames(5);
    h.pad(kL1); h.frames(4); h.pad(kL1 | kSquare); h.frames(4); h.pad(0); h.frames(4);
    CHK(ui::padCombo(ui::Hotkey::VehicleJump) == (kL1 | kSquare), "two buttons held together: %s", shortcut(ui::Hotkey::VehicleJump).c_str());
    settingsm::rebindHotkey(ui::Hotkey::AutoDrive); h.frames(5);
    h.key(VK_F1, true); h.frames(3); h.key(VK_F1, false); h.frames(3);  // what the loader types for the touchpad and Up
    CHK(ui::hotkey(ui::Hotkey::AutoDrive) == VK_F1, "the touchpad held with a button: %s", shortcut(ui::Hotkey::AutoDrive).c_str());
    settingsm::rebindHotkey(ui::Hotkey::Waypoint); h.frames(5);
    h.key('J', true); h.frames(3); h.key('J', false); h.frames(3);
    CHK(ui::capturingKey(), "a letter isn't one");
    tap(kCircle); h.frames(3);
    CHK(!ui::capturingKey() && ui::hotkey(ui::Hotkey::Waypoint) == 0, "Circle alone cancels");
    settingsm::clearHotkey(ui::Hotkey::AutoDrive), settingsm::clearHotkey(ui::Hotkey::VehicleJump);
    CHK(shortcut(ui::Hotkey::AutoDrive) == "-" && shortcut(ui::Hotkey::VehicleJump) == "-", "Right clears both");
    CHK(ui::hotkey(ui::Hotkey::Noclip) == VK_F11, "Noclip keeps the touchpad and L2, as before");
    CHK(shortcut(ui::Hotkey::Noclip) == "Touchpad+L2", "and says so: %s", shortcut(ui::Hotkey::Noclip).c_str());
    CHK(ui::bindKeyFromName("F11") == VK_F11 && ui::bindKeyFromName("Touchpad+L2") == VK_F11, "a binding saved either way is read");
    {   // removed with Right on its row, the automatic one too, and still gone after a restart
        while (ui::currentMenu() >= 0 && ui::get(ui::currentMenu()).title != "Hotkeys") {
            int page = 0;
            while (page < ui::menuCount() && ui::get(page).title != "Hotkeys") ++page;
            if (page == ui::menuCount()) break;
            ui::push(page); h.frames(6);
        }
        CHK(h.selected() == "How Shortcuts Work", "the page says how first (%s)", h.selected().c_str());
        CHK(h.select("Noclip"), "Noclip's row");
        tap(kRight); h.frames(90);
        CHK(shortcut(ui::Hotkey::Noclip) == "-" && ui::hotkey(ui::Hotkey::Noclip) == 0, "Right removes the automatic one: %s", shortcut(ui::Hotkey::Noclip).c_str());
        h.key(VK_F11, true); h.frames(3); h.key(VK_F11, false); h.frames(3);
        CHK(!noclip::active(), "the touchpad and L2 do nothing now");
        settingsm::rebindHotkey(ui::Hotkey::Noclip); h.frames(5);
        h.key(VK_F11, true); h.frames(3); h.key(VK_F11, false); h.frames(90);
        CHK(shortcut(ui::Hotkey::Noclip) == "Touchpad+L2", "picked again: %s", shortcut(ui::Hotkey::Noclip).c_str());
        util::Ini ini; ini.load(util::dataDir() + L"settings.ini");
        CHK(ini.get("noclip_key") == "F11", "saved as before: %s", ini.get("noclip_key").c_str());
        CHK(ini.get("auto_drive_key") == "none", "a removed one is saved as none: %s", ini.get("auto_drive_key").c_str());
        settingsm::clearHotkey(ui::Hotkey::Menu); h.frames(3);
        CHK(shortcut(ui::Hotkey::Menu) == "R1+Left" && ui::hotkey(ui::Hotkey::Menu) == 0, "the menu always keeps two buttons: %s", shortcut(ui::Hotkey::Menu).c_str());
        CHK(h.select("Reset Shortcuts"), "the reset's row");
        tap(kCross); h.frames(5);
        CHK(shortcut(ui::Hotkey::Menu) == "Touchpad+Cross / R1+Left" && shortcut(ui::Hotkey::Noclip) == "Touchpad+L2", "Reset brings them back: %s, %s",
            shortcut(ui::Hotkey::Menu).c_str(), shortcut(ui::Hotkey::Noclip).c_str());
    }
    CHK(ui::hotkey(ui::Hotkey::NoclipFaster) == 0 && ui::hotkey(ui::Hotkey::FavoriteRow) == 0, "no hotkey on a key a PS5 can't press");
    ui::close(); h.frames(40);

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

    printf("== the freecam too\n");
    freecam::setActive(true); h.frames(20);
    CHK(freecam::active(), "on");
    s = h.off();
    CHK(is(s, "INPUT_PHONE") && is(s, "INPUT_MOVE_LR") && is(s, "INPUT_ATTACK"), "the game's controls are off");
    Vector3 a, b;
    freecam::position(&a); h.sticks(0, 32767, 0, 0, 0, 0); h.frames(60); h.sticks(0, 0, 0, 0, 0, 0); freecam::position(&b);
    CHK(game::dist(a, b) > 5.f, "the left stick flies it (%.1f m)", game::dist(a, b));
    h.pad(kCircle); h.frames(45); h.pad(0); h.frames(30);
    CHK(!freecam::active(), "Circle held: out");
    CHK(h.off().empty(), "and the game has its controls back");

    printf("== and Spooner Mode\n");
    auto touch = [&](int vk) { h.key(vk, true); h.frames(3); h.key(vk, false); h.frames(3); };
    touch(VK_F6); h.frames(30);  // the touchpad held with Circle
    CHK(spooner::active(), "the touchpad and Circle: on");
    s = h.off();
    CHK(is(s, "INPUT_PHONE") && is(s, "INPUT_MOVE_LR") && is(s, "INPUT_LOOK_LR") && is(s, "INPUT_ATTACK"), "the game gets none of the controller");
    tap(kTriangle); h.frames(10);
    CHK(spooner::browserShown(), "Triangle: the object browser");
    tap(kTriangle); h.frames(5);
    CHK(ui::textInputActive(), "Triangle in it: search, typing");
    for (char ch : std::string("BIN")) touch(ch);
    CHK(ui::testTextValue() == "bin", "what's typed arrives (%s)", ui::testTextValue().c_str());
    tap(kCross); h.frames(10);
    CHK(!ui::textInputActive() && spooner::browserShown(), "Cross ends the typing, the browser stays");
    for (int i = 0; i < 5 && spooner::browserShown(); ++i) { tap(kCircle); h.frames(5); }
    CHK(!spooner::browserShown() && spooner::active(), "Circle closes the browser, not Spooner Mode");
    h.pad(kCircle); h.frames(60);
    CHK(!spooner::active(), "Circle held: out");
    h.pad(0); h.frames(30);
    CHK(h.off().empty(), "and the game has its controls back");

    printf("== the gearbox's own buttons\n");
    h.off();
    CHK(pads::drivingMask(0x800 | 0x40), "the loader's pad can tell a shift from the game's button");
    s = h.off();
    pads::drivingMask(0);
    CHK(h.off().empty(), "and only while one is held");

    printf("== hidden rows\n");
    for (int id = 0; id < ui::menuCount(); ++id)
        for (const ui::Item& it : ui::get(id).items)
            if (ps5::hidden(it.key)) CHK(false, "%s > %s is still there", ui::get(id).title.c_str(), it.key.c_str());
    (void)kRight, (void)kTouch;
#undef CHK
}

// Variants & Presets in one model: KEROSENE_SIM_PS5=preview-<model>.
static void previewCheck(ps5sim::Harness& h, const char* model) {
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
        CHK(none == bodyless && (bodyless > 0) == (std::string(model) != "lowline"), "%s: none for a preset without a body (%d of %d)", model, none, bodyless);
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

// Every page there is, with its rows selected one after another, for what looks at the pictures drawn (KEROSENE_SIM_OPS=2).
static bool everyPage(ps5sim::Harness& h) {
    ui::open(); h.frames(30);
    const int home = ui::currentMenu();
    int pictures = 0, over = 0, most = 0, fewer = 0, lines[4] = {};
    const char* const list = getenv("KEROSENE_SIM_ROWS");  // the rows each page shows
    int part = 0, parts = 1;  // KEROSENE_SIM_PART=k/n: these pages only (several at once)
    if (const char* p = getenv("KEROSENE_SIM_PART")) sscanf(p, "%d/%d", &part, &parts);
    for (int id = 0; id < ui::menuCount(); ++id) {
        if (id % std::max(1, parts) != part) continue;
        if (ui::get(id).title.find("Workshop") != std::string::npos) continue;
        if (id != home) ui::push(id);
        h.frames(6);
        const int rows = std::min(int(ui::get(id).items.size()), 24);
        for (int i = 0; i < rows; ++i) {
            printf("PAGE %s > %s\n", ui::get(id).title.c_str(), h.selected().c_str());
            const int cost = ui::menuCost();
            ++pictures, most = std::max(most, cost);
            ++lines[std::min(3, ui::descOnShow())];
            fewer += ui::rowsOnShow() < std::min(11, int(ui::get(id).items.size()));
            if (cost > ps5::kMenuRoom) ++over, printf("CUT OFF (%d) %s > %s\n", cost, ui::get(id).title.c_str(), h.selected().c_str());
            h.pad(2); h.frames(2); h.pad(0); h.frames(4);
        }
        if (list) printf("ROWS %d of %d: %s\n", ui::rowsOnShow(), std::min(11, int(ui::get(id).items.size())), ui::get(id).title.c_str());
        ui::close(); h.frames(30); ui::open(); h.frames(6);
        while (ui::currentMenu() != home) { h.pad(0x2000); h.frames(2); h.pad(0); h.frames(4); if (!ui::isOpen()) { ui::open(); h.frames(6); break; } }
    }

    printf("ROOM %d pictures of %d pages, the fullest %d of %d, %d cut off\n", pictures, ui::menuCount(), most, ps5::kMenuRoom, over);
    printf("ROOM pictures with 1 line of the description at once %d, 2 lines %d, 3 lines %d; with fewer rows than there's place for: %d\n", lines[1], lines[2], lines[3], fewer);
    h.check(over == 0, "every page's whole text fits what the loader shows");
    return true;
}

// The game's own picture file (KEROSENE_SIM_TTPF, ps5_store.cpp makes one), or without it a pictures folder.
static bool gamePictures() { const char* s = getenv("KEROSENE_SIM_TTPF"); return s && *s && util::fileExists(util::toWide(s)); }
static bool havePictures() { return gamePictures() || GetFileAttributesW((util::dataDir() + L"pictures").c_str()) != INVALID_FILE_ATTRIBUTES; }

namespace ui { int testPageByTitle(const char* title); }
// Rebuild Vehicle: a variant built whole is swapped in for the car you're in; where the game makes none, the car you have
// gets it instead, still yours and drivable, and it isn't tried again.
static bool wholeCheck(ps5sim::Harness& h) {
    // What VIModLoader has no code for says so, instead of failing when it's picked. (Wardrobe is made when it's opened.)
    ui::open(), h.frames(10), ui::push(ui::testPageByTitle("Wardrobe")), h.frames(10), ui::close(), h.frames(10);
    for (const char* row : {"No Recoil", "Remove All Ammo", "Restricted Areas", "Body Shape", "Wardrobe Anywhere", "Drivetrain & Sound"}) {
        int there = 0, said = 0;
        for (int i = 0; i < ui::menuCount(); ++i)
            for (const ui::Item& it : ui::get(i).items)
                if ((it.key.empty() ? it.label : it.key) == row) ++there, said += it.badge == ui::Badge::NA && it.offWhy == ps5::kNotYet;
        h.check(there > 0 && said == there, (std::string(row) + ": says it isn't there on a PS5").c_str());
    }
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
    CHK(pick(0) && game::vehicle().a == old && h.preset(), "off at first: the variant goes on your APC (%08X)", h.preset());
    CHK(h.select("Rebuild Vehicle"), "the switch");
    tap(0x1000);
    h.whole(true);
    CHK(pick(1) && game::vehicle().valid() && game::vehicle().a != old, "on: you're in a new one, built whole (%08X)", h.preset());
    h.where(0, now);
    CHK(std::fabs(now[0] - car[0]) + std::fabs(now[1] - car[1]) + std::fabs(now[2] - car[2]) < 1.f, "where the old one was");
    h.whole(false);
    const uint64_t mine = game::vehicle().a;
    const uint32_t had = h.preset();
    auto refusals = [&] { return std::count_if(h.logs->begin(), h.logs->end(), [](const std::string& s) { return s.find("can't be built whole here") != std::string::npos; }); };
    CHK(pick(0) && game::vehicle().a == mine && h.preset() != had, "the game makes none: it goes on the one you're in (%08X)", h.preset());
    CHK(refusals() == 1, "and the log says so (%d)", int(refusals()));
    pick(1);
    CHK(refusals() == 1 && game::vehicle().a == mine, "not tried again");
    ui::close(); h.frames(150);
    CHK(h.others().size() == was.size(), "nothing left behind (%zu, %zu before)", h.others().size(), was.size());
#undef CHK
    return true;
}

// The Mod Shop without the PC game's lists: the slots by the model's own parts, a part on, one the game refuses, Full Upgrade.
static bool shopCheck(ps5sim::Harness& h) {
#define CHK(c, ...) h.check(bool(c), util::fmt(__VA_ARGS__))
    auto tap = [&](int b) { h.pad(b); h.frames(2); h.pad(0); h.frames(2); };
    std::vector<uint32_t> own;  // the model's parts, as the data file has them
    for (const std::string& l : util::readLines(util::dataDir() + L"vehicle_model_parts.txt"))
        if (l.rfind("banshee|", 0) == 0) for (const std::string& p : util::split(l.substr(8), ',')) own.push_back(uint32_t(strtoul(p.c_str(), nullptr, 16)));
    CHK(own.size() > 40, "the Banshee's own parts (%zu)", own.size());
    const uint32_t kEngine = 0x1324C9DA, kSpoiler = 0x8CB81681, kBrakes = util::joaat("brakes");
    const uint32_t s1 = 0x1D07C02C, s2 = 0x1046941C, s3 = 0x04BF7D0E, s4 = 0x05F7B77F, raceWing = 0x07CC070D;
    std::map<uint32_t, uint32_t> slots;
    for (size_t i = 0; i < own.size(); ++i) slots[own[i]] = i < 20 ? kSpoiler : 0x5FBD8E4Du;
    for (uint32_t s : {s1, s2, s3, s4}) slots[s] = kEngine;
    slots[raceWing] = kSpoiler;
    h.shop(slots, {own[0], own[1], s1, s2});  // (stages 3 and 4 aren't for this car)
    h.vehicle(false); h.frames(10); h.vehicle(true); h.frames(20);
    h.fitted(kSpoiler, own[0]), h.fitted(kEngine, s1);
    int shop = -1;
    for (int id = 0; id < ui::menuCount() && shop < 0; ++id) if (ui::get(id).title == "Mod Shop") shop = id;
    ui::open(); h.frames(10); ui::push(shop); h.frames(120);
    CHK(h.select("Performance") && h.select("Body"), "its groups are there");
    tap(0x1000); h.frames(5);
    CHK(h.select("Spoiler"), "the slot its parts go in");
    tap(0x1000); h.frames(5);
    const int page = ui::currentMenu();
    auto row = [&](size_t n) { int k = 0; for (int i = 0; i < int(ui::get(page).items.size()); ++i) if (ui::get(page).items[size_t(i)].desc.find("A part the game lists for this vehicle") == 0 && k++ == int(n)) return i; return -1; };
    int rows = 0;
    while (row(size_t(rows)) >= 0) ++rows;
    CHK(rows == 20, "with every one of them (%d)", rows);
    int tries = 0, refused = 0;
    bool put = false, kept = true;
    for (int i = 0; i < rows; ++i) {
        const uint32_t before = h.fitted(kSpoiler, -1);
        for (int k = 0; k < 200 && ui::selected() != row(size_t(i)); ++k) tap(2);
        tap(0x1000); h.frames(90); ++tries;
        const uint32_t now = h.fitted(kSpoiler, -1);
        put = put || (now != before && now == own[1]);
        if (now == before) ++refused;
        kept = kept && now;
    }
    CHK(put, "one the game takes goes on");
    CHK(refused >= 18 && kept, "one it refuses leaves the old one there (%d of %d refused)", refused, tries);
    ui::close(); h.frames(10); ui::open(); h.frames(5); ui::push(shop); h.frames(60);
    CHK(h.select("Full Upgrade"), "Full Upgrade");
    tap(0x1000); h.frames(240);
    CHK(h.fitted(kEngine, -1) == s2, "the best the game takes: Stage 2 (%08X)", h.fitted(kEngine, -1));
    CHK(h.select("Back to Stock"), "Back to Stock");
    tap(0x1000); h.frames(120);
    CHK(h.fitted(kEngine, -1) == s1 && h.fitted(kSpoiler, -1) == own[0], "and its own back (%08X, %08X)", h.fitted(kEngine, -1), h.fitted(kSpoiler, -1));
    (void)kBrakes;
    // Remove Tracker's value: the slot by the game's native, the kind in words, never a "?"
    std::string said;
    auto tracker = [&](uint32_t item) {
        h.fitted(0x8C570222u, item); h.frames(45);
        for (int id = 0; id < ui::menuCount(); ++id) for (const ui::Item& it : ui::get(id).items) if (it.label == "Remove Tracker" && it.value) { it.value(); h.frames(45); said = it.value(); }
        return said;
    };
    CHK(tracker(0x6CFDDD3Eu) == "Fitted (Military)", "a military tracker by its name (%s)", said.c_str());
    CHK(tracker(0x3A402C7Eu) == "Fitted (Integrated)", "another by its own (%s)", said.c_str());
    CHK(tracker(0) == "None", "none (%s)", said.c_str());
    CHK(tracker(0x8C570222u) == "?", "the game can't tell (%s)", said.c_str());
    ui::close(); h.frames(30);
#undef CHK
    return true;
}

// Paint All: every section, its colour and finish, whatever covers it off; one section alone; Back to Stock undoes it all.
static bool paintCheck(ps5sim::Harness& h) {
#define CHK(c, ...) h.check(bool(c), util::fmt(__VA_ARGS__))
    auto tap = [&](int b) { h.pad(b); h.frames(2); h.pad(0); h.frames(2); };
    const uint32_t slot[5] = {0xFDB508CB, 0x96853611, 0x5A3D8325, 0xE2A9482F, 0xCA4430C4}, livery = 0x805D8F10, factory = 0x45080836;
    std::map<uint32_t, uint32_t> own = {{0x111, slot[0]}, {0x222, slot[1]}, {0x333, livery}, {0x444, factory}, {0x555, 0xF1000001u}, {0x666, util::joaat("brakes")}};
    h.shop(own, {});
    h.vehicle(false); h.frames(10); h.vehicle(true); h.frames(20);
    for (const auto& p : own) h.fitted(p.second, p.first);
    int page = -1, shop = -1;
    for (int id = 0; id < ui::menuCount(); ++id) { if (ui::get(id).title == "Paint All") page = id; if (ui::get(id).title == "Mod Shop" && shop < 0) shop = id; }
    CHK(page >= 0, "the page");
    ui::open(); h.frames(10); ui::push(shop); h.frames(60);
    CHK(h.select("Paint All"), "in the Mod Shop");
    CHK(h.select("Paint & Wraps"), "Paint & Wraps");
    tap(0x1000); h.frames(5);
    CHK(h.select("Paint All"), "and there");
    tap(0x1000); h.frames(5);
    CHK(ui::currentMenu() == page && h.select("Blue"), "a colour");
    auto is = [&](int s, uint32_t rgb) { return h.fitted(slot[s - 1], -1) == 0xB0000000u + uint32_t(s) * 0x1000000u + rgb; };
    tap(0x1000); h.frames(120);
    bool all = true;
    for (int s = 1; s <= 5; ++s) all = all && is(s, 0x2058C5) && h.fitted(0xF1000000u + uint32_t(s), -1) == 0xC0000000u + uint32_t(s);
    CHK(all, "all five sections blue, with their finish");
    CHK(!h.fitted(livery, -1) && !h.fitted(factory, -1), "the livery and the factory paint are off");
    CHK(h.fitted(util::joaat("brakes"), -1) == 0x666, "nothing else touched");
    CHK(h.select("Paint Where"), "Paint Where");
    tap(8); h.frames(5);
    CHK(h.select("Red"), "another colour");
    tap(0x1000); h.frames(120);
    CHK(is(1, 0xBF0606) && is(2, 0x2058C5) && is(5, 0x2058C5), "the body alone red");
    tap(0x2000); h.frames(5); tap(0x2000); h.frames(30);
    CHK(h.select("Back to Stock"), "Back to Stock");
    tap(0x1000); h.frames(120);
    bool back = true;
    for (const auto& p : own) back = back && h.fitted(p.second, -1) == p.first;
    for (int s = 3; s <= 5; ++s) back = back && !h.fitted(slot[s - 1], -1) && !h.fitted(0xF1000000u + uint32_t(s), -1);
    CHK(back, "every part back, and nothing left behind");
    for (int id = 0; id < ui::menuCount(); ++id) if (ui::get(id).title == "Take Into Paint Shop") CHK(false, "Take Into Paint Shop is gone");
    ui::close(); h.frames(30);
    // Replace a Garage Vehicle: the one picked becomes the one you're in, the others stay, and one the game can't place is refused.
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
// Open Nearest Vault: found, opened the first way or the second, or said not to have.
static void vaultCheck(ps5sim::Harness& h) {
#define CHK(c, ...) h.check(bool(c), util::fmt(__VA_ARGS__))
    int page = -1;
    for (int id = 0; id < ui::menuCount(); ++id) for (const ui::Item& it : ui::get(id).items) if (it.label == "Open Nearest Vault" && page < 0) page = id;
    ui::open(); h.frames(10); ui::push(page); h.frames(5);
    CHK(h.select("Open Nearest Vault"), "the vault row");
    auto press = [&] { h.pad(0x1000); h.frames(2); h.pad(0); h.frames(330); return h.notes->back(); };
    h.vaultDoor(-1);
    std::string said = press();
    CHK(said.find("No vault door within 10 m") != std::string::npos, "no door: %s", said.c_str());
    for (int way : {1, 2}) {
        h.vaultDoor(way);
        said = press();
        CHK(said.find("Vault opened") != std::string::npos, "opens the way %d: %s", way, said.c_str());
        said = press();
        CHK(said.find("already open") != std::string::npos, "open already: %s", said.c_str());
    }
    h.vaultDoor(0);
    said = press();
    CHK(said.find("didn't open") != std::string::npos, "one that stays shut: %s", said.c_str());
    h.vaultDoor(-1);
    ui::close(); h.frames(30);
#undef CHK
}
static bool buffCheck(ps5sim::Harness& h) {
    vaultCheck(h);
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
static bool pedCheck(ps5sim::Harness& h) {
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

// The Spawner's preview: soon there, further out for a big one, along with you while you drive; and the pictures.
static bool followCheck(ps5sim::Harness& h) {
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
    CHK(at[1] - me[1] > 3.f && at[0] - me[0] > 1.5f, "ahead and to the right of the road (%.1f ahead, %.1f right)", at[1] - me[1], at[0] - me[0]);
    h.drive(x, y, 0.f); h.frames(90); away(mine);
    CHK(std::fabs(at[0] - me[0]) < 0.5f, "straight ahead again once you stop (%.1f right)", at[0] - me[0]);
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

// A notification comes up beside the menu: the menu keeps its rows, and both fit.
static bool besideCheck(ps5sim::Harness& h) {
    ui::open(); h.frames(400);
    const int home = ui::currentMenu();
    int smaller = 0, lost = 0, pages = 0;
    for (int id = 0; id < ui::menuCount(); id += 3) {
        if (ui::get(id).title.find("Workshop") != std::string::npos || id == home) continue;
        if (!ui::isOpen()) ui::open();
        h.frames(10);
        ui::push(id); h.frames(400);  // the last one's gone
        const int before = ui::rowsOnShow();
        util::notify("Weapons and ammo restored: 24 weapons, page %d", id);
        h.frames(20);
        ++pages, smaller += ui::rowsOnShow() < before;
        if (ui::menuCostBeside() > ps5::kMenuRoom) ++lost, printf("BESIDE (%d) %s\n", ui::menuCostBeside(), ui::get(id).title.c_str());
        ui::close(); h.frames(30);
    }
    printf("ROOM with a notification: %d pages, %d with fewer rows, %d too full\n", pages, smaller, lost);
    h.check(smaller == 0, "a notification never makes the menu smaller");
    return true;
}

bool ps5Checks(ps5sim::Harness& h) {
    h.frames(300);
    const std::string what = getenv("KEROSENE_SIM_PS5");
    if (what == "text") return textCheck();
    if (what == "pages") return everyPage(h);
    if (what == "shop") return shopCheck(h);
    if (what == "paint") return paintCheck(h);
    if (what == "buffs") return buffCheck(h);
    if (what == "whole") return wholeCheck(h);
    if (what == "people") return pedCheck(h);
    if (what == "follow") return followCheck(h);
    if (what == "beside") return besideCheck(h);
    if (what == "widths") {
        for (const char* s : {"vehicles, peds, animations and places. Use a result there", "Triangle: Favorite", "Touchpad+Cross / R1+Left", "THE QUICK BROWN FOX 0123456789"})
            printf("EM %.4f %s\n", ui::textEm(s), s);
        return true;
    }
    if (what.rfind("preview-", 0) == 0) return previewCheck(h, what.c_str() + 8), true;
    padCheck(h);
    return true;
}
#endif
