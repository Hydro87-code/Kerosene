// Kerosene for PS5: the controller while you fly (Noclip, the freecam, Spooner Mode).
//
// The whole pad belongs to the flight: the phone, weapons, cover, the character wheel, getting out of a car, driving and
// everything else of the game's is off until it ends, so every button is free. The loader keeps the d-pad, Cross and Circle
// from the game itself (VH_BLOCK_PAD_NAV); it has no call for the other buttons, the sticks and the triggers, and the game
// has no "every control off", so what those do is turned off by name, every frame. An action a game build doesn't have is
// simply one that nothing happens for. The right stick keeps turning the game's camera where the flight looks through it,
// and Options stays the pause menu.
#include "kerosene.h"

#ifdef KEROSENE_PS5
#include <array>
#include <iterator>

namespace ps5 {
namespace {
// What the open menu turns off as well: Square, Triangle, L1, R1, L3, R3 and the touchpad (the d-pad, Cross and Circle are
// the loader's to keep).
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
const char* const kLook[] = {"INPUT_LOOK_LR", "INPUT_LOOK_UD", "INPUT_VEH_CINEMATIC_LR", "INPUT_VEH_CINEMATIC_UD"};

template <size_t N> void off(const char* const (&names)[N]) {
    static uint32_t s_hash[N];  // one for each list: they're three types only while their lengths differ
    static const char* const* s_of = nullptr;
    if (s_of != names) {
        s_of = names;
        for (size_t i = 0; i < N; ++i) s_hash[i] = util::joaat(names[i]);
    }
    for (uint32_t h : s_hash) PAD::DISABLE_CONTROL_ACTION(0, h, FALSE);
}
static_assert(std::size(kButtons) != std::size(kFlight) && std::size(kLook) != std::size(kButtons));

bool canTurnOff() { return game::nativeOk(0xF863094301664992ull); }

bool g_keep = false, g_keepLook = false;  // asked for this frame (keepPad)
bool g_kept = false;                      // and in the last one
WORD g_heldAtEnd = 0;                     // buttons held when it ended: theirs until let go
double g_tailUntil = 0;
constexpr WORD kUp = 0x0001, kDown = 0x0002, kLeft = 0x0004, kRight = 0x0008, kL1 = 0x0100, kR1 = 0x0200, kCircle = 0x2000;
constexpr double kLeaveHold = 0.5;
}  // namespace

void menuActionsOff() {
    if (canTurnOff()) off(kButtons);
}

// By name, not at the pad: that would take Cross (the handbrake) along with the d-pad.
void drivingOff(unsigned buttons) {
    if (!buttons || !canTurnOff()) return;
    static const struct { unsigned bit; const char* names[8]; } kOf[] = {
        {0x800, {"INPUT_VEH_SELECT_NEXT_WEAPON", "INPUT_VEH_DUCK", "INPUT_VEH_AIM", "INPUT_VEH_ATTACK", "INPUT_NEXT_WEAPON", "INPUT_FRONTEND_RB", "INPUT_SCRIPT_RB"}},
        {0x400, {"INPUT_VEH_SELECT_PREV_WEAPON", "INPUT_OPEN_WHEEL_MENU", "INPUT_VEH_RADIO_WHEEL", "INPUT_PREV_WEAPON", "INPUT_FRONTEND_LB", "INPUT_SCRIPT_LB"}},
        {0x40, {"INPUT_PHONE", "INPUT_CELLPHONE_UP", "INPUT_SCRIPT_PAD_UP"}},
        {0x80, {"INPUT_CHARACTER_WHEEL", "INPUT_CELLPHONE_DOWN", "INPUT_SCRIPT_PAD_DOWN", "INPUT_EXPAND_RADAR", "INPUT_REVEAL_HUD"}},
        {0x100, {"INPUT_VEH_RADIO_WHEEL", "INPUT_VEH_PREV_RADIO", "INPUT_CELLPHONE_LEFT", "INPUT_SCRIPT_PAD_LEFT"}},
        {0x200, {"INPUT_VEH_HEADLIGHT", "INPUT_VEH_NEXT_RADIO", "INPUT_VEH_ROOF", "INPUT_CELLPHONE_RIGHT", "INPUT_SCRIPT_PAD_RIGHT", "INPUT_CONTEXT"}},
        {0x8, {"INPUT_VEH_CIN_CAM", "INPUT_VEH_MELEE_HOLD", "INPUT_VEH_DUCK", "INPUT_CELLPHONE_CANCEL", "INPUT_SCRIPT_RRIGHT"}},
        {0x10, {"INPUT_VEH_DUCK", "INPUT_VEH_HOTWIRE_LEFT", "INPUT_CELLPHONE_EXTRA_OPTION", "INPUT_VEH_JUMP", "INPUT_SCRIPT_RLEFT"}},
    };
    static const auto s_hash = [] {
        std::array<std::array<uint32_t, 8>, std::size(kOf)> h{};
        for (size_t i = 0; i < h.size(); ++i)
            for (size_t j = 0; j < 8; ++j) h[i][j] = kOf[i].names[j] ? util::joaat(kOf[i].names[j]) : 0;
        return h;
    }();
    for (size_t i = 0; i < s_hash.size(); ++i)
        for (uint32_t h : s_hash[i])
            if (h && (buttons & kOf[i].bit)) PAD::DISABLE_CONTROL_ACTION(0, h, FALSE);
}

void keepPad(bool rightStick) { g_keep = true, g_keepLook = g_keepLook || rightStick; }

void padTick(double now) {
    util::Pad pad;
    if (g_keep) {
        g_kept = true;
    } else if (g_kept) {  // it just ended: Circle held to leave, or a trigger, mustn't become a punch or a shot
        g_kept = false;
        g_heldAtEnd = util::padState(&pad) ? pad.buttons : WORD(0);
        g_tailUntil = now + 0.25;
    } else if (g_heldAtEnd || now < g_tailUntil) {
        g_heldAtEnd = util::padState(&pad) ? WORD(g_heldAtEnd & pad.buttons) : WORD(0);
        if (!g_heldAtEnd && now >= g_tailUntil) return;
    } else {
        return;
    }
    pads::block(VH_BLOCK_PAD_NAV);
    if (canTurnOff()) {
        off(kButtons);
        off(kFlight);
        if (g_keep && g_keepLook) off(kLook);
    }
    PLAYER::DISABLE_PLAYER_FIRING(static_cast<Any>(game::player()), TRUE);
    g_keep = g_keepLook = false;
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
    // The speed: a press is a step, held it repeats. Not a d-pad press that's part of a shortcut (R1 + Left opens the menu).
    const int dir = (on & kUp) ? 1 : (on & kDown) ? -1 : 0;
    if (dir && dir != dir_) f.step = dir, next_ = now + 0.4;
    else if (dir && now >= next_) f.step = dir, next_ = now + 0.1;
    dir_ = dir;
    if (!(on & (kR1 | kL1))) f.zoom = ((on & kLeft) ? 1.f : 0.f) - ((on & kRight) ? 1.f : 0.f);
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
}  // namespace ps5
#endif
