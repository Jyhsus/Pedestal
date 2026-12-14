# FourSwordsRecomp - Pedestal (Windows 64-bit alpha)

**Noncommercial use only** (PolyForm Noncommercial 1.0.0). This is an unofficial fan project; it is not made, endorsed or supported by Nintendo or Capcom.

## What you are downloading

This release has two files. Download both if you want the whole thing; only the first is needed to play.

| File | What it is | SHA-256 |
|---|---|---|
| `Pedestal-win64.zip` | The launcher and the tools that make the game on your PC. **It contains no game**: no ROM, no Nintendo BIOS, no code generated from the game, no game pictures or sound. | `80d90c22373292ed77b8bedf6895297fc31142c1a2c8fd6bcdd3d79b85417d72` |
| `Pedestal-fuentes-win64.zip` | The corresponding source (build recipes, patches and upstream code) of the free tools inside the first ZIP: 16 signed MSYS2 source packages, with `SHA256SUMS.txt`, `SIGNATURES.txt` and `SOURCES-README.txt`. About 328 MB; you do not need it to play. | `c45e9d2e15d5e1c1774177420784d429b946dab265357f7e009f36ae3ae4fd8f` |

## What you need

- Windows 10 or 11, 64-bit. About 1 GB of free disk space while the game is made (about 200 MB stay).
- **Your own copy** of the USA cartridge ROM of *The Legend of Zelda: A Link to the Past & Four Swords* (code `AZLE`, unzipped `.gba`, SHA-1 `a272055abbbf6c26b0cd54c87395d01699589161`). It is not provided here and never will be. No BIOS file is needed.

## How to use it

1. Extract the whole ZIP to an empty folder you can write to (not "Program Files").
2. Double-click `Pedestal.exe`. Windows may warn that the program is unsigned: this alpha is not code-signed.
3. Home -> Local play -> "Game files" -> "Choose ROM..." -> "Prepare the game". The first time takes a few minutes (about 2 to 6). Afterwards the game opens at once.

Read `READ-ME-FIRST.txt` in the ZIP (Spanish: `LEEME-PRIMERO.txt`): it explains where your saves are and how to back them up.

## Licences and source code

The program is PolyForm Noncommercial. The ZIP also carries free software from MSYS2 (GCC 16.2.0, binutils 2.47, MinGW-w64, GMP, MPFR, MPC, ISL, zlib, zstd, libiconv, ninja, SDL2 and others), unmodified. `licenses/TOOLS-PACKAGES.txt` names each package and version, `licenses/` holds the licence texts, and `SOURCE-OFFER.txt` says where the source is: in `Pedestal-fuentes-win64.zip` of this same release and at https://repo.msys2.org/mingw/sources/ . Source of this project: https://github.com/Jyhsus/FourSwordsRecomp (questions: open an issue there).

## Known limits of this alpha

Local play only (2 to 4 players on one PC); online play is not offered. Not yet tested on a PC without development tools, with every antivirus, on slow PCs or with a full disk. Rough edges are expected.
