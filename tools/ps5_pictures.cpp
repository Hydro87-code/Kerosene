// Makes the PS5 build's pictures (Kerosene\pictures) out of a PC copy of the game you own: the game's own pictures of its
// vehicles and animals, and its weapon and item icons, each a small PNG (at most 256 pixels a side) named after its key.
// The PS5 build shows them beside the menu and in the ScooterBros app (src/vpreview.cpp); without them it shows none.
// They are the game's art: for your own PS5, not to be passed on, so no release has them.
//
//   tools\ps5_pictures.cmd "<game>\data\ttdb\ui\ttdb_ui.ttpf" <Kerosene folder>
//
// Three folders, as the loader takes a folder of many small pictures of one height for a font's letters.
#define NOMINMAX
#include <windows.h>
#include <objidl.h>
#include <algorithm>
using std::max;
using std::min;
#include <gdiplus.h>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include "../src/picture_keys.h"
#include "../src/picture_names.h"
#include "../src/ttpf.h"
#pragma comment(lib, "gdiplus.lib")

namespace {
CLSID g_png;
int g_made = 0, g_none = 0, g_bad = 0;
std::map<std::wstring, std::map<int, std::set<int>>> g_sizes;  // folder -> height -> widths

bool findPng() {
    UINT n = 0, size = 0;
    Gdiplus::GetImageEncodersSize(&n, &size);
    std::vector<char> room(size);
    auto* list = reinterpret_cast<Gdiplus::ImageCodecInfo*>(room.data());
    Gdiplus::GetImageEncoders(n, size, list);
    for (UINT i = 0; i < n; ++i)
        if (!wcscmp(list[i].MimeType, L"image/png")) return g_png = list[i].Clsid, true;
    return false;
}

void make(const std::wstring& out, const wchar_t* kind, uint64_t key, const char* what) {
    static std::set<std::pair<std::wstring, uint64_t>> done;
    if (!done.insert({kind, key}).second) return;
    if (!ttpf::has(key)) return void(++g_none);
    ttpf::Picture p;
    std::string why;
    int by = 1;
    if (!ttpf::decode(key, &p, 1, &why)) return void((++g_bad, printf("%s: %s\n", what, why.c_str())));
    while (std::max(p.width, p.height) / by > 256) by *= 2;
    if (by > 1 && !ttpf::decode(key, &p, by, &why)) return void((++g_bad, printf("%s: %s\n", what, why.c_str())));
    // The loader keeps a picture without any see-through pixel at 160 across, and one with some at up to 256.
    uint32_t& corner = p.bgra[size_t(p.width - 1)];
    if ((corner >> 24) >= 240) corner = (corner & 0xFFFFFF) | 0xEF000000u;
    const std::wstring dir = out + L"\\pictures\\" + kind;
    CreateDirectoryW((out + L"\\pictures").c_str(), nullptr);
    CreateDirectoryW(dir.c_str(), nullptr);
    wchar_t name[32];
    swprintf(name, 32, L"\\%016llX.png", static_cast<unsigned long long>(key));
    Gdiplus::Bitmap b(p.width, p.height, p.width * 4, PixelFormat32bppARGB, reinterpret_cast<BYTE*>(p.bgra.data()));
    if (b.Save((dir + name).c_str(), &g_png) != Gdiplus::Ok) return void((++g_bad, printf("%s: couldn't write it\n", what)));
    ++g_made;
    g_sizes[kind][p.height].insert(p.width);
}
template <size_t N> void all(const std::wstring& out, const wchar_t* kind, const picture_keys::Binding (&rows)[N], const char* what) {
    const int before = g_made;
    for (const auto& r : rows) make(out, kind, r.texture, what);
    printf("%s: %d pictures\n", what, g_made - before);
}
}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) return printf("ps5_pictures <ttdb_ui.ttpf of your PC game> <Kerosene folder>\n"), 2;
    std::string why;
    if (!ttpf::open(argv[1], &why)) return printf("The game's picture file can't be read: %s\n", why.c_str()), 1;
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartupInput in;
    if (Gdiplus::GdiplusStartup(&token, &in, nullptr) != Gdiplus::Ok || !findPng()) return printf("Windows can't write PNG files here\n"), 1;
    const std::wstring out = argv[2];
    std::ifstream list(out + L"\\vehicles.txt");
    if (!list) return printf("No vehicles.txt in that folder\n"), 1;
    for (std::string line; std::getline(list, line);) {
        const size_t a = line.find('|');
        if (line.empty() || line[0] == '#' || a == std::string::npos) continue;
        size_t b = line.find_first_of("|\r", a + 1);
        const std::string model = line.substr(a + 1, b == std::string::npos ? b : b - a - 1);
        make(out, L"vehicles", ttpf::name64(picture_names::textureName(model)), model.c_str());
    }
    printf("vehicles: %d pictures, %d the game has none of\n", g_made, g_none);
    all(out, L"animals", picture_keys::animals, "animals");
    all(out, L"icons", picture_keys::weapons, "weapons");
    all(out, L"icons", picture_keys::items, "items");
    all(out, L"icons", picture_keys::props, "props");
    for (const auto& [kind, heights] : g_sizes)
        for (const auto& [h, widths] : heights) printf("%ls: %d high, %zu widths\n", kind.c_str(), h, widths.size());
    printf("%d made, %d missing, %d failed\n", g_made, g_none, g_bad);
    return g_bad ? 1 : 0;
}
