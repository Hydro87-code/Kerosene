// Kerosene - the names of the game's vehicle pictures (vpreview.cpp; tools/ps5_pictures.cpp makes the PS5 build's files of them).
#pragma once
#include <string>
#include <utility>

namespace picture_names {

// The game's picture names that aren't GRID_SML_L_VEH_<MODEL> (research/vehicles/PICTURES.md): spelled with an
// underscore, or only as one of the model's presets.
inline const std::pair<const char*, const char*> kNames[] = {
    {"cometretro", "GRID_SML_L_VEH_COMET_RETRO"},
    {"italirsx", "GRID_SML_L_VEH_ITALI_RSX"},
    {"wymankitcar", "GRID_SML_L_VEH_WYMAN_KITCAR"},
    {"216cstreamer", "GRID_SML_L_VEH_216C_STREAMER"},
    {"comet7", "GRID_SML_L_VEH_COMET7_EXCON_MOTEL_SALTON_PRESET1"},
    {"gauntlet5", "GRID_SML_L_VEH_GAUNTLET5_EXCON_SHIPPINGCONTAINER_PRESET1"},
    {"tulip2", "GRID_SML_L_VEH_TULIP2_CMP_S4S_IMPORTGARAGE_PRESET01"},
    {"baller8", "GRID_SML_L_VEH_BALLER8_UNIQUE_WASHINGTONBEACH_BLACK_PRESET1"},
    {"coastguard", "GRID_SML_L_VEH_COASTGUARD_POLICE"},
    {"polmav", "GRID_SML_L_VEH_POLMAV_UNIQUE_POLICESPECIAL_PRESET1"},
    {"digger", "GRID_SML_L_VEH_DIGGER_BUCKET"},
    {"taco", "GRID_SML_L_VEH_TACO_TRUCK"},
    {"inflatableflamingo", "GRID_SML_L_VEH_FLAMINGO"},  // 0.14.2: from afkarxyz's #151 (279 of 327 vehicles)
};
inline std::string textureName(const std::string& model) {
    for (const auto& [m, n] : kNames)
        if (model == m) return n;
    std::string up = "GRID_SML_L_VEH_";
    for (char c : model) up += char(c >= 'a' && c <= 'z' ? c - 32 : c);
    return up;
}

}  // namespace picture_names
