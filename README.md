# DenimAC

**AssaultCube, viewed through a one-way mirror.**

A DMA port of [AssaultMe](https://github.com/clouqs/assaultCube-internal): the game runs on one PC,
DenimAC reads it over DMA and draws on another.

```text
gaming PC ── PCIe ── FPGA ── USB ── DMA PC
    │                                  │
    └──── HDMI ───► FUSER ◄─── HDMI ───┘
                      └── monitor
```

ESP (boxes, bars, radar, snaplines) · aim assist (cone, smoothing, prediction, auto-fire) ·
modifiers (ammo, recoil, spread, speed, noclip, FOV) · second-display overlay.

Local, bot and online matches work alike. Starts read-only: tick **Allow DMA writes to the game**
to act; untick it or quit and the original values return.

**Run it:** AssaultCube **1.3.0.2 x86** on the gaming PC; `bin\AssaultCube-DMA.exe` with `runtime\`
beside it on the DMA PC. `INSERT` opens the menu, `ESC` closes the overlay. Aim and jump keys
come from the gaming PC; profiles use `AssaultMe.ini` names.

**Build it** (Windows, MinGW, Ninja; MSVC untested):

```powershell
cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=g++
cmake --build build
ctest --test-dir build
```

`live_test` drives a real install via `ReadProcessMemory` and grabs the mouse until it exits.
DMA hardware is untested.

Dear ImGui (MIT) · MemProcFS (AGPL-3.0) · LeechCore (GPL-3.0) — DLLs in `runtime\` keep their licenses.
