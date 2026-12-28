# DenimAC

**AssaultCube on one PC. A second set of eyes on another.**

DenimAC is a DMA companion for **AssaultCube 1.3.0.2 (x86)**, adapted from
[AssaultMe](https://github.com/clouqs/assaultCube-internal). It reads the game
on the gaming PC and draws an overlay on the DMA PC.

```text
Gaming PC ── PCIe ── FPGA ── USB ── DMA PC
    └────────────── HDMI ────────────┐
DMA PC ───────────────── HDMI ───────┴──► monitor
```

## Local play only

The overlay and modifiers work in local and bot matches. On a remote server,
player data is hidden and gameplay writes are blocked. Values changed locally
are restored when disabled or on exit.

Includes ESP, aim assist, gameplay modifiers, and an optional second-display
overlay. Features start read-only; enable writes only when needed.

## Run

1. Use AssaultCube **1.3.0.2 x86** on the gaming PC and start a bot match.
2. On the DMA PC, run `bin\AssaultCube-DMA.exe` with `runtime\` beside it.
3. Press `INSERT` for the menu or `ESC` to close the overlay.

Aim and jump keys are read from the game. Profiles use `AssaultMe.ini` keys.

## Build

Windows, MinGW, Ninja:

```powershell
cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=g++
cmake --build build
ctest --test-dir build
```

MSVC and the DMA hardware path are untested. The live test needs a game install
and holds the mouse until it exits. Known issue: disabling noclip high up may
leave the player stuck.

## Credits

Dear ImGui (MIT), MemProcFS (AGPL-3.0), LeechCore (GPL-3.0); runtime DLLs retain
their respective licenses.
