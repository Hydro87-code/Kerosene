// Kerosene - the controller while Noclip flies you: all of it is the flight's, none of it the game's.
//
// The pad stubs already keep the pad from the game (pads::keepCameraPad), but a native controls mod (native_input.dll) hands
// the game the buttons another way. So the game's actions are switched off by name as well, every frame: the open menu's
// (ui::gameActionsOff, with whatever the game itself has on the d-pad) and the ones below. An action this game build doesn't
// have is simply one that nothing happens for. The right stick keeps turning the game's camera; Options stays the pause menu.
#include "kerosene.h"

#include "control_actions.h"

#include <unordered_set>
#include <vector>

namespace flightpad {
namespace {
// Square, Triangle, L1, R1, L3, R3 and the touchpad.
const char* const kButtons[] = {
    "INPUT_JUMP", "INPUT_ENTER", "INPUT_COVER", "INPUT_RELOAD", "INPUT_DIVE", "INPUT_DUCK", "INPUT_PICKUP", "INPUT_TALK",
    "INPUT_DETONATE", "INPUT_SPECIAL_ABILITY", "INPUT_CHARACTER_WHEEL", "INPUT_NEXT_CAMERA", "INPUT_CONTEXT",
    "INPUT_CONTEXT_SECONDARY", "INPUT_CONTEXT_A", "INPUT_CONTEXT_B", "INPUT_CONTEXT_ACTION", "INPUT_INTERACT_LOCKON_Y",
    "INPUT_INTERACT_OPTION1", "INPUT_INTERACT_OPTION2", "INPUT_LOOT", "INPUT_LOOT2", "INPUT_PICKUP_CARRIABLE",
    "INPUT_OPEN_WHEEL_MENU", "INPUT_QUICK_USE_ITEM", "INPUT_NEXT_WEAPON", "INPUT_PREV_WEAPON", "INPUT_TOGGLE_HOLSTER",
    "INPUT_SWITCH_SHOULDER", "INPUT_WEAPON_SPECIAL", "INPUT_WEAPON_SPECIAL_TWO", "INPUT_MELEE_ATTACK_LIGHT",
    "INPUT_MELEE_ATTACK_HEAVY", "INPUT_MELEE_GRAPPLE", "INPUT_VEH_EXIT", "INPUT_VEH_DUCK", "INPUT_VEH_HORN",
    "INPUT_VEH_HANDBRAKE", "INPUT_VEH_JUMP", "INPUT_VEH_CIN_CAM", "INPUT_VEH_SELECT_NEXT_WEAPON", "INPUT_VEH_GRAPPLING_HOOK",
    "INPUT_PARACHUTE_DETACH", "INPUT_PARACHUTE_SMOKE", "INPUT_FRONTEND_LB", "INPUT_FRONTEND_RB",
};
// Flying: the rest of them, the triggers, the left stick and the phone too.
const char* const kFlight[] = {
    // the phone, the wheels and the HUD
    "INPUT_PHONE", "INPUT_PHONE_CAMERA", "INPUT_PHONE_NOTIFICATION_ACCEPT", "INPUT_CELLPHONE_OPTION",
    "INPUT_CELLPHONE_EXTRA_OPTION", "INPUT_CELLPHONE_SELECT", "INPUT_CELLPHONE_CANCEL", "INPUT_CELLPHONE_UP",
    "INPUT_CELLPHONE_DOWN", "INPUT_CELLPHONE_LEFT", "INPUT_CELLPHONE_RIGHT", "INPUT_SWITCH_CHARACTER", "INPUT_HUD_SPECIAL",
    "INPUT_REVEAL_HUD", "INPUT_EXPAND_RADAR", "INPUT_SELECT_RADAR_MODE", "INPUT_MULTIPLAYER_INFO", "INPUT_PLAYER_MENU",
    "INPUT_OPEN_EMOTE_WHEEL", "INPUT_EMOTE_ACTION", "INPUT_EMOTE_GREET", "INPUT_EMOTE_COMM", "INPUT_DYNAMIC_SCENARIO",
    "INPUT_SELECT_ITEM_WHEEL", "INPUT_SELECT_NEXT_WHEEL", "INPUT_QUICK_EQUIP_ITEM", "INPUT_MAP",
    // on foot
    "INPUT_MOVE_LR", "INPUT_MOVE_UD", "INPUT_SPRINT", "INPUT_ATTACK", "INPUT_ATTACK2", "INPUT_AIM", "INPUT_ACCURATE_AIM",
    "INPUT_LOOK_BEHIND", "INPUT_THROW", "INPUT_THROW_GRENADE", "INPUT_MELEE_ATTACK", "INPUT_MELEE_BLOCK",
    "INPUT_MELEE_COUNTER", "INPUT_MELEE_GRAPPLE_ATTACK", "INPUT_ARREST", "INPUT_SURRENDER", "INPUT_SHOVE", "INPUT_CATCH",
    "INPUT_CATCH_HOLD", "INPUT_DROP", "INPUT_DROP_WEAPON", "INPUT_SELECT_WEAPON", "INPUT_SELECT_NEXT_WEAPON",
    "INPUT_SELECT_PREV_WEAPON", "INPUT_SWITCH_FIRING_MODE", "INPUT_LOOT3", "INPUT_LOOT_AMMO", "INPUT_PICKUP_CARRIABLE2",
    "INPUT_CONTEXT_X", "INPUT_CONTEXT_Y", "INPUT_INTERACT_POS", "INPUT_INTERACT_NEG", "INPUT_INTERACT_LOCKON",
    "INPUT_INTERACT_LOCKON_POS", "INPUT_INTERACT_LOCKON_NEG", "INPUT_INTERACT_LOCKON_ROB", "INPUT_INTERACT_LOCKON_A",
    // in a vehicle
    "INPUT_VEH_ACCELERATE", "INPUT_VEH_BRAKE", "INPUT_VEH_MOVE_LR", "INPUT_VEH_MOVE_UD", "INPUT_VEH_AIM", "INPUT_VEH_ATTACK",
    "INPUT_VEH_ATTACK2", "INPUT_VEH_PASSENGER_AIM", "INPUT_VEH_PASSENGER_ATTACK", "INPUT_VEH_LOOK_BEHIND",
    "INPUT_VEH_RADIO_WHEEL", "INPUT_VEH_HEADLIGHT", "INPUT_VEH_ROOF", "INPUT_VEH_SHUFFLE", "INPUT_VEH_DROP_PROJECTILE",
    "INPUT_VEH_NEXT_RADIO", "INPUT_VEH_PREV_RADIO", "INPUT_VEH_SELECT_PREV_WEAPON", "INPUT_VEH_TOGGLE_HOLSTER",
    "INPUT_VEH_OPEN_VEHICLE_MENU", "INPUT_VEH_FLY_THROTTLE_UP", "INPUT_VEH_FLY_THROTTLE_DOWN", "INPUT_VEH_FLY_YAW_LEFT",
    "INPUT_VEH_FLY_YAW_RIGHT", "INPUT_VEH_FLY_ROLL_LR", "INPUT_VEH_FLY_PITCH_UD", "INPUT_VEH_FLY_ATTACK",
    "INPUT_VEH_FLY_SELECT_NEXT_WEAPON", "INPUT_VEH_FLY_VERTICAL_FLIGHT_MODE", "INPUT_VEH_PLANE_THROTTLE_UP",
    "INPUT_VEH_PLANE_THROTTLE_DOWN", "INPUT_PARACHUTE_DEPLOY", "INPUT_PARACHUTE_PRECISION_LANDING",
    // what the game's scripts listen to
    "INPUT_SCRIPT_LB", "INPUT_SCRIPT_RB", "INPUT_SCRIPT_LT", "INPUT_SCRIPT_RT", "INPUT_SCRIPT_LS", "INPUT_SCRIPT_RS",
    "INPUT_SCRIPT_RUP", "INPUT_SCRIPT_RLEFT", "INPUT_SCRIPT_RDOWN", "INPUT_SCRIPT_RRIGHT", "INPUT_SCRIPT_SELECT",
};

// Whatever else the game has on the controller's buttons (a turret, a mounted gun, the weapon wheel, under names not listed here)
// comes from its own table of actions. The menus' uses of them stay, and the right stick's.
std::vector<uint32_t> g_more;
bool findMore() {  // true: not the same as before
    if (getGameVersion() != KEROSENE_GAME_BUILD) return false;
    static std::unordered_set<uint32_t> known, buttons, spare, menus;
    if (known.empty()) {
        for (const char* n : kButtons) known.insert(util::joaat(n));
        for (const char* n : kFlight) known.insert(util::joaat(n));
        // One or more names for each button: L1, R1, L2, R2, L3, R3, the d-pad, Square, Triangle, Cross and Circle.
        for (const char* n : {"INPUT_ATTACK", "INPUT_VEH_ATTACK", "INPUT_VEH_PASSENGER_ATTACK", "INPUT_VEH_FLY_ATTACK", "INPUT_AIM", "INPUT_VEH_AIM",
                              "INPUT_VEH_ACCELERATE", "INPUT_VEH_BRAKE", "INPUT_FRONTEND_LB", "INPUT_FRONTEND_RB", "INPUT_SCRIPT_LB", "INPUT_SCRIPT_RB",
                              "INPUT_SCRIPT_LT", "INPUT_SCRIPT_RT", "INPUT_SCRIPT_LS", "INPUT_SCRIPT_RS", "INPUT_OPEN_WHEEL_MENU", "INPUT_COVER",
                              "INPUT_FRONTEND_UP", "INPUT_FRONTEND_DOWN", "INPUT_FRONTEND_LEFT", "INPUT_FRONTEND_RIGHT", "INPUT_SCRIPT_PAD_UP",
                              "INPUT_SCRIPT_PAD_DOWN", "INPUT_SCRIPT_PAD_LEFT", "INPUT_SCRIPT_PAD_RIGHT", "INPUT_CELLPHONE_UP", "INPUT_CELLPHONE_DOWN",
                              "INPUT_SCRIPT_RUP", "INPUT_SCRIPT_RDOWN", "INPUT_SCRIPT_RLEFT", "INPUT_SCRIPT_RRIGHT", "INPUT_JUMP", "INPUT_SPRINT",
                              "INPUT_ENTER", "INPUT_RELOAD", "INPUT_VEH_HORN", "INPUT_VEH_EXIT"}) buttons.insert(util::joaat(n));
        for (const char* n : {"INPUT_LOOK_LR", "INPUT_LOOK_UD", "INPUT_VEH_LOOK_LR", "INPUT_VEH_LOOK_UD", "INPUT_FRONTEND_PAUSE"}) spare.insert(util::joaat(n));
        for (const char* n : {"INPUT_CURSOR_ACCEPT", "INPUT_FRONTEND_ACCEPT", "INPUT_FRONTEND_RT", "INPUT_FRONTEND_LT", "INPUT_GAME_MENU_ACCEPT"})
            menus.insert(util::joaat(n));
    }
    std::vector<uint32_t> found;
    for (uint32_t h : control_actions::sharing(uint64_t(reinterpret_cast<uintptr_t>(getGameBase())), ui::readGame, known, buttons,
                                                 ui::actionsOff().field, spare))
        if (!menus.count(h)) found.push_back(h);
    if (found == g_more) return false;
    g_more = std::move(found);
    static bool s_said = false;
    if (s_said) return true;
    s_said = true;
    std::string said;
    for (uint32_t h : g_more) said += util::fmt(known.count(h) ? " %08X" : " %08X*", h);  // *: not among the names
    util::log("noclip: %zu of the game's actions are on the controller's buttons:%s", g_more.size(), said.c_str());
    return true;
}

// All of them, each once, without the ones the open menu's list has (that goes too) or the game has on nothing.
std::vector<uint32_t> g_all;
void listAll() {
    const ui::ActionsOff& menu = ui::actionsOff();
    std::unordered_set<uint32_t> have = menu.has;
    g_all.clear();
    auto add = [&](uint32_t h) { if (menu.works(h) && have.insert(h).second) g_all.push_back(h); };
    for (const char* n : kButtons) add(util::joaat(n));
    for (const char* n : kFlight) add(util::joaat(n));
    for (uint32_t h : g_more) add(h);
    util::log("noclip: %zu of the game's actions go off each frame, and the menu's %zu", g_all.size(), menu.list.size());
}

bool g_on = false;        // the game's weapons are off now
bool g_keep = false;      // asked for this frame
bool g_kept = false;      // and in the last one
WORD g_heldAtEnd = 0;     // buttons held when it ended: not the game's until let go
double g_tailUntil = 0, g_tailMost = 0;
constexpr WORD kUp = 0x0001, kDown = 0x0002, kL1 = 0x0100, kR1 = 0x0200, kCircle = 0x2000;
constexpr double kLeaveHold = 0.5;
}  // namespace

void keep() { g_keep = true; }
bool on() { return g_on; }

void tick(double now) {
    util::Pad pad;
    g_on = false;
    static bool s_look = false;
    if (g_keep) {
        if (!g_kept) s_look = true;  // it just started: bindings may have changed
        g_kept = true;
    } else if (g_kept) {  // it just ended: Circle held to leave, or a trigger, mustn't become a punch or a shot
        g_kept = false;
        g_heldAtEnd = util::padState(&pad) ? pad.buttons : WORD(0);
        g_tailUntil = now + 0.25;
        g_tailMost = now + 2.0;  // a release that never arrives doesn't keep them for good
    } else if (g_heldAtEnd || now < g_tailUntil) {
        g_heldAtEnd = util::padState(&pad) && now < g_tailMost ? WORD(g_heldAtEnd & pad.buttons) : WORD(0);
        if (!g_heldAtEnd && now >= g_tailUntil) return;
    } else {
        return;
    }
    g_keep = false;
    g_on = true;
    pads::block(VH_BLOCK_PAD_NAV);
    blockGameInput(VH_BLOCK_MOUSE);  // clicks and the wheel: moving the mouse still turns the camera
    PLAYER::DISABLE_PLAYER_FIRING(static_cast<Any>(game::player()), TRUE);
    if (!ui::gameActionsOff(now)) return;  // settings.ini menu_control_actions=0
    static int s_looks = -1;
    static double s_next = 0;  // what's on the buttons can change in flight (into a vehicle, from keyboard to controller)
    if (s_look || now >= s_next) s_look |= findMore(), s_next = now + 5.0;
    if (s_look || s_looks != ui::actionsOff().looks) listAll(), s_looks = ui::actionsOff().looks, s_look = false;
    perflog::Timer t("noclip actions off");
    for (uint32_t h : g_all) PAD::DISABLE_CONTROL_ACTION(0, h, FALSE);
}

Flight Flying::read(double now) {
    Flight f;
    util::Pad pad;
    const WORD b = util::padState(&pad) ? pad.buttons : WORD(0);
    if (ui::isOpen() || ui::textInputActive() || ui::capturingKey() || input::keyboardCaptured()) {
        swallow_ = b, was_ = b, leaveAt_ = 0, dir_ = 0, menu_ = true;
        return f;
    }
    if (menu_) swallow_ = b, menu_ = false;  // the press that closed the menu, and all that's held with it: nothing here until let go
    swallow_ &= b;
    const WORD on = WORD(b & ~swallow_);
    if (on & kR1) f.fast *= 4.f;
    if (on & kL1) f.fast *= 0.25f;
    // The speed: a press is a step, held it repeats. Not a d-pad press that's part of a shortcut (RB + Left opens the menu).
    const int dir = (on & kUp) ? 1 : (on & kDown) ? -1 : 0;
    if (dir && dir != dir_) f.step = dir, next_ = now + 0.4;
    else if (dir && now >= next_) f.step = dir, next_ = now + 0.1;
    dir_ = dir;
    if (!(on & kCircle)) leaveAt_ = 0;
    else if (!(was_ & kCircle) || !leaveAt_) leaveAt_ = now + kLeaveHold;
    else if (now >= leaveAt_) f.leave = true, leaveAt_ = 0, swallow_ |= kCircle;
    was_ = b;
    return f;
}
void Flying::begin() {
    util::Pad pad;
    *this = Flying{};
    swallow_ = util::padState(&pad) ? pad.buttons : WORD(0);
}
}  // namespace flightpad
