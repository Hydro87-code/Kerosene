// The native pads' stub of src/pads.cpp (kNatCode), run for real on x64 Linux: what the menu had stays its own until it's let go,
// whatever freezes; the rest of the rules are pads_test.cpp's. It reads the bytes from the source file it's given.
//   clang -O1 -o native_stub_exec_test native_stub_exec_test.c && ./native_stub_exec_test ../../src/pads.cpp
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
typedef uint32_t u32;
typedef uint64_t u64;
typedef struct { u64 pad, at; u32 was, given, passed, owed, late, used; u64 from[16], letGo[16], over[16]; } Pad;
typedef struct {
    void* orig; volatile u64 until; void* now; volatile u32 keep; u32 magic; volatile u64 injUntil; float injLT, injRT;
    volatile u64 zeroUntil, zeroRUntil; volatile u32 gkeep, orBits; volatile u64 orUntil, gUntil, zeroTUntil, seenAt;
    void* active; u32 seen; u32 bits[16]; volatile u32 combo; Pad pads[4]; u32 mine[4];
} Nat;
static u64 T = 100000;
static u32 RAW;  // the game's button numbers
static const u32 kBits[16] = {0, 0, 0x400, 0x800, 0x20, 0x8, 0x4, 0x10, 0x2, 0x1000, 0x2000, 0x1, 0x40, 0x200, 0x80, 0x100};
__attribute__((ms_abi)) static void orig(unsigned char* p) {
    *(u32*)(p + 0x30) = *(u32*)(p + 0x4A8) = RAW;
    for (int n = 2; n < 16; ++n) ((float*)(p + 0x48))[n] = RAW >> n & 1 ? 1.f : 0.f;
}
__attribute__((ms_abi)) static u64 nowf(void) { return T; }
typedef __attribute__((ms_abi)) void (*Fn)(unsigned char*);
enum { RB = 1 << 3, A = 1 << 6, X = 1 << 7, Up = 1 << 12, Right = 1 << 13, Down = 1 << 14, Left = 1 << 15 };
static const u32 kNav = 0x3CC;
static unsigned char g_pad[2][0x500];
static Fn f;
static Nat* d;
static int fails;
static u32 frame(u32 held, int ms, int which) {
    T += ms, RAW = held;
    f(g_pad[which]);
    const u32 b = *(u32*)(g_pad[which] + 0x30);
    for (int n = 2; n < 16; ++n) if ((((float*)(g_pad[which] + 0x48))[n] != 0.f) != (b >> n & 1)) printf("FAIL value %d\n", n), ++fails;
    if (*(u32*)(g_pad[which] + 0x4A8) != b) printf("FAIL pressed\n"), ++fails;
    return b;
}
static void menu(void) { d->keep = ~kNav, d->until = T + 1000; }
#define CHK(c, msg) do { if (!(c)) printf("FAIL %s\n", msg), ++fails; else printf("ok   %s\n", msg); } while (0)
int main(int argc, char** argv) {
    static char src[1 << 20];
    static unsigned char code[4096];
    FILE* in = fopen(argc > 1 ? argv[1] : "../../src/pads.cpp", "rb");
    if (!in) return 2;
    size_t got = fread(src, 1, sizeof src - 1, in), len = 0;
    fclose(in), (void)got;
    char* s = strstr(src, "kNatCode[] = {");
    if (!s) return 2;
    for (char* end = strstr(s, "};"); (s = strstr(s, "0x")) && s < end && len < sizeof code; s += 4) code[len++] = (unsigned char)strtoul(s, 0, 16);
    d = calloc(1, sizeof(Nat) + 64);
    d->orig = (void*)orig, d->now = (void*)nowf, d->keep = d->gkeep = ~0u;
    memcpy(d->bits, kBits, sizeof kBits);
    unsigned char* m = mmap(0, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    memcpy(m, code, len);
    unsigned char* at = m;  // where its data block's address goes (kNatImm)
    for (const u64 mark = 0x1122334455667788ull; memcmp(at, &mark, 8);) ++at;
    memcpy(at, &d, 8);
    f = (Fn)m;
    g_pad[0][0x45C] = g_pad[1][0x45C] = 1;
    CHK(frame(Down | X, 16, 0) == (Down | X), "menu closed: the game's");
    frame(0, 16, 0);
    menu();
    CHK(frame(Down | X, 16, 0) == X, "menu open: the d-pad is the menu's, Square isn't");
    int out = 0;
    for (int i = 0; i < 60; ++i) menu(), out |= frame(Down, 16, 0);
    CHK(!out, "held for a second in it: never the game's");
    CHK(!frame(Down, 2500, 0), "a freeze of 2.5 s, the pads read first: still not the game's");
    CHK(!frame(Down, 16, 0) && !frame(Down, 16, 0), "nor in the frames after it");
    menu(), frame(Down, 16, 0);
    for (int i = 0; i < 200; ++i) out |= frame(Down, 16, 0);
    CHK(!out, "Kerosene's frames stop but the pads go on: a held one still isn't");
    CHK(!frame(0, 16, 0), "let go: no tap of it handed over");
    CHK(frame(Down, 16, 0) == Down, "and the next press is the game's at once");
    frame(0, 16, 0);
    menu(), frame(0, 16, 0);
    CHK(!frame(Down | RB, 2500, 0) || frame(Down | RB, 16, 0) == RB, "pressed during a freeze with the menu open: not the game's either");
    CHK(frame(Down | RB, 16, 0) == RB, "the other buttons are");
    frame(0, 16, 0), frame(0, 1500, 0);
    CHK(frame(Up, 16, 0) == Up, "long closed: the game's");
    menu();
    CHK(!frame(Up | A, 16, 0), "one the game had when the menu opened is taken");
    d->until = 0;
    CHK(!frame(Up, 16, 0), "and a d-pad direction doesn't go back to it as a new press");
    frame(0, 16, 0), frame(A, 16, 0), menu();
    CHK(!frame(A, 16, 0), "Cross, the game's before");
    d->until = 0;
    CHK(frame(A, 16, 0) == A, "does");
    frame(0, 16, 0);
    d->keep = 0, d->until = d->zeroUntil = T + 1000;
    CHK(!frame(Down | RB | A | X, 16, 0), "Noclip has every button");
    CHK(!frame(Down | RB | A | X, 1800, 0), "through a freeze of 1.8 s");
    d->until = d->zeroUntil = 0;
    CHK(!frame(Down | RB | A | X, 16, 0), "and when it ends, until they're let go");
    CHK(frame(X, 16, 0) == 0 && frame(X | Left, 16, 0) == Left, "each by itself");
    frame(0, 16, 0);
    CHK(frame(X, 16, 0) == X, "then all of them are back");
    frame(0, 16, 0), frame(0, 16, 1), menu(), frame(Left, 16, 0), frame(0, 0, 1), d->until = 0;
    CHK(frame(Left, 16, 1) == Left && !frame(Left, 0, 0), "each controller for itself");
    frame(0, 16, 0);
    g_pad[0][0x45C] = 0, frame(0, 16, 0), g_pad[0][0x45C] = 1;
    CHK(frame(Right, 5000, 0) == Right, "a controller that comes back: nothing is kept from before");
    printf("%d failed\n", fails);
    return fails != 0;
}
