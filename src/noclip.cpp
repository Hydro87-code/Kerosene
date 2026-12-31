// Kerosene - Noclip: fly your character, or the vehicle you're in, through walls, ground and everything else.
//
// Unlike the detached freecam this really moves you: the gameplay camera keeps following, your character (and
// vehicle) turn see-through, and when you switch it off you're released right where you are.
// Each frame the flown entity is frozen, has no collision, faces the camera and is placed at a position we keep
// ourselves (so the game can't pull it back). If something else moves it (a teleport, a bookmark), noclip
// carries on from there. You stay invincible until you land after switching it off, so a high exit can't kill you.
#include "camera_motion.h"
#include "kerosene.h"

#include <cmath>

namespace noclip {
namespace {
bool g_want = false;          // the toggle / hotkey
bool g_on = false;            // the effect is applied to g_ent
Entity g_ent;                 // what we fly: the vehicle you're using, or you
Ped g_ped;                    // you, when g_ent is a vehicle (made see-through too)
Vector3 g_pos, g_last;        // where we want it / where we last put it
// Flying Car: Noclip's flight and controls with the vehicle left solid. The game's physics move it (we only set its speed and
// turn it), so it bumps into things, has no gravity, takes no damage, and keeps its speed when you switch it off.
bool g_wantSolid = false;     // its toggle / hotkey (never on together with g_want)
bool g_solid = false;         // this flight (or the last one) is Flying Car's
bool g_tilt = true;           // its nose follows the camera up and down too
Vector3 g_real;               // how fast it really goes: against a wall it's less than asked for
float g_speeds[2] = {1.0f, 3.0f};  // Noclip's and Flying Car's, times 10 m/s
float& speed() { return g_speeds[g_solid ? 1 : 0]; }
int g_transp = 60;            // percent
bool g_loaded = false;
cammotion::Rig g_rig;         // 0.15.0: even steps, soft starts and stops (camera_motion.h)
double g_nextAlpha = 0;
double g_nextHold = 0;       // frozen and without collision: said again now and then, not every frame
Vector3 g_put;               // the place it was last put at, and how it was turned
float g_putYaw = 0;
bool g_isPut = false;
bool g_logged = false;
// After switching off: keep the last flown entities invincible until they land (or 8 s pass).
Entity g_landEnt;
Ped g_landPed;
double g_landUntil = 0;
bool g_landSolid = false;     // it was Flying Car's: vehicles::shield
double g_saveAt = 0;          // a key changed the speed: saved once it settles
const wchar_t* kStateFile = L"state.ini";

// Two hotkeys (. and , unless changed) and Num + / Num - change the speed while flying: 0.1x steps up to 1x, then 0.5x
// steps up to 10x; held, it repeats. (The mouse wheel can't be used: under larp the layer reads the mouse itself and hands
// the game a pad, so neither a mouse hook, WM_INPUT nor the layer's GameInput mouse reading sees the wheel, tested
// 2026-12-13.) Noclip keeps the keyboard from the game, and while it's on these keys aren't shortcuts (ownsKey: Kerosene's
// hotkeys, Key Bindings and addon hotkeys all ask it). With the menu open they're the menu's (Num + is Add / Remove
// Favorite there).
double g_stepNext = 0;      // held: the next repeat
int g_stepKey = 0;          // the key held for it
int g_stepPad = 0;          // or the pad combo
flightpad::Flying g_flying; // the controller's buttons (flight_pad.cpp)
float g_fast = 1.f;         // R1 / L1 held
bool g_onPad = false;       // the controller was used last: the bar shows its buttons
struct SpeedKey { int vk, dir; };
SpeedKey g_owns[4] = {};    // the speed keys that are Noclip's this frame (beginFrame)

void stepSpeed(int dir, double now) {
    float& v = speed();
    const float was = v;
    if (dir > 0) v += v < 0.999f ? 0.1f : 0.5f;
    else v -= v > 1.001f ? 0.5f : 0.1f;
    v = std::max(0.1f, std::min(10.f, std::round(v * 20.f) / 20.f));
    if (v != was) g_saveAt = now + 1.0;  // held at a limit it isn't a change: the save doesn't wait for the key
}

void speedKeys(double now) {
    if (ui::textInputActive() || ui::capturingKey() || ui::isOpen()) return;
    const auto press = [&](int dir, int vk, int pad) {
        stepSpeed(dir, now);
        g_stepKey = vk, g_stepPad = pad;
        g_stepNext = now + 0.4;
    };
    const auto held = [&](int dir) {
        if (now < g_stepNext) return;
        stepSpeed(dir, now);
        g_stepNext = now + 0.1;
    };
    for (const SpeedKey& k : g_owns) {
        if (!k.vk) continue;
        if (ui::keyPressed(k.vk)) press(k.dir, k.vk, 0);
        else if (g_stepKey == k.vk && ui::keyDown(k.vk)) held(k.dir);
    }
    if (!input::keyboardCaptured())  // an addon's screen: its own keys and buttons
        for (const ui::Hotkey h : {ui::Hotkey::NoclipFaster, ui::Hotkey::NoclipSlower}) {
            const int pad = ui::padCombo(h), dir = h == ui::Hotkey::NoclipFaster ? 1 : -1;
            if (!pad) continue;
            if (ui::padComboPressed(pad)) press(dir, 0, pad);
            else if (g_stepPad == pad && ui::padComboHeld(pad)) held(dir);
        }
    if (g_stepKey && (!ui::keyDown(g_stepKey) || !ownsKey(g_stepKey))) g_stepKey = 0;
    if (g_stepPad && !ui::padComboHeld(g_stepPad)) g_stepPad = 0;
}

void loadPrefs() {
    if (g_loaded) return;
    g_loaded = true;
    util::Ini ini;
    ini.load(util::dataDir() + L"settings.ini");
    g_speeds[0] = std::max(0.1f, std::min(10.f, ini.getf("noclip_speed", g_speeds[0])));
    g_speeds[1] = std::max(0.1f, std::min(10.f, ini.getf("flying_car_speed", g_speeds[1])));
    g_tilt = ini.geti("flying_car_tilt", 1) != 0;
    g_transp = std::max(0, std::min(100, ini.geti("noclip_transparency", g_transp)));
}
bool savePrefs(bool soon = false) {
    util::Ini ini;
    ini.load(util::dataDir() + L"settings.ini");
    ini.setf("noclip_speed", g_speeds[0]);
    ini.setf("flying_car_speed", g_speeds[1]);
    ini.seti("flying_car_tilt", g_tilt ? 1 : 0);
    ini.seti("noclip_transparency", g_transp);
    if (!soon) return ini.save(util::dataDir() + L"settings.ini", nullptr);
    ini.saveSoon(util::dataDir() + L"settings.ini", nullptr);
    return true;
}
// The speed the keys set is written once it settles, or at once when the flight ends before that.
void saveSpeed() {
    if (!g_saveAt) return;
    savePrefs(true);  // by the writer thread: writing settings.ini here held the game up
    g_saveAt = 0;
}
// ViceHook's unload handler, before a reload: a speed that hasn't settled is handed to the writer thread (no waiting here).
void unloadNow() {
    if (!g_saveAt) return;
    g_saveAt = 0;
    savePrefs(true);
}
void saveState(bool on) {
    util::Ini ini;
    ini.load(util::dataDir() + kStateFile);
    ini.seti("noclip_active", on ? 1 : 0);
    ini.saveSoon(util::dataDir() + kStateFile, "# Kerosene runtime state (used to recover after a hot reload)\n");
}

float toRad(float v) { return game::rotIsDegrees() ? v * 0.01745329252f : v; }

void setAlpha(const Entity& e) {
    if (!game::exists(e)) return;
    if (g_transp <= 0) ENTITY::RESET_ENTITY_ALPHA(e);
    else ENTITY::SET_ENTITY_ALPHA(e, int(255.f * (1.f - float(g_transp) / 100.f) + 0.5f), FALSE);
}

// Undo everything noclip did to one entity. `ped`: it's your character.
void release(const Entity& e, bool ped) {
    if (!game::exists(e)) return;
    ENTITY::RESET_ENTITY_ALPHA(e);
    ENTITY::SET_ENTITY_COLLISION(e, TRUE, TRUE, FALSE);
    if (!ped || !player::state().freeze) ENTITY::FREEZE_ENTITY_POSITION(e, FALSE);
    ENTITY::SET_ENTITY_VELOCITY(e, game::vec(0, 0, 0));
}

// Flying Car's hold on the vehicle, said again now and then: a script or a hit can take it back.
void holdSolid() {
    ENTITY::FREEZE_ENTITY_POSITION(g_ent, FALSE);
    ENTITY::SET_ENTITY_DYNAMIC(g_ent, TRUE);
    ENTITY::SET_ENTITY_HAS_GRAVITY(g_ent, FALSE);
}

void grab(const Entity& e, const Ped& pedInside) {
    g_ent = e;
    g_ped = pedInside;
    g_pos = g_last = game::coords(e);
    g_isPut = false, g_nextHold = 0;
    if (g_solid) {
        g_real = game::vec(0, 0, 0);
        holdSolid();
        PHYSICS::ACTIVATE_PHYSICS(e);  // a parked car's are asleep
        vehicles::shield(e, true);
        ENTITY::SET_ENTITY_INVINCIBLE(pedInside, TRUE);
        g_nextAlpha = util::now() + 0.5;
        return;
    }
    ENTITY::SET_ENTITY_COLLISION(e, FALSE, FALSE, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
    ENTITY::SET_ENTITY_INVINCIBLE(e, TRUE);
    setAlpha(e);
    if (pedInside.valid()) {
        ENTITY::SET_ENTITY_INVINCIBLE(pedInside, TRUE);
        setAlpha(pedInside);
    }
    g_nextAlpha = util::now() + 0.5;
}

// Let go of the current entity; it keeps invincibility until it lands.
void letGo() {
    bool vehicle = g_ped.valid();
    if (!g_solid) {
        release(g_ent, !vehicle);
        if (vehicle) ENTITY::RESET_ENTITY_ALPHA(g_ped);
    } else if (game::exists(g_ent)) {  // it goes on at the speed it has; pressed against something, at the one it really has
        const Vector3 want = game::vec(g_rig.x.speed(), g_rig.y.speed(), g_rig.z.speed());
        const float asked = want.x * want.x + want.y * want.y + want.z * want.z;
        const float got = want.x * g_real.x + want.y * g_real.y + want.z * g_real.z;
        const Vector3 out = got < asked * 0.6f ? g_real : want;
        ENTITY::SET_ENTITY_HAS_GRAVITY(g_ent, TRUE);
        ENTITY::SET_ENTITY_VELOCITY(g_ent, out);
        util::log("flying car: let go at %.0f km/h", std::sqrt(out.x * out.x + out.y * out.y + out.z * out.z) * 3.6f);
    }
    g_landSolid = g_solid;
    g_landEnt = g_ent;
    g_landPed = g_ped;
    g_landUntil = util::now() + 8.0;
    g_ent = Entity{};
    g_ped = Ped{};
}

// Back to normal damage. God Mode / Indestructible put theirs back on their next half-second tick.
void landed() {
    if (g_landSolid) vehicles::shield(g_landEnt, false);
    else if (game::exists(g_landEnt) && !(g_landEnt == game::me() && player::state().god)) ENTITY::SET_ENTITY_INVINCIBLE(g_landEnt, FALSE);
    if (game::exists(g_landPed) && !player::state().god) ENTITY::SET_ENTITY_INVINCIBLE(g_landPed, FALSE);
    g_landEnt = Entity{};
    g_landPed = Ped{};
    g_landUntil = 0;
}
void endLanding(double now) {
    if (!g_landUntil) return;
    const bool airborne = game::exists(g_landEnt) && ENTITY::IS_ENTITY_IN_AIR(g_landEnt);
    if (airborne && now < g_landUntil) return;
    if (g_landSolid && now < g_landUntil) {  // it comes down at speed: the touchdown itself does no damage either
        g_landUntil = std::min(g_landUntil, now + 0.5);
        return;
    }
    landed();
}

bool driving(const Vehicle& v, const Ped& me) { return v.valid() && VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) == me; }

void start() {
    Ped me = game::me();
    if (!me.valid()) return;
    loadPrefs();
    Vehicle v = game::vehicle();
    if (g_wantSolid && !driving(v, me)) {
        g_wantSolid = false;
        return util::notify("Flying Car: get in the driver's seat first");
    }
    if (g_landUntil) landed();  // the last flight's protection ends here, not in the middle of this one
    g_solid = g_wantSolid;
    g_rig = {};
    if (v.valid()) grab(v, me);
    else grab(me, Ped{});
    g_flying.begin();
    g_fast = 1.f;
    g_on = true;
    saveState(true);
}

void stop() {
    if (!g_on) return;
    camfeel::report("noclip", g_rig, "the game's own camera");
    letGo();
    g_on = false;
    g_stepKey = g_stepPad = 0;
    saveSpeed();
    saveState(false);
}

// Flying Car, each frame: the speed asked for, and the nose where the camera looks, up and down too, so it climbs and
// dives like a plane. Only what's off is turned: placing a vehicle makes the game work its physics out again.
void flySolid(double now, float dt, const Vector3& at, float yaw, float pitch) {
    const Vector3 v = game::vec(g_rig.x.speed(), g_rig.y.speed(), g_rig.z.speed());
    if (dt > 0.0005f) {
        const Vector3 r = game::vec((at.x - g_last.x) / dt, (at.y - g_last.y) / dt, (at.z - g_last.z) / dt);
        const float k = cammotion::part(dt, 0.08f);
        if (game::dist(at, g_last) < 3.f + 500.f * dt)  // not a teleport
            g_real = game::vec(g_real.x + (r.x - g_real.x) * k, g_real.y + (r.y - g_real.y) * k, g_real.z + (r.z - g_real.z) * k);
    }
    g_last = g_pos = at;
    if (now >= g_nextHold) {
        g_nextHold = now + 0.25;
        holdSolid();
    }
    const auto turn = [](float to, float from) { return std::remainder(to - from, 6.28318531f); };
    const float nose = g_tilt ? std::max(-1.2f, std::min(1.2f, turn(pitch, 0.f))) : 0.f;
    const Vector3 is = ENTITY::GET_ENTITY_ROTATION(g_ent, 2);
    const float dx = turn(nose, toRad(is.x)), dy = turn(0.f, toRad(is.y)), dz = turn(yaw, toRad(is.z));
    if (std::fabs(dx) > 0.004f || std::fabs(dy) > 0.004f || std::fabs(dz) > 0.004f) {
        const float k = cammotion::part(dt, 0.08f), unit = 1.f / toRad(1.f);
        ENTITY::SET_ENTITY_ROTATION(g_ent, game::vec((toRad(is.x) + dx * k) * unit, (toRad(is.y) + dy * k) * unit, (toRad(is.z) + dz * k) * unit), 2, TRUE);
    }
    ENTITY::SET_ENTITY_VELOCITY(g_ent, v);  // last: turning it can take its speed
    if (now >= g_nextAlpha) {
        g_nextAlpha = now + 0.5;
        vehicles::shield(g_ent, true);
        ENTITY::SET_ENTITY_INVINCIBLE(g_ped, TRUE);
    }
}

void fly(double now, float dt) {
    // Something else moved it (a teleport, a bookmark, a script): carry on from there.
    Vector3 at = game::coords(g_ent);
    const float off = game::dist(at, g_last);
    if (off > 3.0f) g_pos = at;

    Vector3 gr = CAM::GET_GAMEPLAY_CAM_ROT(2);
    const float yaw = toRad(gr.z), pitch = toRad(gr.x);
    float fwd = 0, side = 0, up = 0;
    // The menu doesn't use these keys or the sticks, so you can fly with it open (not while typing in it).
    if (!ui::textInputActive()) {
        fwd += (ui::keyDown('W') ? 1.f : 0.f) - (ui::keyDown('S') ? 1.f : 0.f);
        side += (ui::keyDown('D') ? 1.f : 0.f) - (ui::keyDown('A') ? 1.f : 0.f);
        up += ((ui::keyDown(VK_SPACE) || ui::keyDown('E')) ? 1.f : 0.f) - ((ui::keyDown(VK_CONTROL) || ui::keyDown('Q')) ? 1.f : 0.f);
    }
    if (fwd != 0.f || side != 0.f || up != 0.f) g_onPad = false;
    util::Pad pad;
    if (util::padState(&pad)) {
        float px, py;
        cammotion::stick(float(pad.lx) / 32767.f, float(pad.ly) / 32767.f, 0.16f, &px, &py);
        fwd += py;
        side += px;
        const float lift = float(pad.rightTrigger) / 255.f - float(pad.leftTrigger) / 255.f;
        if (px != 0.f || py != 0.f || lift != 0.f || pad.buttons) g_onPad = true;
        up += lift;
    }
    fwd = std::max(-1.f, std::min(1.f, fwd));
    side = std::max(-1.f, std::min(1.f, side));
    up = std::max(-1.f, std::min(1.f, up));
    const float mult = (ui::keyDown(VK_SHIFT) ? 4.f : 1.f) * (ui::keyDown(VK_MENU) ? 0.25f : 1.f) * g_fast;
    const float v = 10.f * speed() * mult;
    const float tau = std::max(cammotion::flyTau(camfeel::smoothing()), g_solid ? 0.25f : 0.f);  // a car has some weight
    dt = g_rig.step(dt);
    // Forward follows where the camera looks (pitch included), strafing stays level.
    const Vector3 f = game::vec(-std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), std::sin(pitch));
    const Vector3 r = game::vec(std::cos(yaw), std::sin(yaw), 0.f);
    g_pos.x += g_rig.x.step((f.x * fwd + r.x * side) * v, dt, tau);
    g_pos.y += g_rig.y.step((f.y * fwd + r.y * side) * v, dt, tau);
    g_pos.z += g_rig.z.step((f.z * fwd + up) * v, dt, tau);

    if (g_solid) return flySolid(now, dt, at, yaw, pitch);

    // Only what changes: placing a vehicle, freezing it and taking its collision make the game work out its physics again each time.
    const bool pushed = off > 0.02f;  // something else moved it
    if (now >= g_nextHold || pushed) {
        g_nextHold = now + 0.25;
        ENTITY::FREEZE_ENTITY_POSITION(g_ent, TRUE);
        ENTITY::SET_ENTITY_COLLISION(g_ent, FALSE, FALSE, FALSE);
    }
    // SET_ENTITY_COORDS, as the freecam's no-clip fallback (tested in game); _NO_OFFSET didn't move you.
    if (!g_isPut || pushed || game::dist(g_pos, g_put) > 0.001f) {
        game::teleport(g_ent, g_pos);
        g_put = g_pos;
        g_last = game::coords(g_ent);  // where the game says it is now, so a pivot offset isn't taken for a teleport
    }
    if (!g_isPut || pushed || std::fabs(yaw - g_putYaw) > 0.0005f) {
        ENTITY::SET_ENTITY_HEADING(g_ent, yaw);
        g_putYaw = yaw;
    }
    g_isPut = true;
    if (!g_logged && (fwd != 0 || side != 0 || up != 0)) {  // once per session: does moving work?
        g_logged = true;
        util::log("noclip: moving: wanted %.1f %.1f %.1f, now at %.1f %.1f %.1f (was %.1f %.1f %.1f)", g_pos.x, g_pos.y,
                  g_pos.z, g_last.x, g_last.y, g_last.z, at.x, at.y, at.z);
    }
    if (now >= g_nextAlpha) {  // game scripts can reset these; cheap to put back twice a second
        g_nextAlpha = now + 0.5;
        setAlpha(g_ent);
        ENTITY::SET_ENTITY_INVINCIBLE(g_ent, TRUE);
        if (g_ped.valid()) {
            setAlpha(g_ped);
            ENTITY::SET_ENTITY_INVINCIBLE(g_ped, TRUE);
        }
    }
}
}  // namespace

bool active() { return g_on; }
// Whose the speed keys are is settled here for the whole frame: Noclip starting, the menu or an addon letting go of the
// keyboard in the middle of it doesn't give one press to a shortcut and to the speed.
void beginFrame() {
    // An addon that keeps the keyboard gets its own hotkeys on them, as it was promised (ADDONS.md).
    const bool mine = g_on && !ui::isOpen() && !input::keyboardCaptured();
    for (SpeedKey& k : g_owns) k = {};
    if (!mine) return;
    // Not the keys that end Noclip or open the menu, if you put those on Num + / Num -: they must work while flying. The two
    // hotkeys come first: with Num - picked for Faster, it only makes you faster.
    const int noclip = ui::hotkey(ui::Hotkey::Noclip), car = ui::hotkey(ui::Hotkey::FlyingCar), menu = ui::hotkey(ui::Hotkey::Menu);
    int n = 0;
    for (const SpeedKey& k : {SpeedKey{ui::hotkey(ui::Hotkey::NoclipFaster), 1}, SpeedKey{ui::hotkey(ui::Hotkey::NoclipSlower), -1},
                              SpeedKey{VK_ADD, 1}, SpeedKey{VK_SUBTRACT, -1}})
        if (k.vk && k.vk != noclip && k.vk != car && k.vk != menu && !ownsKey(k.vk)) g_owns[n++] = k;
}
bool ownsKey(int vk) {
    for (const SpeedKey& k : g_owns)
        if (vk && k.vk == vk) return true;
    return false;
}

void setActive(bool on) {
    if (on && freecam::active()) {
        g_want = false;
        return util::notify("Turn the freecam off first");
    }
    g_want = on;
    if (on) g_wantSolid = false;
}
void setSolid(bool on) {
    if (on && freecam::active()) {
        g_wantSolid = false;
        return util::notify("Turn the freecam off first");
    }
    g_wantSolid = on;
    if (on) g_want = false;
}
bool solid() { return g_on && g_solid; }

void off() {
    g_want = g_wantSolid = false;
    stop();
}

void solidRows(ui::Menu& m) {
    loadPrefs();
    m.toggle("Flying Car", &g_wantSolid,
             "Fly the vehicle you drive with Noclip's controls, but solid: it hits things and takes no damage. Switch it off and it "
             "keeps its speed. It points where the camera looks, like a plane. WASD moves, Space / Ctrl up and down, Shift fast. Controller: L2 / R2 down and up, R1 "
             "fast, L1 slow, hold Circle to stop.",
             [] { setSolid(g_wantSolid); })
        .noSave()
        .real("Flying Car Speed", &g_speeds[1], 0.1f, 10.0f, 0.5f, "%.1fx", "Base speed 10 m/s (36 km/h) times this. R1 or Shift x4, L1 or Alt x0.25. D-pad up and down change it while flying.", [] { savePrefs(); })
        .toggle("Nose Follows Camera", &g_tilt, "The vehicle points where the camera looks, up and down too, so it climbs and dives like a plane. Off: it stays level.", [] { savePrefs(); });
    settingsm::hotkeyRow(m, ui::Hotkey::FlyingCar, "Flying Car Hotkey");
    settingsm::hotkeyRow(m, ui::Hotkey::NoclipFaster, "Noclip Faster Hotkey");  // the same two keys as Noclip's
    settingsm::hotkeyRow(m, ui::Hotkey::NoclipSlower, "Noclip Slower Hotkey");
}

void toggleRow(ui::Menu& m) {
    loadPrefs();
    m.toggle("Noclip", &g_want,
             "Fly through anything, on foot or in a vehicle. WASD moves where you look, Space / Ctrl up and down, "
             "Shift fast. Controller: L2 / R2 down and up, R1 fast, L1 slow, hold Circle to stop. Turn it off to drop where you are.",
             [] { setActive(g_want); })
        .noSave()  // never switched on by itself at a game start (Remember Options)
        .real("Noclip Speed", &g_speeds[0], 0.1f, 10.0f, 0.1f, "%.1fx", "Base speed 10 m/s times this. Shift x4, Alt x0.25. Two hotkeys below, or Num + / Num -, change it while flying.", [] { savePrefs(); })
        .integer("Noclip Transparency", &g_transp, 0, 100, 10, "%d%%", "How see-through you and your vehicle are while flying. 0: solid.", [] {
            savePrefs();
            if (g_on) g_nextAlpha = 0;
        });
    settingsm::hotkeyRow(m, ui::Hotkey::Noclip, "Noclip Hotkey");
    settingsm::hotkeyRow(m, ui::Hotkey::NoclipFaster, "Noclip Faster Hotkey");
    m.markNew("0.15.0");
    settingsm::hotkeyRow(m, ui::Hotkey::NoclipSlower, "Noclip Slower Hotkey");
    m.markNew("0.15.0");
}

void tick(double now, float dt) {
    static const bool s_unloadHandler = util::onPluginUnload(&unloadNow);
    (void)s_unloadHandler;
    if (ui::hotkeyPressed(ui::Hotkey::Noclip)) {
        setActive(!g_want);
        if (!freecam::active()) util::notify(g_want ? "Noclip on" : "Noclip off");
    }
    if (ui::hotkeyPressed(ui::Hotkey::FlyingCar)) {
        const bool was = g_wantSolid;
        setSolid(!was);
        if (was) util::notify("Flying Car off");
        else if (g_wantSolid && driving(game::vehicle(), game::me())) util::notify("Flying Car on");  // start() says why not
    }
    if ((g_want || g_wantSolid) && freecam::active()) {  // the freecam (or Ghost Observer) took over
        util::notify(g_want ? "Noclip off: the freecam is on" : "Flying Car off: the freecam is on");
        g_want = g_wantSolid = false;
    }
    endLanding(now);
    if (now >= g_saveAt) saveSpeed();
    if (g_on && (g_solid ? !g_wantSolid : !g_want)) stop();  // also from one to the other
    if ((g_want || g_wantSolid) && !g_on) start();
    if (!g_on) return;

    Ped me = game::me();
    if (!me.valid()) return;
    if (ENTITY::IS_ENTITY_DEAD(me)) return off();
    // You got into or out of a vehicle (spawned inside one, switched character): fly the new one.
    Vehicle v = game::vehicle();
    if (g_solid && !driving(v, me)) {
        util::notify("Flying Car off");
        return off();
    }
    Entity want = v.valid() ? v : me;
    if (want != g_ent || !game::exists(g_ent)) {
        letGo();
        if (v.valid()) grab(v, me);
        else grab(me, Ped{});
    }
    speedKeys(now);
    const flightpad::Flight f = g_flying.read(now);
    if (f.step) stepSpeed(f.step, now);
    g_fast = f.fast;
    if (f.leave) {
        util::notify(g_solid ? "Flying Car off" : "Noclip off");
        return off();
    }
    flightpad::keep();
    pads::block(VH_BLOCK_KEYBOARD | (ui::isOpen() ? VH_BLOCK_PAD_NAV : 0));  // WASD must not walk or drive
    pads::keepCameraPad(false);  // 0.12.0: nor the left stick and triggers; the right stick still turns the game's camera
    fly(now, dt);
}

void drawHud() {
    if (!g_on || ui::hidden() || ui::isOpen()) return;
    std::string keys;  // "[.] faster  [,] slower", or the numpad's when they have none
    if (const int vk = ui::hotkey(ui::Hotkey::NoclipFaster)) keys = "[" + ui::keyName(vk) + "] faster  ";
    if (const int vk = ui::hotkey(ui::Hotkey::NoclipSlower)) keys += "[" + ui::keyName(vk) + "] slower  ";
    if (keys.empty()) keys = "Num +/- speed  ";
    std::string s;
    if (g_onPad) {
        s = util::fmt(i18n::tr(g_solid ? "FLYING CAR   %.1fx   |   Sticks: fly   L2 / R2: down / up   R1: fast   L1: slow   Up / Down: speed   Hold %s: exit"
                                       : "NOCLIP   %.1fx   |   Sticks: fly   L2 / R2: down / up   R1: fast   L1: slow   Up / Down: speed   Hold %s: exit").c_str(),
                      speed(), "Circle");
    } else {
        s = util::fmt("%s   speed %.1fx   |   WASD move  Space/Ctrl up/down  %sShift fast  Alt slow", g_solid ? "FLYING CAR" : "NOCLIP", speed(), keys.c_str());
        if (const int vk = ui::hotkey(g_solid ? ui::Hotkey::FlyingCar : ui::Hotkey::Noclip)) s += "  " + ui::keyName(vk) + " exit";
    }
    float w = float(util::utf8Len(s)) * 0.0125f * 0.56f / ui::winAspect() + ui::PX(24);
    ui::rect(0.5f - w * 0.5f, 0.955f, w, ui::PY(24), 0x0A0713B0);
    ui::rect(0.5f - w * 0.5f, 0.955f, w, ui::PY(2), ui::accent());
    ui::text(s, 0.5f, 0.955f + ui::PY(13), 0.0125f, 0xE9E4F5FF, 1);
}

void recoverAfterReload() {
    util::Ini ini;
    if (!ini.load(util::dataDir() + kStateFile) || ini.geti("noclip_active", 0) == 0) return;
    // Unloaded (hot reload or crash) while flying: give back collision, movement and full opacity.
    Ped me = game::me();
    Vehicle v = game::vehicle();
    if (v.valid()) {
        release(v, false);
        ENTITY::SET_ENTITY_HAS_GRAVITY(v, TRUE);  // Flying Car
        vehicles::shield(v, false);
    }
    if (me.valid()) {
        release(me, true);
        if (!player::state().god) ENTITY::SET_ENTITY_INVINCIBLE(me, FALSE);
    }
    saveState(false);
    util::log("recovered after an unload during noclip");
}
}  // namespace noclip
