<p align="center">
  <img src="assets/brand/pedestal-inciso.svg" alt="Pedestal" width="720">
</p>

<p align="center"><b>English</b> · <a href="README.es.md">Español</a></p>

**Local multiplayer for 2 to 4 players on one PC: _The Legend of Zelda: Four Swords_, natively recompiled.**

## [⬇️ Download for Windows](https://github.com/Jyhsus/Pedestal/releases)

Windows 64-bit · alpha · you bring your own ROM

> ⚠️ **Alpha.** Local multiplayer works; everything else is closed or planned.
> You need **your own ROM** of the US cartridge: it is not included and never will be.
> The program is not code-signed, so Windows may warn you. It has not been tested on a clean PC
> without development tools, nor with every antivirus, nor with several controllers handled by a
> person (see [PROGRESS.md](PROGRESS.md)). Expect rough edges.

## What works today

| Mode | Status | In this alpha |
|---|---|---|
| **Local play** (2–4 players, one PC) | ✅ Available | Split screen, a save file per player or Guest; the keyboard serves one player and every other player needs a controller; pause menu with volume and motion settings |
| **Single player** (Anniversary style) | 📋 Planned | Two virtual GBAs, you control one Link and the other follows |
| **Online play** (2–4 players) | 🔧 Not available | The engine's netcode exists, the game has not been tested online, and online progress would not be saved yet ([DESIGN](docs/DESIGN.md) §10) |
| **16:9 view** | 🔬 Experimental | Optional wide view with known limits ([DESIGN](docs/DESIGN.md) §11) |
| **Mods** | 🚧 In development | Not on the menu yet (a notice page only) |

## Roadmap

```mermaid
flowchart TB
    M1["M1<br/>Boot to file select"]:::done --> M2["M2<br/>Direct boot into Four Swords"]:::done --> M3["M3<br/>Two GBAs on one cable"]:::part --> L["Local multiplayer<br/>alpha"]:::done
    L --> M4["M4<br/>Single player"]:::todo --> M5["M5<br/>Online 2 to 4"]:::todo --> M6["M6<br/>Anniversary content research"]:::research
    classDef done fill:#2e7d32,stroke:#1b5e20,color:#ffffff
    classDef part fill:#f9a825,stroke:#f57f17,color:#000000
    classDef todo fill:#eceff1,stroke:#78909c,color:#000000
    classDef research fill:#6a1b9a,stroke:#4a148c,color:#ffffff
```

🟩 done · 🟨 done in one process, netplay path pending · ⬜ planned · 🟪 research, may be impossible.
Details and what has not been verified: [PROGRESS.md](PROGRESS.md).

## How it works

```mermaid
flowchart LR
    ZIP["Download<br/>(no game inside)"] --> APP["Pedestal.exe"]
    ROM["Your own ROM"] --> APP
    APP -->|"prepares once, on your PC"| GAME["FourSwordsRecomp.exe<br/>the game"]
    GAME --> PLAY["2 to 4 players"]
```

The game's ARM code is translated ahead of time into C++ and compiled into a normal program. The GBA hardware around it (graphics, sound, save chip, link cable) is modeled by [GBARecomp](https://github.com/mstan/gbarecomp).

## First start (Windows)

1. Download `Pedestal-win64.zip` from the [releases page](https://github.com/Jyhsus/Pedestal/releases) (SHA-256 sums are listed there) and extract **all of it** into an empty folder you can write to (not "Program Files").
2. Open **`Pedestal.exe`**.
3. Press **Play**, then "Choose ROM…" and pick your US ROM of *A Link to the Past & Four Swords* (code `AZLE`, unzipped `.gba`; SHA-1 in [baserom.md](baserom.md)). It is read where it is, never copied or changed.
4. Press "Prepare the game". **Only once:** it takes a few minutes and 1 GB of free space (about 200 MB stay).
5. Each player presses A (or Enter), picks a save file with up and down (X creates, renames or erases one) and presses A again: with 2 to 4 players all ready, the game starts.

No GBA BIOS file is needed (a free replacement is built in; its limits are in [DESIGN](docs/DESIGN.md) §8.2). `Read Me.txt` in the ZIP (English, then Spanish) says where your saves are and how to back them up.

From 0.0.3 on, the program asks GitHub for a newer release when it opens (nothing about you is sent) and says so in the menu; turn it off in Settings, General. Update downloads it, checks it and installs it in the same folder, without touching your saves, then makes the game again from your ROM. If Discord is open, your profile shows where you are (menu, or zone, floor and rupees) and with how many players; turn it off in Settings, General.
The ZIP holds **no game** and no Nintendo BIOS; it does carry free MSYS2 tools, with licences in `licenses/`, their source in the release's `Pedestal-sources-win64.zip` and the details in `SOURCE-OFFER.txt`.
The game made on your PC does contain code compiled from your ROM; how that should be described is still an open question ([PROGRESS](PROGRESS.md), "Distributing the alpha").

## Guides and documents

| Need | Read |
|---|---|
| Testing the alpha, step by step | [PLAYTEST](docs/PLAYTEST.md) |
| Design, evidence and packaging | [DESIGN](docs/DESIGN.md) |
| Milestones, pending and unverified | [PROGRESS](PROGRESS.md) |
| The expected ROM | [baserom.md](baserom.md) |
| Local engine patches | [patches](patches/README.md) |

## About the project

In 2002 *Four Swords* shipped on the same cartridge as *A Link to the Past* and needed 2–4 players, each with a GBA and a link cable. Pedestal plays it on one PC, and aims for a single-player mode later.

> **Built on [GBARecomp](https://github.com/mstan/gbarecomp) by Matthew Stan.** This project would not exist without it.
> Please ⭐ star and support it, and report framework bugs upstream.

## Building from source (Windows)

<details>
<summary>🛠️ Building from source (Windows)</summary>

Only needed if you want to build the game yourself instead of using the download above.

As in GBARecomp's own Windows guide, the recompiler is built with Visual
Studio's MSVC and the playable game with MSYS2 MinGW-w64.

Requirements: Git, Visual Studio 2022 or 2026 (Build Tools are enough) with
*Desktop development with C++*, CMake, and [MSYS2](https://www.msys2.org/) with
the MinGW64 toolchain and SDL2:

```sh
# in the MSYS2 MINGW64 shell
pacman -S --needed mingw-w64-x86_64-toolchain mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja mingw-w64-x86_64-SDL2
```

```powershell
git clone --recurse-submodules https://github.com/Jyhsus/Pedestal.git
cd Pedestal
# Local engine patches, in this order; CMake stops if one is missing
# (see patches/README.md)
git -C gbarecomp apply ../patches/gbarecomp/0001-runtime-request-quit.patch
git -C gbarecomp apply ../patches/gbarecomp/0002-link-hub-transfer-time-override.patch
git -C gbarecomp apply ../patches/gbarecomp/0003-host-window-gamepad-switch.patch
git -C gbarecomp apply ../patches/gbarecomp/0005-ppu-wide-candidate-init.patch
git -C gbarecomp apply ../patches/gbarecomp/0006-ppu-wide-bg-tile-rows.patch
git -C gbarecomp apply ../patches/gbarecomp/0007-host-window-host-ui.patch
git -C gbarecomp apply ../patches/gbarecomp/0008-runtime-builtin-bios.patch
git -C gbarecomp apply ../patches/gbarecomp/0009-session-lazy-local-devices.patch
git -C gbarecomp apply ../patches/gbarecomp/0010-session-light-device-catch-up.patch
git -C gbarecomp apply ../patches/gbarecomp/0011-session-cable-slice-cap-from-port-0.patch
git -C gbarecomp apply ../patches/gbarecomp/0012-host-window-external-window.patch
# Local launcher patches
git -C recomp-ui apply ../patches/recomp-ui/0001-launcher-host-ui.patch
git -C recomp-ui apply ../patches/recomp-ui/0002-launcher-gl-init-check.patch
git -C recomp-ui apply ../patches/recomp-ui/0003-launcher-external-window.patch
git -C recomp-ui apply ../patches/recomp-ui/0004-launcher-ui-zoom.patch

# 1. Build the recompiler (MSVC; use "Visual Studio 17 2022" for VS 2022)
cmake -S gbarecomp -B gbarecomp\build -G "Visual Studio 18 2026" -A x64
cmake --build gbarecomp\build --config Release --target gba_recompile

# 2. Put your files in place (never committed)
mkdir roms
copy "D:\path\to\your\AZLE.gba" roms\zelda_lttp_four_swords_usa.gba

# 3. Recompile the replacement BIOS once, then generate C++ from your ROM (~2 min)
powershell -ExecutionPolicy Bypass -File tools\regen_bios.ps1
powershell -ExecutionPolicy Bypass -File tools\regen.ps1

# 4. Build the game (MinGW64 + SDL2, windowed with the launcher)
$env:PATH = "C:\msys64\mingw64\bin;$env:PATH"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target FourSwordsRecomp

# 5. Run (C:\msys64\mingw64\bin must be on PATH for SDL2.dll and the C++ runtime)
.\build\FourSwordsRecomp.exe
```

For comparisons only, `-DFSR_FREE_BIOS=OFF` builds with your own retail BIOS
(`gbarecomp\bios\gba_bios.bin`, SHA-1
`300c20df6731a33952ded8c436f7f186d25d3492`), recompiled with
`cd gbarecomp; .\build\Release\gba_recompile.exe --bios bios\gba_bios.bin --config bios\gba_bios.toml`.
That step modifies a tracked placeholder inside the `gbarecomp` submodule
(`src/runtime/generated_bios/`). The file is derived from your BIOS: never
commit it, and never distribute that executable.

On Linux/macOS apply the same patches, then use `tools/regen_bios.sh`,
`tools/regen.sh` and a normal CMake build. The GBARecomp
[getting-started guide](https://github.com/mstan/gbarecomp/blob/main/docs/GETTING_STARTED.md)
covers toolchain problems. The alpha itself is Windows-only; a Linux build has not been tried.

</details>

## Repository layout

| Path | Contents |
|---|---|
| `gbarecomp/` | GBARecomp framework (git submodule) |
| `recomp-ui/` | Shared launcher UI (git submodule) |
| `game.toml` | Recompiler and runtime configuration for `AZLE` |
| `src/` | Game-owned code: entry point, Four Swords hooks, the launcher pages, local multiplayer |
| `tools/` | `regen.ps1` / `regen.sh` — regenerate C++ from your ROM; `package_pedestal.sh` — assembles the download |
| `packaging/` | Texts that ship with the download (read-me files, source offer, download page) |
| `patches/` | Local GBARecomp and launcher patches waiting for upstream (see its README) |
| `assets/brand/` | Provisional logo |
| `tests/` | Host-side tests (`ctest --test-dir build -R "^fs_"`: saves, split-screen layout, local settings, controllers) and input scripts for 2-4 linked GBAs |
| `symbols/` | Function/data names discovered during reverse engineering |
| `generated/` | Local generated C++ (git-ignored) |
| `docs/` | Design, roadmap, research notes, the playtest guide ([PLAYTEST.md](docs/PLAYTEST.md)) (English + Spanish) |

## Contributing

Help is very welcome, especially with reverse engineering (finding the game-select
routine, player object structures in RAM, the link protocol) and testing.
Engine problems belong in [GBARecomp's issue tracker](https://github.com/mstan/gbarecomp/issues);
Four Swords–specific problems belong here.

## Credits

* **[GBARecomp](https://github.com/mstan/gbarecomp)** — Matthew Stan and contributors: recompiler, runtime, launcher ([recomp-ui](https://github.com/mstan/recomp-ui)) and netplay.
* **[zeldaret/tmc](https://github.com/zeldaret/tmc)** — *The Minish Cap* decompilation, a reference for the shared Capcom/Flagship engine.
* **[recomp-net](https://github.com/RetroPortingToolKit/recomp-net)** and **[rbengine](https://github.com/RetroPortingToolKit/rbengine)** — networking and rollback used by GBARecomp.
* **[Cult-of-GBA/BIOS](https://github.com/Cult-of-GBA/BIOS)** — the freely licensed replacement BIOS built into the program.
* **[Noun Project](https://thenounproject.com)** icons, [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/), adapted for the controller pictures: *Xbox controller* by David Swanson, *Pro controller* by Eliran Bensadoun, *DualShock 4* by Simone Sciacovelli, *Controller* by Umar Irshad.

## License

[PolyForm Noncommercial 1.0.0](LICENSE), the same license as GBARecomp, which
this project builds on. Non-commercial use only.

*The Legend of Zelda*, *Four Swords* and *A Link to the Past* are trademarks of
Nintendo. This project is not affiliated with or endorsed by Nintendo or by
the GBARecomp authors.
