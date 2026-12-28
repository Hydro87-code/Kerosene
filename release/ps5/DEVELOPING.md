# Working on the PS5 build

The PS5 version is this same source, built with `KEROSENE_PS5` defined. The PC build doesn't define it and must stay unchanged.

## Building

- **GitHub (from any computer, a Mac too):** push to the `ps5` branch. Actions > "build-ps5" builds it on Windows and keeps
  `Kerosene-<version>-PS5-ONLY` as an artifact for 30 days. It never makes a release.
- **Windows:** `build.bat ps5` (Visual Studio 2022 C++ tools). The result is `build\Kerosene.asi`.
- A Mac can't build `Kerosene.asi` itself: it's a Windows DLL that VIModLoader loads on the console.

## Where things are

| File | What |
| --- | --- |
| `src/ps5.h` | the version text and the switch (`ps5::kOn`) |
| `src/ps5_draw.inl` | drawing within the loader's 360 shapes a frame |
| `src/ps5_pad.cpp` | the controller, in the menu and while flying |
| `src/ps5_text.cpp` | PS5 wording of texts, and rows left out |
| `release/ps5/INSTALL.txt` | what players read |
| `tests/sim/ps5_checks.cpp` | the PS5 checks in the simulator (Linux or WSL) |

## Rules that are easy to break

- Every build handed out shows its number, "beta" and "PS5 ONLY": raise the last number in `src/ps5.h` (three places), in
  `INSTALL.txt` and in the check of it in `tests/sim/ps5_checks.cpp`.
- No em dashes, arrows or button symbols on screen: the loader draws what it doesn't know as "?". Say "Circle", "Cross".
- VIModLoader has the *start* of the PC functions it answers, or just a jump to its own (`FF 25 00 00 00 00` + address). A byte
  check further inside a function always fails there and switches the whole feature off (`vehmods.cpp`, `wallet.cpp`,
  `metaped.cpp`: how to do it).
- A feature the loader has nothing for gets `.notOnPs5()` on its row.
- A new text on screen needs its key in `data/locales/en-US.ini` (`tools/validate_locales.py` checks).
- VIModLoader is GPL-3.0 and Kerosene is MIT: read its code, don't copy it.
