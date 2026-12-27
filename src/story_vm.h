// Kerosene - guarded calls into the GTA VI story script VM (Xbox Series 1.0.2.1 / build 1794606036).
//
// Used by Owned Vehicles (Scooter Bros) to read each protagonist's existing Scooter Bros garage items
// (ItemId, serial, saveKey, owner) and bind a freshly spawned owned car to its real personal-vehicle
// tracking entry in the game's vehicle manager without creating duplicate garage records.
//
// Build-specific and strictly fail-closed: checks PE build 1794606036 and the exact 21-byte prologue
// at image + 0x3DE1F10 before any call, guards every call with MSVC SEH, and permanently latches off
// for the session if any call faults or fails to return cleanly.
#pragma once

#if defined(_WIN32) && defined(_MSC_VER)
#include <cstdint>
#include <initializer_list>
#include <vector>
#include <windows.h>

namespace storyVm {
constexpr uint32_t kBuild = 1794606036u;
constexpr uint32_t kShared = 0x08D17348u;       // shared script library imported by story
constexpr uint32_t kSharedStory = 0xC3607FD5u;  // story library holding the story services object
constexpr uint64_t kObjectTypeMask = 0x00FFFFFFFFFFFFFFull;
constexpr uintptr_t kScriptCallRva = 0x3DE1F10u;

template <typename T>
T read(uintptr_t address) {
    T value{};
    if (address && !ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address),
                                      &value, sizeof(value), nullptr)) {
        return {};
    }
    return value;
}

uintptr_t importProgram(uintptr_t root, uint32_t name);

struct Context {
    uintptr_t thread = 0;
    uintptr_t shared = 0;
    uintptr_t root = 0;
};

Context current();
uintptr_t allocation(uintptr_t ptr);
uintptr_t typeRecord(uintptr_t program, uint32_t index, uint64_t hash);
bool isType(uintptr_t object, uint32_t program, uint32_t index);

struct HeapScan {
    std::vector<uintptr_t> objects;
    bool complete = false;
    unsigned readFailures = 0;
};

HeapScan findObjects(uintptr_t image, std::initializer_list<uintptr_t> types);
bool supported(uintptr_t image);

struct FunctionRef {
    uint32_t offset;
    uint32_t padding;
    uintptr_t program;
};

bool call(uintptr_t image, Context context, FunctionRef* function, uint32_t count, const uint64_t* arguments,
          uint32_t returns, uint64_t* result, const char* who);
bool uncertain();
}  // namespace storyVm
#endif
