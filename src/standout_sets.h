// Kerosene - which of the game's own categories each standout vehicle is in, as in its Stats > Progress > Vehicles > Standout.
// By preset. Read off three public lists of the game's vehicle log (gameta.gg, heistatlas.com, gtaculture.com), which agree on
// every one. The 5 of the 286 that aren't here aren't in the log.
#pragma once
#include <cstdint>
#include <iterator>

namespace standout {
inline constexpr const char* kSets[] = {
    "Ultra-Luxe", "Street Racer", "Stock Car", "Race Bikes", "Demolition Derby",
    "Mudder", "Donks", "Lowriders", "Hot Rods", "Ripped & Shredded",
    "Retro", "All-Terrain", "DriveShaft Famous", "Chopper", "Topper",
    "Blinged Up", "Girlypop", "Patriot", "Swamp Style", "Leonida Man",
    "Fine Art", "Law & Order", "Clout Chaser", "Pedal Power", "Throwback",
};
struct InSet { uint32_t preset; int set; };
inline constexpr InSet kInSet[] = {
    {0x757C3544, 0},  // 1010 Cheetah
    {0x9F91B4B6, 0},  // Andrew Node's Thrax
    {0x0DB71D5F, 0},  // Atlantic Volatus
    {0x3C230275, 0},  // Avalanche Supervolito
    {0xE53B3054, 0},  // Cellerica Shamal
    {0x2427C93D, 0},  // Dante's Vitello
    {0x6733DE34, 0},  // Diamond Jubilee
    {0xDCFA746E, 0},  // Dolce Vita RSX
    {0x236436BF, 0},  // Dragon Gate Furia
    {0x34980C21, 0},  // Dragonfly Volatus
    {0x0D410244, 0},  // Fatstaks Dubsta
    {0xEAC1E2FC, 0},  // Gentrifier Comet
    {0x6B5CD6BB, 0},  // Honeycomb Emerus
    {0xF9E846DB, 0},  // Mosaic Dibnah
    {0xE7EF6335, 0},  // Preziosa Cheetah
    {0xC40C688D, 0},  // Purple Drank Emerus
    {0x144530D7, 0},  // Raul's Tempesta
    {0xA5871F08, 0},  // Royal Ruby Emerus
    {0x6B8CD4BA, 0},  // Typhoon Squalo
    {0x01CBDEF4, 1},  // Bareback Cypher
    {0x12BEE238, 1},  // Black Widow Emerus
    {0x81836FD3, 1},  // Bloodless Jugular
    {0x53AAEDF4, 1},  // Chameleon Elegy
    {0xB3F46357, 1},  // Drifter Elegy
    {0xF39A8E8F, 1},  // Hornet Growler
    {0xB1C9AB7C, 1},  // Kinetic Dominator
    {0xC632596D, 1},  // Lagoon Schafter
    {0x352265CC, 1},  // Mojito Tempesta
    {0x701F3482, 1},  // Moses' Sultan
    {0x6B2E1A88, 1},  // Nightlight Schafter
    {0x3F809001, 1},  // Pixel Elegy
    {0x56B9D012, 1},  // Tsunami Zorrusso
    {0x1C1470AF, 1},  // Twinstripe Vigero
    {0xCBDEC502, 1},  // Venturas BLVD Elegy
    {0xB5B18426, 1},  // Vice Vinyl Coquette
    {0x0F7CEA84, 1},  // Yago's Elegy
    {0x3D0AE4D0, 2},  // Battler Picador
    {0xD1C6B30C, 2},  // Blue Drake Penumbra
    {0x13D7A18D, 2},  // Burning Cypher
    {0x883DA9E1, 2},  // Darkling Dominator
    {0x084B316A, 2},  // Murica Dominator
    {0x9CC332FD, 2},  // Seaspray Emerus
    {0x047844DF, 2},  // Status RSX
    {0xEE805833, 3},  // Burnished Alvino
    {0xEF1D450A, 3},  // Crushed Velvet Double-T
    {0xD9510B52, 3},  // Emilio's Lectro
    {0xCD340CA1, 3},  // Highwayman Sanchez
    {0xC3A10D19, 3},  // KD's SFB 1000
    {0x134C1165, 3},  // Memorial Sanchez
    {0x9556B575, 3},  // Pacific Manchez
    {0x5B88A42C, 3},  // Pharaoh Sanchez
    {0x4ADB02D1, 3},  // Royal Sanchez
    {0x62D89A6A, 3},  // Smokescreen Carbon RS
    {0x2CA6BDBB, 3},  // Tropical Manchez
    {0xE55B138E, 4},  // Apocalypse Stallion
    {0xBB27F000, 4},  // Cheshire Rebel
    {0xAE4E9174, 4},  // Getaway Grouse
    {0x77B61B90, 4},  // Gravekeeper Walton
    {0xE10576E1, 4},  // Thirsty Grouse
    {0xF916EB7D, 4},  // Trash Rebel
    {0x9C63A4A4, 5},  // Love Buggy Outlaw
    {0xFD180FC3, 5},  // Mud Crasher Rancher
    {0x04364DF2, 5},  // Sunset Sanchez
    {0x1C34E01F, 5},  // Tormentor Street Blazer
    {0x5FAFAF2F, 5},  // Venomous Marshall
    {0x8EF66517, 5},  // Wyman's '67 Dominator Buggy
    {0x235764F0, 6},  // Blue Silk Walton
    {0xEB876476, 6},  // Bourbon Windsor
    {0x842A9A8F, 6},  // Charred Toros
    {0x3390171F, 6},  // Peppermint Stanier
    {0x6D630011, 6},  // Pink Gin Tulip
    {0x0B5A1449, 7},  // Cereza Manana
    {0xB769CBE3, 7},  // Seafoam Picador
    {0x9CC2E20E, 7},  // Sunrise Emperor
    {0xE9ECA56F, 7},  // Teniente Manana
    {0x3BB77B15, 7},  // Verdant Buccaneer
    {0xC0FDB773, 8},  // Blazing Mallard
    {0xA00EF733, 8},  // Blood Fever Sovereign
    {0x958CF13B, 8},  // Brimstone Golfer
    {0xA450E72B, 8},  // Broken Oak Bobcat
    {0x5795AECD, 8},  // Caliente Picador
    {0x540AA6FD, 8},  // Oxygen Zombie Bobber
    {0x389FA419, 8},  // Rampant Stallion
    {0x4A4A9EAE, 8},  // Red Hot Hustler
    {0x0302BD72, 8},  // Rocket Slamvan
    {0x7BEF7717, 8},  // Turbo Ruiner
    {0xBF21B971, 9},  // Anarchist Dominator
    {0xCAD4DF57, 9},  // Axanthic Transgressor
    {0x9B7157CF, 9},  // Blazin' Phoenix
    {0xDCAD3F31, 9},  // Bloodbath Phoenix
    {0xF6F782C9, 9},  // Bullion Gauntlet
    {0xC08CD01E, 9},  // Cherry Bomb Chino
    {0x5429B908, 9},  // Citrus Ganado
    {0xD6B5257B, 9},  // Devil's Rope Gauntlet
    {0xC174E22C, 9},  // Emancipator Stallion
    {0x52D5B685, 9},  // Firebug Dominator
    {0x218A42C8, 9},  // Martha's Vamos
    {0xCA351FF3, 9},  // Revenant Gauntlet
    {0x56E2E2F9, 9},  // Soaring Phoenix
    {0xFFF5CF09, 10},  // Applesauce Bobcat
    {0x4B60A6DB, 10},  // Beast Chino
    {0x24A93B08, 10},  // Class Act Comet
    {0x1BD38367, 10},  // Dogfight FCR
    {0x9703CC21, 10},  // Endurance Mamba GT
    {0xBD3535D5, 10},  // Grady's Slamvan
    {0x740083FA, 10},  // Holdout Sungrazer
    {0xCA82007F, 10},  // Kyle's Mallard
    {0xE6347ED2, 10},  // Magma Cliffhanger
    {0x236B45DD, 10},  // Meteor Duster
    {0x927D9791, 10},  // Obsidian Sovereign
    {0xBBB49691, 10},  // Oubliette Coquette
    {0xB0D6247E, 10},  // Peacock Sovereign
    {0x7626FED7, 10},  // Raul's Coquette Classic
    {0x59445280, 10},  // Revival Kit Car
    {0x05E0FDB3, 10},  // Sal's Chino
    {0x4E0F7865, 10},  // Silver Bullet Mallard
    {0xF024B91A, 10},  // Spiderweb Coquette
    {0xE39DD5A4, 10},  // Springtime Sungrazer
    {0xE563923D, 10},  // Stolen Valor 300-H
    {0x0D86C547, 11},  // Black Moth Kamacho
    {0xDF9CBD9E, 11},  // Blood Moon Bandito
    {0xECB1223F, 11},  // Bret's Rebel
    {0x8BCD6C57, 11},  // Chrome Street Blazer
    {0x57A00FA1, 11},  // Cultivator Sandking
    {0xB6A86885, 11},  // Dirt Rocket Zombie Bobber
    {0x098BD363, 11},  // Flipside Enduro
    {0x9A7E96F5, 11},  // Gunrunner Kamacho
    {0xAAB63904, 11},  // Mountain Yosemite
    {0x6843C29C, 11},  // Muckspreader Bandito
    {0xD93E2CA2, 11},  // Nancy's Crawler
    {0x1CE31F57, 11},  // Sandblasted Cliffhanger
    {0x48C566AD, 11},  // Sludge Wraith Injection
    {0x2D5543AC, 11},  // Smuggler Caracara
    {0x0459C52D, 11},  // Survivor Riata
    {0xFD3B19DF, 11},  // Tactical Caddy
    {0xA5AAF75F, 11},  // Thicc Esskey
    {0xAE1F0B09, 12},  // DriveShaft Banshee
    {0xF0A6D024, 12},  // DriveShaft Devanity
    {0xD5A96FF8, 12},  // DriveShaft Gauntlet
    {0x2FFE9BE7, 12},  // DriveShaft Hustler
    {0xDBAD8E5D, 12},  // DriveShaft Journey
    {0x9B5807E5, 12},  // DriveShaft Marshall
    {0x2AAD89EA, 12},  // DriveShaft Sovereign
    {0x178F37A4, 12},  // DriveShaft Youga
    {0x6B59623F, 13},  // Cultist Nightblade
    {0x6F691726, 13},  // Emerald Zombie Bobber
    {0x5DB2284C, 13},  // Final Chapter Avarus
    {0x0AA70462, 13},  // Hellraiser Avarus
    {0xB0A71748, 13},  // Midnight Sun Avarus
    {0x2E8939AB, 13},  // Monarch Avarus
    {0xD4CB11EA, 13},  // Searing Zombie Bobber
    {0x03149F19, 14},  // Cherry Popper Boxville
    {0x5DDB8DEA, 14},  // Cousin Carlo's Akane
    {0x4B445E4C, 14},  // Fruit Outlet Walton
    {0x9406B65D, 14},  // Red Apple Orchard Rancher
    {0x1E64B305, 14},  // Shrimp and Save Shifter
    {0x09695F4E, 14},  // Smush! Ganado
    {0x6D0B2BEE, 15},  // Ambergris Torlan
    {0xA8AFCFC9, 15},  // Big Shot Baller-STD
    {0xF3BAC7C7, 15},  // Booty FCR 1000
    {0x71FA6E48, 15},  // Buttermilk Comet Retro
    {0xBEA54383, 15},  // Freddie's Dubsta
    {0x5772EB1F, 15},  // Gilded Dubsta
    {0x5FD36BB9, 15},  // Glamor Caddy
    {0xA57C3CC4, 15},  // Gold Rope Infernus
    {0x6A3806D9, 15},  // Gold Rush Tempesta
    {0xEC526709, 15},  // Gold Scarab Windsor
    {0x5016BD80, 15},  // Lustrous Toros
    {0x54F80F13, 15},  // Nugget Boomazoom
    {0x0420945D, 15},  // Pink Sunset Baller
    {0x2858D6BF, 15},  // Queen Bee Paragon
    {0x58E721F3, 15},  // Red Queen Dubsta
    {0xC7B68315, 16},  // Azalea Street Blazer
    {0x4C1EB8EC, 16},  // Beach Candy Bobcat
    {0x60BDCFCD, 16},  // Bubblegum Growler
    {0xFCDD35E0, 16},  // Cotton Candy Devanity
    {0x3E07A5D6, 16},  // GILF Windsor
    {0x65806164, 16},  // Glitterbomb APOC
    {0xA442345E, 16},  // Lipgloss Vitello
    {0x6D7489A3, 16},  // Ocean Pearl CB69
    {0x03DDEEF4, 16},  // Party Girl Penumbra
    {0xD1E4F6C0, 16},  // Pink Champagne Caddy
    {0x993E3CB6, 16},  // Pink Licorice Astron
    {0xB80C8DB9, 16},  // Princess Jubilee
    {0x955BA150, 16},  // Pussycat Mammatus
    {0x0E3292E8, 16},  // Seashell Boomazoom
    {0x328DCDD4, 16},  // She's All That Blista
    {0x2D44696C, 16},  // Vanessa's Growler
    {0x70792E8B, 17},  // 1776 Phantom
    {0xEC7E898F, 17},  // Allegiance Dorado
    {0xE4A66ED0, 17},  // Beer Buggy Bandito
    {0x38987ADC, 17},  // Beer Monster Marshall
    {0x312A6AB5, 17},  // Born Free Deviant
    {0xCBB02426, 17},  // Henshaw Rhode
    {0xF7F4B8EE, 17},  // Independence Boomazoom
    {0xE3517767, 17},  // Old Glory Caracara
    {0xAD0B00CD, 17},  // Revolutionary Azure
    {0x1C47E318, 17},  // Shining Sea Squalo
    {0x503A05A9, 17},  // Sweet Land Caddy
    {0x1220EBB7, 17},  // Truth & Justice Caracara
    {0xA0D6E555, 18},  // Big Game Airboat
    {0x67AD1C63, 18},  // Bogskimmer Sea Sparrow
    {0x283CA5FB, 18},  // Camo Caddy
    {0xA1533EDC, 18},  // Dr Sheehan's Airboat
    {0x513AD221, 18},  // Gator Shack Bison
    {0xB26CBBB3, 18},  // Kowaachobee Airboat
    {0xDFCD02D2, 18},  // Naughty Boy Airboat
    {0x20269D0B, 18},  // Spec Ops Boomazoom
    {0x4DAE8100, 18},  // Swampy Sal's Caddy
    {0xB5EEDF9C, 18},  // Will O' The Wisp Airboat
    {0x99A7C190, 19},  // AudaCity Sanchez
    {0xE4071965, 19},  // AudaCity Sandking
    {0x4027CD57, 19},  // Beer Nuts Yosemite
    {0xB5C00EC0, 19},  // Berserker Sanchez
    {0x297CE0D3, 19},  // Big Cat Furia
    {0xBCE463CC, 19},  // Black Dragon Mallard
    {0x774971C3, 19},  // Black Dragon Maverick
    {0xE477C482, 19},  // Busted Cheater Rebel
    {0x67AE2AD1, 19},  // Celebration Caddy
    {0x002EB6CD, 19},  // Cellerica Caddy
    {0xA5F685C8, 19},  // DIY Chavos
    {0xFB94D563, 19},  // Donk Boomazoom
    {0x9C2859E6, 19},  // Donk Caddy
    {0xFD3E679D, 19},  // Donk Verus
    {0xDFAD0EA9, 19},  // Erotic Journey
    {0x7B2B0A02, 19},  // Finns Reclaimer
    {0x1ED9AB07, 19},  // Flamingo Bobcat
    {0x69AC6A85, 19},  // Ghosts Exposed Parkland
    {0x71E3D1FC, 19},  // Lowrider Boomazoom
    {0xADD130DE, 19},  // Lowrider Caddy
    {0xB5999686, 19},  // Monster Futo
    {0xB431823B, 19},  // MyWays Manchez
    {0x0AB22D5B, 19},  // Partytime Caddy
    {0xC9C8417D, 19},  // Preacher's Moocher
    {0xA0C42EB1, 19},  // Punk Putter Caddy
    {0x6B189D60, 19},  // Rudolph Tao
    {0x4E013EE0, 19},  // Speedy Boomazoom
    {0xAB9FA91F, 19},  // Truther Burrito
    {0x7F5E17F6, 19},  // Westbound Azure
    {0x184543FF, 19},  // Yesteryear Boomazoom
    {0x22FBA983, 20},  // Acid Youga
    {0x7BC324CB, 20},  // Ahol Blista
    {0xEFBCEC69, 20},  // Circles of Hell Youga
    {0x3BAD7C24, 20},  // Dot Matrix Dibnah
    {0xB65C2846, 20},  // Elven Queen Youga
    {0x14B94CEA, 20},  // Flower Child Woodland
    {0x83122241, 20},  // Flower Powered Rancher
    {0x20EEBB17, 20},  // Hung Carbon RS
    {0x481945FB, 20},  // Interdimensional Youga
    {0xFDD4B4AD, 20},  // King of Swing Youga
    {0x9BF92BEB, 20},  // Pop Art Cypher
    {0x6FD0EE70, 20},  // Splattered Vitello
    {0x62135F37, 20},  // Street Art Squalo
    {0x4ACFE1DF, 20},  // Tap-Tap Walton
    {0x0CDDB44C, 20},  // Third Eye Youga
    {0x06EC0AEC, 20},  // Trippin' Picador
    {0x20D6702F, 20},  // Tropic Dawn Youga
    {0x2F56BEA2, 21},  // Alpha Bison
    {0xACF677A7, 21},  // Cold Case L35P
    {0xA5088879, 21},  // Enforcer Coquette
    {0x149B25EF, 21},  // Lacewing Maverick
    {0x1F500350, 21},  // Valiant Tempesta
    {0x83320098, 22},  // Booty Bang Cavalcade
    {0x633F3DE3, 22},  // Booty Bang Nimbus
    {0x0827CB1B, 22},  // Copperheads Gauntlet
    {0xB826E959, 22},  // DWNPLY's Schutzen
    {0x9330C9C3, 22},  // Jackals Caracara
    {0xDD3AD68C, 22},  // Jackals Sanchez
    {0x148E3B60, 22},  // Narcos Cavalcade
    {0xBC1F0515, 22},  // Rainbow Ripple L20s
    {0xC364F9FD, 23},  // Candyman Scorcher
    {0x22F02D4F, 23},  // Ghost Cruiser
    {0xD122E505, 23},  // Glacier Erode
    {0x3BBDDBA4, 23},  // Immortal BMX
    {0x1868974C, 23},  // Midsummer Erode
    {0xBA8DFC4C, 23},  // Millionaire BMX
    {0xCFA9A40D, 24},  // Bugstars Burrito
    {0xB432AF1A, 24},  // Cuban Hermes
    {0xFA2F8C2F, 24},  // Love Fist Shamal
    {0xF388C1D5, 24},  // Love Fist Youga
    {0xCB96B655, 24},  // Malibu Zombie Bobber
};
inline int setOf(uint32_t preset) {  // -1: in none
    for (const InSet& s : kInSet)
        if (s.preset == preset) return s.set;
    return -1;
}
}  // namespace standout
