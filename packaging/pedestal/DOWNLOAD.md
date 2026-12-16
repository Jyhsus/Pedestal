# Pedestal 0.0.4 alpha - Windows 64-bit

**English** · [Español más abajo](#español)

## English

**Noncommercial use only** (PolyForm Noncommercial 1.0.0). This is an unofficial fan project; it is not made, endorsed or supported by Nintendo or Capcom.

### New since 0.0.3
- **One program in the folder:** after preparing, the game takes the place of `Pedestal.exe`.
- **New look** for the game files and preparing pages, with the four Links running while the game is made.
- A **Continue** button when it finishes: the menu opens in the same program.
- The program now shows its name, version and author in the Windows file properties.

Coming from 0.0.3: use **Update** in the program, or extract into a new, empty folder and copy your `saves` folder into it. The game is prepared again, once.

### What you are downloading

This release has two files. Download both if you want the whole thing; only the first is needed to play.

| File | What it is | SHA-256 |
|---|---|---|
| `Pedestal-win64.zip` | The launcher and the tools that make the game on your PC. **It contains no game**: no ROM, no Nintendo BIOS, no code generated from the game, no game pictures or sound. | `640ad3a20cbaebeea419887ab3b02895bf940b59e3547087d3cfa934a16bba63` |
| `Pedestal-sources-win64.zip` | The corresponding source (build recipes, patches and upstream code) of the free tools inside the first ZIP: 16 signed MSYS2 source packages, with `SHA256SUMS.txt`, `SIGNATURES.txt` and `SOURCES-README.txt`. About 328 MB; you do not need it to play. | `da6bf201aa581f8403dc700f7c8dfb9868f06072f984ff984657c44655775bff` |

### What you need

- Windows 10 or 11, 64-bit. About 1 GB of free disk space while the game is made (about 200 MB stay).
- **Your own copy** of the USA cartridge ROM of *The Legend of Zelda: A Link to the Past & Four Swords* (code `AZLE`, unzipped `.gba`, SHA-1 `a272055abbbf6c26b0cd54c87395d01699589161`). It is not provided here and never will be. No BIOS file is needed.

### How to use it

1. Extract the whole ZIP to an empty folder you can write to (not "Program Files"). Coming from an older version, copy your old `saves` folder into it.
2. Double-click `Pedestal.exe`. Windows may warn that the program is unsigned: this alpha is not code-signed.
3. Menu -> "Play" -> "Game files" -> "Choose ROM..." -> "Prepare the game". The first time takes a few minutes (about 2 to 6). When it finishes, press "Continue"; from then on the game opens at once.

Read `Read Me.txt` in the ZIP (English first, then Spanish): it explains where your saves are and how to back them up.

### Licences and source code

The program is PolyForm Noncommercial. The ZIP also carries free software from MSYS2 (GCC 16.2.0, binutils 2.47, MinGW-w64, GMP, MPFR, MPC, ISL, zlib, zstd, libiconv, ninja, SDL2 and others), unmodified. `licenses/TOOLS-PACKAGES.txt` names each package and version, `licenses/` holds the licence texts, and `SOURCE-OFFER.txt` says where the source is: in `Pedestal-sources-win64.zip` of this same release and at https://repo.msys2.org/mingw/sources/ . Source of this project: https://github.com/Jyhsus/Pedestal (questions: open an issue there).

### Known limits of this alpha

Local play only (2 to 4 players on one PC); online play is not offered. Not yet tested on a PC without development tools, with every antivirus, on slow PCs or with a full disk. Rough edges are expected.

---

## Español

**Solo uso no comercial** (PolyForm Noncommercial 1.0.0). Proyecto no oficial de aficionados; no lo hace, avala ni da soporte Nintendo ni Capcom.

### Novedades desde la 0.0.3
- **Un solo programa en la carpeta:** después de preparar, el juego ocupa el lugar de `Pedestal.exe`.
- **Aspecto nuevo** en las pantallas de archivos del juego y de preparación, con los cuatro Links corriendo mientras se crea el juego.
- Un botón **Continuar** al terminar: el menú se abre en el mismo programa.
- El programa muestra ahora su nombre, versión y autor en las propiedades del archivo de Windows.

Si vienes de la 0.0.3: usa **Actualizar** en el programa, o extrae en una carpeta nueva y vacía y copia en ella tu carpeta `saves`. El juego se prepara otra vez, una sola vez.

### Qué descargas

Esta publicación tiene dos archivos. Descarga los dos si quieres todo; para jugar solo hace falta el primero.

| Archivo | Qué es | SHA-256 |
|---|---|---|
| `Pedestal-win64.zip` | El launcher y las herramientas que crean el juego en tu PC. **No lleva el juego**: ni ROM, ni BIOS de Nintendo, ni código generado a partir del juego, ni imágenes ni sonido del juego. | `640ad3a20cbaebeea419887ab3b02895bf940b59e3547087d3cfa934a16bba63` |
| `Pedestal-sources-win64.zip` | El código fuente correspondiente (recetas de compilación, parches y código original) de las herramientas libres del primer ZIP: 16 paquetes fuente de MSYS2 firmados, con `SHA256SUMS.txt`, `SIGNATURES.txt` y `SOURCES-README.txt`. Unos 328 MB; no lo necesitas para jugar. | `da6bf201aa581f8403dc700f7c8dfb9868f06072f984ff984657c44655775bff` |

### Qué necesitas

- Windows 10 u 11 de 64 bits. Unos 1 GB libres mientras se crea el juego (quedan unos 200 MB).
- **Tu propia copia** de la ROM USA del cartucho *The Legend of Zelda: A Link to the Past & Four Swords* (código `AZLE`, `.gba` sin comprimir, SHA-1 `a272055abbbf6c26b0cd54c87395d01699589161`). Aquí no se da ni se dará. No hace falta ningún archivo de BIOS.

### Cómo usarlo

1. Extrae todo el ZIP en una carpeta vacía donde puedas escribir (no «Archivos de programa»). Si vienes de una versión anterior, copia en ella tu carpeta `saves`.
2. Haz doble clic en `Pedestal.exe`. Windows puede avisar de que el programa no está firmado: esta alfa no lleva firma de código.
3. Menú -> «Jugar» -> «Archivos del juego» -> «Elegir ROM...» -> «Preparar el juego». La primera vez tarda unos minutos (de 2 a 6). Al terminar, pulsa «Continuar»; desde entonces el juego abre al instante.

Lee `Read Me.txt` dentro del ZIP (primero en inglés y después en español): explica dónde están tus partidas y cómo copiarlas.

### Licencias y código fuente

El programa es PolyForm Noncommercial. El ZIP lleva también software libre de MSYS2 (GCC 16.2.0, binutils 2.47, MinGW-w64, GMP, MPFR, MPC, ISL, zlib, zstd, libiconv, ninja, SDL2 y otros), sin modificar. `licenses/TOOLS-PACKAGES.txt` nombra cada paquete y versión, `licenses/` tiene los textos de licencia y `SOURCE-OFFER.txt` dice dónde está el código: en `Pedestal-sources-win64.zip` de esta misma publicación y en https://repo.msys2.org/mingw/sources/ . Código de este proyecto: https://github.com/Jyhsus/Pedestal (preguntas: abre un issue allí).

### Límites conocidos de esta alfa

Solo juego local (2 a 4 jugadores en un PC); el juego en línea no se ofrece. Aún sin probar en un PC sin herramientas de desarrollo, con todos los antivirus, en PC lentos ni con el disco lleno. Espera asperezas.
