// Makes a small stand-in for the game's ttdb_ui.ttpf, for the PS5 checks (KEROSENE_SIM_TTPF): one-colour 512x256 BC1 pictures
// under the names of real ones. Nothing in it is the game's.
//   ps5_store <out>        in the PC's layout, as VIModLoader shows it to mods
//   ps5_store <out> bare   as it is on a PS5: the index and the pictures, without the PC's table of pieces before them
//   g++ -std=c++17 ps5_store.cpp ../../src/ttpf.cpp -o ps5_store
#include "../../src/picture_keys.h"
#include "../../src/picture_names.h"
#include "../../src/ttpf.h"

#include <cstdio>
#include <cstring>
#include <iterator>

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    std::vector<uint64_t> keys;
    for (const char* m : {"buccaneer", "chino", "deviant", "emerus", "furia", "tempesta", "thrax", "vitello"}) keys.push_back(ttpf::name64(picture_names::textureName(m)));
    for (const auto& r : picture_keys::animals) keys.push_back(r.texture);
    for (const auto& r : picture_keys::weapons) keys.push_back(r.texture);
    const uint32_t n = uint32_t(keys.size());
    constexpr uint32_t kPage = 4096, kSize = 0x10000;  // a picture's bytes
    std::vector<uint8_t> f;
    auto u32 = [](std::vector<uint8_t>& v, uint32_t x) { for (int i = 0; i < 4; ++i) v.push_back(uint8_t(x >> (8 * i))); };
    f.insert(f.end(), {'E', 'T', 'P', 'F'});
    u32(f, 1), u32(f, n), u32(f, 0);
    for (uint32_t i = 0; i < n; ++i) {
        u32(f, 511u | 255u << 14);              // 512 x 256
        u32(f, 1u | 71u << 3 | 1u << 21);       // one level, BC1, a flat picture
        u32(f, i * (kSize / kPage)), u32(f, 0); // where
    }
    for (uint64_t k : keys) u32(f, uint32_t(k)), u32(f, uint32_t(k >> 32));
    f.resize((f.size() + kPage - 1) / kPage * kPage);
    const size_t body = f.size();
    for (uint32_t i = 0; i < n; ++i) {
        const uint16_t colour = uint16_t(0x07E0 | i % 32);  // green, with the picture's number in its blue
        for (uint32_t b = 0; b < kSize / 8; ++b) u32(f, colour | uint32_t(colour) << 16), u32(f, 0);
    }
    std::vector<uint8_t> front;
    if (argc < 3) {
        const uint32_t pieces = n + 1, size = (24 + pieces * 8 + kPage - 1) / kPage * kPage, room = uint32_t(f.size() - body);
        front.insert(front.end(), {'R', 'D', 'S', '5'});
        u32(front, pieces), u32(front, room), u32(front, 0), u32(front, size >> 8), u32(front, 0);
        for (uint32_t i = 0; i < pieces; ++i) {
            const uint32_t page = i * (kSize / kPage);
            u32(front, uint32_t(size + body + size_t(i) * kSize) >> 8 | (page & 3) << 30), u32(front, page >> 2);
        }
        front.resize(size);
    }
    FILE* o = fopen(argv[1], "wb");
    const bool ok = o && fwrite(front.data(), 1, front.size(), o) == front.size() && fwrite(f.data(), 1, f.size(), o) == f.size();
    if (o) fclose(o);
    printf("%u pictures, %zu bytes\n", n, front.size() + f.size());
    return ok ? 0 : 1;
}
