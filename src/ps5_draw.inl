// The PS5 build's drawing (part of ui.cpp, in its anonymous namespace): the menu's picture is kept as a list of draws and
// handed to the overlay every frame, but only worked out again when something can have changed (drawMenuPaced). The overlay
// is immediate, so the list has to be given each frame; working it out (texts, widths, wrapping, colours) is the part saved.
namespace rec {
enum Kind : uint8_t { KRect, KText, KTextFont, KImage, KFrame, KMaskOn, KMaskOff };
struct Op {
    Kind kind;
    int a = 0, b = 0;       // text: align, font; image: texture, frame; mask: columns, rows
    uint32_t col = 0;
    float x = 0, y = 0, w = 0, h = 0, o = 0;
    size_t at = 0;          // text: where it starts in g_chars
    int part = 0;           // 0: always drawn; else what it's left out with (Part)
    bool free = false;
    float em = -1.f;        // text: its width, once cost() has asked
    const uint8_t* grid = nullptr;
};
std::vector<Op> g_ops;
std::string g_chars;        // the texts, each ended by a 0
bool g_on = false;          // drawMenu is being recorded
bool g_moving = false;      // it drew something that moves by itself (snow, particles, a picture's frames)
bool g_smooth = false;      // ... that has to move every frame (a card coming in)
bool g_stale = true;        // the list can't be used again (a theme, a mask or a texture changed)

// VIModLoader shows 360 shapes a frame unless it runs in its fullest mode, and every letter is one: what comes after isn't
// drawn, so a long page lost the end of its description and the buttons under it. When a frame has more, it draws the
// smallest texts as whole lines instead of letters, as long as the lines fit its picture for them (4 rows of 512 pixels, a
// line up to 256 of them long). cost() is how many shapes a picture of the menu comes to that way with spare() more
// in it (its widths are a little different, and lines still held from the picture before take room); tests/sim/ps5_checks.cpp checks every page.
int spare() {
#ifndef _WIN32  // the simulator, to try another
    static const char* const other = getenv("KEROSENE_SIM_ROOM");
    if (other) return atoi(other);
#endif
    return 18;
}
// How much of the loader's picture for whole lines (4 x 512 pixels wide) may be counted on: lines still there from the
// picture before leave gaps that nothing fits in.
float lineRoom() {
#ifndef _WIN32
    static const char* const other = getenv("KEROSENE_SIM_LINES");
    if (other) return float(atof(other));
#endif
    return 1600.f;
}
int g_part = 0;             // the parts left out of the picture on show: 1 the texts' shadows, 2 also snow, stars and particles, 3 the lights
bool g_square = false;      // a theme's rounded corners take a shape for almost every line of pixels: square when they don't fit
bool g_poly1 = false;       // the picture has some
bool g_free = false;        // the loader draws a gradient's bands as two to four shapes: the rest of them cost nothing
int g_drawing = 0;          // the part being drawn
int g_others = 0, g_othersNow = 0;  // what the rest of Kerosene drew in the last frame (notifications, the HUD), and so far in this one
struct OtherText { float size; std::string s; };
std::vector<OtherText> g_otherTexts, g_otherTextsNow;  // its texts: the loader draws those as whole lines too
bool others() { return g_others || !g_otherTexts.empty(); }
void nextFrame() {  // once a frame, menu or not
    g_others = g_othersNow, g_othersNow = 0;
    g_otherTexts.swap(g_otherTextsNow), g_otherTextsNow.clear();
}
struct Part {
    int was;
    explicit Part(int n) : was(g_drawing) { g_drawing = std::max(n, was); }
    ~Part() { g_drawing = was; }
};
int letters(const char* s) {
    int n = 0;
    for (; *s; ++s) n += *s != ' ' && (*s & 0xC0) != 0x80;
    return n;
}
void other(int n) { g_othersNow += n; }
void otherText(const char* s, float size) { g_otherTextsNow.push_back({size, s}); }

void (*g_poly)(const float*, int, uint32_t) = nullptr;  // the overlay's own calls, behind the ones below
void (*g_maskOn)(const uint8_t*, int, int) = nullptr;
void (*g_maskOff)() = nullptr;
void (*g_textFont)(const char*, float, float, float, uint32_t, int, int) = nullptr;
void (*g_frame)(int, int, float, float, float, float, float) = nullptr;

size_t keep(const char* s) {
    const size_t at = g_chars.size();
    g_chars.append(s);
    g_chars.push_back('\0');
    return at;
}
void add(Op& o) {
    o.part = g_drawing, o.free = g_free;
    g_ops.push_back(o);
}
void rect(float x, float y, float w, float h, uint32_t c) {
    if (!g_on) return other(1), ::drawRect(x, y, w, h, c);
    Op o{KRect};
    o.x = x, o.y = y, o.w = w, o.h = h, o.col = c;
    add(o);
}
void text(const char* s, float x, float y, float size, uint32_t c, int align) {
    if (!g_on) return otherText(s, size), ::drawText(s, x, y, size, c, align);
    Op o{KText};
    o.x = x, o.y = y, o.h = size, o.col = c, o.a = align, o.at = keep(s);
    add(o);
}
void textFont(const char* s, float x, float y, float size, uint32_t c, int align, int font) {
    if (!g_on) return otherText(s, size), g_textFont(s, x, y, size, c, align, font);
    Op o{KTextFont};
    o.x = x, o.y = y, o.h = size, o.col = c, o.a = align, o.b = font, o.at = keep(s);
    add(o);
}
void image(int tex, float x, float y, float w, float h, float opacity) {
    if (!g_on) return other(1), ::drawImage(tex, x, y, w, h, opacity);
    Op o{KImage};
    o.x = x, o.y = y, o.w = w, o.h = h, o.o = opacity, o.a = tex;
    add(o);
}
void frame(int tex, int n, float x, float y, float w, float h, float opacity) {
    if (!g_on) return other(1), g_frame(tex, n, x, y, w, h, opacity);
    g_moving = true;
    Op o{KFrame};
    o.x = x, o.y = y, o.w = w, o.h = h, o.o = opacity, o.a = tex, o.b = n;
    add(o);
}
void maskOn(const uint8_t* grid, int cols, int rows) {
    if (!g_on) return g_maskOn(grid, cols, rows);
    Op o{KMaskOn};
    o.grid = grid, o.a = cols, o.b = rows;
    add(o);
}
void maskOff() {
    if (!g_on) return g_maskOff();
    g_ops.push_back(Op{KMaskOff});
}

// A polygon as the rects the overlay would make of it: rows of pixels whose edges agree within half a pixel (up to
// three pixels where it's faint, a shadow's layers: nobody sees the difference) are one rect. Done once per picture, not per frame.
constexpr int kMostCuts = 8;
int cuts(const float* xy, int n, float y, float out[kMostCuts]) {
    int k = 0;
    for (int i = 0; i < n && k < kMostCuts; ++i) {
        const float ax = xy[2 * i], ay = xy[2 * i + 1], bx = xy[2 * ((i + 1) % n)], by = xy[2 * ((i + 1) % n) + 1];
        if ((ay <= y) == (by <= y)) continue;
        out[k++] = ax + (y - ay) * (bx - ax) / (by - ay);
    }
    std::sort(out, out + k);
    return k & ~1;
}
void poly(const float* xy, int n, uint32_t c) {  // window fractions, as drawPoly takes them
    if (!g_on) return g_poly(xy, n, c);
    g_poly1 = true;
    std::vector<float> p(size_t(n) * 2);
    float top = 1e9f, bottom = -1e9f;
    for (int i = 0; i < n; ++i) {
        p[size_t(i) * 2] = xy[2 * i] * g_winW, p[size_t(i) * 2 + 1] = xy[2 * i + 1] * g_winH;
        top = std::min(top, p[size_t(i) * 2 + 1]), bottom = std::max(bottom, p[size_t(i) * 2 + 1]);
    }
    const float same = (c & 0xFFu) < 0x20u ? 3.f : (c & 0xFFu) < 0x40u ? 1.5f : 0.5f;
    float run[kMostCuts] = {}, cur[kMostCuts];
    int runN = 0;
    const int y0 = int(std::floor(top + 0.5f)), y1 = int(std::floor(bottom + 0.5f));
    int from = y0;
    auto flush = [&](int to) {
        for (int k = 0; k + 1 < runN; k += 2)
            if (run[k + 1] - run[k] > 0.01f)
                rect(run[k] / g_winW, float(from) / g_winH, (run[k + 1] - run[k]) / g_winW, float(to - from) / g_winH, c);
    };
    for (int y = y0; y < y1; ++y) {
        const int k = cuts(p.data(), n, float(y) + 0.5f, cur);
        bool eq = k == runN;
        for (int i = 0; eq && i < k; ++i) eq = std::fabs(cur[i] - run[i]) < same;
        if (eq) continue;
        flush(y);
        std::copy(cur, cur + k, run);
        runN = k, from = y;
    }
    flush(y1);
}

void begin() {
    g_ops.clear(), g_chars.clear();
    g_moving = g_smooth = g_stale = g_poly1 = false;
    g_on = true;
}
void end() {
    g_on = false;
}
void dump() {  // the simulator: what the picture is made of
#ifndef _WIN32
    if (getenv("KEROSENE_SIM_OPS")) {
        std::map<uint32_t, int> c;
        for (const Op& o : g_ops) ++c[uint32_t(o.kind)];
        printf("OPS part %d rows -%d square %d, %zu: rect %d text %d font %d image %d frame %d mask %d\n", g_part, th::g_rowsLess, int(g_square), g_ops.size(), c[0], c[1], c[2], c[3], c[4], c[5] + c[6]);
        if (getenv("KEROSENE_SIM_OPS")[0] == '2')
            for (const Op& o : g_ops) if (!o.part || o.part > g_part) printf("  %d x%.1f y%.1f w%.1f h%.1f c%08X %s\n", o.kind, o.x * g_winW, o.y * g_winH, o.w * g_winW, o.h * g_winH, o.col, o.kind == KText || o.kind == KTextFont ? g_chars.data() + o.at : "");
    }
#endif
}
struct Line { float size, em; int letters, glyphs; bool whole; const char* s; };
int cost(int part, bool with) {  // the shapes the picture comes to, without the parts up to this one (with: and what's beside it)
    static std::vector<Line> lines;
    lines.clear();
    int n = (with ? g_others : 0) + spare();
    auto line = [&n](float size, float em, const char* s) {
        Line l{size, em, letters(s), 0, false, s};
        for (const char* c = s; *c; ++c) l.glyphs += (*c & 0xC0) != 0x80;
        n += l.letters;
        lines.push_back(l);
    };
    if (with) for (const OtherText& t : g_otherTexts) line(t.size, textEm(t.s), t.s.c_str());
    for (Op& o : g_ops) {
        if ((o.part && o.part <= part) || o.free || o.kind == KMaskOn || o.kind == KMaskOff) continue;
        if (o.kind != KText && o.kind != KTextFont) { n += o.kind != KRect || (o.col & 0xFFu) != 0; continue; }
        if (!(o.col & 0xFFu)) continue;
        const char* s = g_chars.data() + o.at;
        if (o.em < 0.f) o.em = textEm(s);
        line(o.h, o.em, s);
    }
    // the pieces a line is drawn in, each as long as fits, and how wide they are there
    constexpr float kEm = 28.f * 32.f / 48.f, kLong = 248.f;
    auto pieces = [&](const Line& l) { return std::max({1, (l.glyphs + 47) / 48, int(std::ceil(l.em * kEm / kLong))}); };
    for (int over = n - ps5::kMenuRoom; over > 0;) {
        Line* least = nullptr;
        for (Line& l : lines) if (!l.whole && (!least || l.size < least->size)) least = &l;
        if (!least) break;
        least->whole = true;
        over -= std::max(0, least->letters - pieces(*least));
    }
    float used[4] = {}, all = 0.f;
    for (size_t at = 0; at < lines.size(); ++at) {
        const Line& l = lines[at];
        if (!l.whole) continue;
        const int k = pieces(l);
        bool there = false;  // the same text again is the same line
        for (size_t b = 0; b < at && !there; ++b) there = lines[b].whole && lines[b].size == l.size && lines[b].glyphs == l.glyphs && !std::strcmp(lines[b].s, l.s);
        if (there) { n -= std::max(0, l.letters - k); continue; }
        float left = l.em * kEm;
        for (int i = 0; i < k; ++i) {
            const float piece = i + 1 < k ? std::min(left, std::max(kLong, l.em * kEm / float(k))) : left, wide = std::ceil(piece / 4.f) * 4.f + 8.f;
            left -= piece;
            if (all + wide > lineRoom()) continue;
            for (float& row : used)
                if (row + wide <= 512.f) { row += wide, all += wide, n -= std::max(0, int(float(l.letters) * piece / (l.em * kEm)) - 1); break; }
        }
    }
    return n;
}
int partFor(bool with) {
    int part = 0;
    while (part < 3 && cost(part, with) > ps5::kMenuRoom) ++part;
    return part;
}
void play() {
    for (const Op& o : g_ops) {
        if (o.part && o.part <= g_part) continue;
        switch (o.kind) {
        case KRect: ::drawRect(o.x, o.y, o.w, o.h, o.col); break;
        case KText: ::drawText(g_chars.data() + o.at, o.x, o.y, o.h, o.col, o.a); break;
        case KTextFont: g_textFont(g_chars.data() + o.at, o.x, o.y, o.h, o.col, o.a, o.b); break;
        case KImage: ::drawImage(o.a, o.x, o.y, o.w, o.h, o.o); break;
        case KFrame: g_frame(o.a, o.b, o.x, o.y, o.w, o.h, o.o); break;
        case KMaskOn: g_maskOn(o.grid, o.a, o.b); break;
        case KMaskOff: g_maskOff(); break;
        }
    }
}
}  // namespace rec
