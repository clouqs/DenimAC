```text
██████╗ ███████╗███╗   ██╗██╗███╗   ███╗ █████╗  ██████╗
██╔══██╗██╔════╝████╗  ██║██║████╗ ████║██╔══██╗██╔════╝
██║  ██║█████╗  ██╔██╗ ██║██║██╔████╔██║███████║██║
██║  ██║██╔══╝  ██║╚██╗██║██║██║╚██╔╝██║██╔══██║██║
██████╔╝███████╗██║ ╚████║██║██║ ╚═╝ ██║██║  ██║╚██████╗
╚═════╝ ╚══════╝╚═╝  ╚═══╝╚═╝╚═╝     ╚═╝╚═╝  ╚═╝ ╚═════╝
direct memory access // assaultcube 1.3.0.2 // local only
```

A DMA port of [AssaultMe](https://github.com/clouqs/assaultCube-internal). The game runs on one machine. This runs on the other.

```text
┌───────────┐            ┌────────┐            ┌─────────────────────┐
│ GAMING PC │─── PCIe ───│  FPGA  │─── USB ────│ DMA PC              │
│ ac_client │            └────────┘            │ MemProcFS + DenimAC │
└─────┬─────┘                                  └──────────┬──────────┘
      │                  ┌────────┐                       │
      └────── HDMI ─────►│ FUSER  │◄────── HDMI ──────────┘
                         └───┬────┘
                             ▼
                          MONITOR
```

## `// SCOPE`

Local and bot matches only. Connected to a server it goes dark: no player data, no writes beyond restoring the originals.

Read-only until you enable writes. Disable them or quit, and the original values come back.

## `// MODULES`

```text
ESP     boxes · health · armour · weapon · ammo · radar · snaplines · off-screen arrows
AIM     cone · priority · smoothing · prediction · auto-fire
MOD     health · ammo · recoil · spread · fire rate · speed · noclip · jump · FOV
FUSER   second display · exclusive or borderless
```

## `// RUN`

1. Gaming PC: AssaultCube `1.3.0.2` x86, bot match. Other builds are refused.
2. DMA PC: close anything else using the board, then run `bin\AssaultCube-DMA.exe` with `runtime\` next to it.
3. `INSERT` toggles the menu, `ESC` closes the overlay.

Aim and jump keys are read from the game: press them on the gaming PC. Profiles use the `AssaultMe.ini` keys.

```text
--device <name>       LeechCore device (default: fpga)
--no-overlay          do not start the overlay at launch
--diagnostic <log>    read-only check, written to <log>
```

## `// BUILD`

Windows, MinGW, Ninja. MSVC is untested.

```powershell
cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=g++
cmake --build build
ctest --test-dir build
```

`live_test <game dir> <empty home> <output>` drives the real game on a hidden desktop via `ReadProcessMemory`. It holds your mouse until it exits.

## `// STATUS`

```text
[ OK ]  core tests, synthetic game memory: 98 checks
[ OK ]  live game via ReadProcessMemory: reads, aim, modifiers, restore, ESP
[ ?? ]  save / return position: final live test not completed
[ -- ]  DMA hardware: never tested, read or write
[ -- ]  fuser overlay and menu: not checked on screen
```

Known issue: turning noclip off high up can leave you stuck in the map.

## `// THIRD PARTY`

Dear ImGui (MIT) · MemProcFS (AGPL-3.0) · LeechCore (GPL-3.0) · DLLs in `runtime/` under their own licenses.
