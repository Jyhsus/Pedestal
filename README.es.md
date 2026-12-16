<p align="center">
  <img src="assets/brand/pedestal-inciso.svg" alt="Pedestal" width="720">
</p>

<p align="center"><a href="README.md">English</a> · <b>Español</b></p>

**Multijugador local de 2 a 4 jugadores en un PC: _The Legend of Zelda: Four Swords_, recompilado de forma nativa.**

## [⬇️ Descargar para Windows](https://github.com/Jyhsus/Pedestal/releases)

Windows de 64 bits · alfa · la ROM la pones tú

> ⚠️ **Alfa.** El multijugador local funciona; lo demás está cerrado o planeado.
> Necesitas **tu propia ROM** del cartucho USA: no se incluye ni se incluirá.
> El programa no lleva firma de código, así que Windows puede avisarte. No se ha probado en un PC limpio
> sin herramientas de desarrollo, ni con todos los antivirus, ni con varios mandos manejados por una
> persona (mira [PROGRESS.es.md](PROGRESS.es.md)). Espera asperezas.

## Qué funciona hoy

| Modo | Estado | En esta alfa |
|---|---|---|
| **Multijugador local** (2–4 jugadores, un PC) | ✅ Disponible | Pantalla dividida, una partida por jugador o Invitado; el teclado es de un solo jugador y los demás necesitan un mando; menú de pausa con volumen y ajustes de movimiento |
| **Un jugador** (estilo Anniversary) | 📋 Planeado | Dos GBAs virtuales: controlas un Link y el otro te sigue |
| **Juego en línea** (2–4 jugadores) | 🔧 No disponible | El netcode del motor existe, el juego no se ha probado en línea y el progreso en línea aún no se guardaría ([DESIGN](docs/DESIGN.es.md) §10) |
| **Vista 16:9** | 🔬 Experimental | Vista ancha opcional con límites conocidos ([DESIGN](docs/DESIGN.es.md) §11) |
| **Mods** | 🚧 En desarrollo | Aún no está en el menú (solo una página de aviso) |

## Hoja de ruta

```mermaid
flowchart TB
    M1["M1<br/>Llegar a la selección de partida"]:::done --> M2["M2<br/>Arranque directo en Four Swords"]:::done --> M3["M3<br/>Dos GBAs en un cable"]:::part --> L["Multijugador local<br/>alpha"]:::done
    L --> M4["M4<br/>Un jugador"]:::todo --> M5["M5<br/>En línea 2 a 4"]:::todo --> M6["M6<br/>Contenido Anniversary (estudio)"]:::research
    classDef done fill:#2e7d32,stroke:#1b5e20,color:#ffffff
    classDef part fill:#f9a825,stroke:#f57f17,color:#000000
    classDef todo fill:#eceff1,stroke:#78909c,color:#000000
    classDef research fill:#6a1b9a,stroke:#4a148c,color:#ffffff
```

🟩 hecho · 🟨 hecho en un proceso, falta la vía netplay · ⬜ planeado · 🟪 investigación, puede ser imposible.
Detalles y lo no verificado: [PROGRESS.es.md](PROGRESS.es.md).

## Cómo funciona

```mermaid
flowchart LR
    ZIP["Descarga<br/>(sin el juego)"] --> APP["Pedestal.exe"]
    ROM["Tu propia ROM"] --> APP
    APP -->|"prepara una vez, en tu PC"| GAME["FourSwordsRecomp.exe<br/>el juego"]
    GAME --> PLAY["2 a 4 jugadores"]
```

El código ARM del juego se traduce de antemano a C++ y se compila como un programa normal. El hardware de la GBA (gráficos, sonido, memoria de guardado, cable Link) lo modela [GBARecomp](https://github.com/mstan/gbarecomp).

## Primer arranque (Windows)

1. Descarga `Pedestal-win64.zip` de la [página de publicaciones](https://github.com/Jyhsus/Pedestal/releases) (allí están los SHA-256) y extrae **todo** en una carpeta vacía donde puedas escribir (no «Archivos de programa»).
2. Abre **`Pedestal.exe`**.
3. Pulsa **Jugar**, después «Elegir ROM...» y elige tu ROM USA de *A Link to the Past & Four Swords* (código `AZLE`, `.gba` sin comprimir; SHA-1 en [baserom.md](baserom.md)). Se lee donde está: no se copia ni se modifica.
4. Pulsa «Preparar el juego». **Solo una vez:** tarda unos minutos y pide 1 GB libre (quedan unos 200 MB).
5. Cada jugador pulsa A (o Intro), elige partida con arriba y abajo (X crea, renombra o borra) y pulsa A otra vez: con 2 a 4 jugadores listos, la partida empieza.

No hace falta ningún archivo de BIOS de GBA (lleva una libre de sustitución; sus límites, en [DESIGN](docs/DESIGN.es.md) §8.2). `Read Me.txt`, en el ZIP (primero en inglés, luego en español), dice dónde están tus partidas y cómo copiarlas.

Desde la 0.0.3, el programa pregunta a GitHub al abrirse si hay una versión nueva (no se envía nada tuyo) y lo avisa en el menú; se apaga en Ajustes, General. Actualizar la descarga, la comprueba y la instala en la misma carpeta, sin tocar tus partidas, y después vuelve a hacer el juego desde tu ROM. Con Discord abierto, tu perfil muestra dónde estás (menú, o zona, piso y rupias) y con cuántos jugadores; se apaga en Ajustes, General.
El ZIP **no lleva el juego** ni BIOS de Nintendo; sí lleva herramientas libres de MSYS2, con sus licencias en `licenses/`, su código fuente en `Pedestal-sources-win64.zip` de la publicación y los detalles en `SOURCE-OFFER.txt`.
El juego creado en tu PC sí contiene código compilado a partir de tu ROM; cómo describirlo sigue siendo una cuestión abierta ([PROGRESS](PROGRESS.es.md), «Distribuir la alfa»).

## Guías y documentos

| Necesitas | Lee |
|---|---|
| Probar la alfa, paso a paso | [PLAYTEST](docs/PLAYTEST.es.md) |
| Diseño, evidencias y empaquetado | [DESIGN](docs/DESIGN.es.md) |
| Hitos, pendientes y lo no verificado | [PROGRESS](PROGRESS.es.md) |
| La ROM esperada | [baserom.md](baserom.md) |
| Parches locales del motor | [patches](patches/README.es.md) |

## Sobre el proyecto

En 2002 *Four Swords* salió en el mismo cartucho que *A Link to the Past* y pedía de 2 a 4 jugadores, cada uno con una GBA y cable Link. Pedestal lo juega en un solo PC y quiere añadir más adelante un modo de un jugador.

> **Construido sobre [GBARecomp](https://github.com/mstan/gbarecomp), de Matthew Stan.** Este proyecto no existiría sin él.
> Dale ⭐ y apóyalo, y reporta allí los errores del framework.

## Compilar desde el código (Windows)

<details>
<summary>🛠️ Compilar desde el código (Windows)</summary>

Solo hace falta si quieres compilar el juego tú mismo en vez de usar la descarga de arriba.

Igual que en la guía de Windows de GBARecomp, el recompilador se compila con
MSVC de Visual Studio y el juego jugable con MinGW-w64 de MSYS2.

Requisitos: Git, Visual Studio 2022 o 2026 (bastan las Build Tools) con
*Desarrollo para el escritorio con C++*, CMake, y [MSYS2](https://www.msys2.org/)
con el toolchain MinGW64 y SDL2:

```sh
# en la consola MSYS2 MINGW64
pacman -S --needed mingw-w64-x86_64-toolchain mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja mingw-w64-x86_64-SDL2
```

```powershell
git clone --recurse-submodules https://github.com/Jyhsus/Pedestal.git
cd Pedestal
# Parches locales del motor, en este orden; CMake se detiene si falta alguno
# (ver patches/README.es.md)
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
# Parches locales del launcher
git -C recomp-ui apply ../patches/recomp-ui/0001-launcher-host-ui.patch
git -C recomp-ui apply ../patches/recomp-ui/0002-launcher-gl-init-check.patch
git -C recomp-ui apply ../patches/recomp-ui/0003-launcher-external-window.patch
git -C recomp-ui apply ../patches/recomp-ui/0004-launcher-ui-zoom.patch

# 1. Compilar el recompilador (MSVC; usa "Visual Studio 17 2022" con VS 2022)
cmake -S gbarecomp -B gbarecomp\build -G "Visual Studio 18 2026" -A x64
cmake --build gbarecomp\build --config Release --target gba_recompile

# 2. Colocar tus archivos (nunca se suben)
mkdir roms
copy "D:\ruta\a\tu\AZLE.gba" roms\zelda_lttp_four_swords_usa.gba

# 3. Recompilar una vez la BIOS de sustitución y generar C++ desde tu ROM (~2 min)
powershell -ExecutionPolicy Bypass -File tools\regen_bios.ps1
powershell -ExecutionPolicy Bypass -File tools\regen.ps1

# 4. Compilar el juego (MinGW64 + SDL2, con ventana y launcher)
$env:PATH = "C:\msys64\mingw64\bin;$env:PATH"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target FourSwordsRecomp

# 5. Ejecutar (C:\msys64\mingw64\bin debe estar en el PATH por SDL2.dll y el runtime de C++)
.\build\FourSwordsRecomp.exe
```

Solo para comparaciones, `-DFSR_FREE_BIOS=OFF` compila con tu propia BIOS
original (`gbarecomp\bios\gba_bios.bin`, SHA-1
`300c20df6731a33952ded8c436f7f186d25d3492`), recompilada con
`cd gbarecomp; .\build\Release\gba_recompile.exe --bios bios\gba_bios.bin --config bios\gba_bios.toml`.
Ese paso modifica un archivo de relleno versionado dentro del submódulo
`gbarecomp` (`src/runtime/generated_bios/`). El archivo deriva de tu BIOS: nunca
lo subas ni distribuyas ese ejecutable.

En Linux/macOS aplica los mismos parches y usa `tools/regen_bios.sh`,
`tools/regen.sh` y una compilación normal de CMake. La
[guía de inicio de GBARecomp](https://github.com/mstan/gbarecomp/blob/main/docs/GETTING_STARTED.md)
cubre los problemas de herramientas. La alfa es solo para Windows; no se ha probado una compilación para Linux.

</details>

## Estructura del repositorio

| Ruta | Contenido |
|---|---|
| `gbarecomp/` | Framework GBARecomp (submódulo git) |
| `recomp-ui/` | Interfaz del launcher compartida (submódulo git) |
| `game.toml` | Configuración del recompilador y del runtime para `AZLE` |
| `src/` | Código propio: punto de entrada, hooks de Four Swords, las páginas del launcher, el multijugador local |
| `tools/` | `regen.ps1` / `regen.sh` — regenerar C++ desde tu ROM; `package_pedestal.sh` — arma la descarga |
| `packaging/` | Textos que van con la descarga (archivos léeme, oferta de código fuente, página de descarga) |
| `patches/` | Parches locales de GBARecomp y del launcher a la espera de upstream (ver su README) |
| `assets/brand/` | Logo provisional |
| `tests/` | Pruebas del lado del host (`ctest --test-dir build -R "^fs_"`: guardados, distribución de pantallas, ajustes locales, mandos) y guiones de entrada para 2-4 GBAs enlazadas |
| `symbols/` | Nombres de funciones/datos descubiertos con ingeniería inversa |
| `generated/` | C++ generado localmente (ignorado por git) |
| `docs/` | Diseño, hoja de ruta, notas de investigación, la guía de pruebas con personas ([PLAYTEST.es.md](docs/PLAYTEST.es.md)) (inglés y español) |

## Contribuir

Toda ayuda es bienvenida, sobre todo en ingeniería inversa (encontrar la rutina de
selección de juego, las estructuras de los jugadores en RAM, el protocolo Link) y
en pruebas. Los problemas del motor van al
[issue tracker de GBARecomp](https://github.com/mstan/gbarecomp/issues); los
específicos de Four Swords, aquí.

## Créditos

* **[GBARecomp](https://github.com/mstan/gbarecomp)** — Matthew Stan y colaboradores: recompilador, runtime, launcher ([recomp-ui](https://github.com/mstan/recomp-ui)) y netplay.
* **[zeldaret/tmc](https://github.com/zeldaret/tmc)** — decompilación de *The Minish Cap*, referencia para el motor compartido de Capcom/Flagship.
* **[recomp-net](https://github.com/RetroPortingToolKit/recomp-net)** y **[rbengine](https://github.com/RetroPortingToolKit/rbengine)** — red y rollback que usa GBARecomp.
* **[Cult-of-GBA/BIOS](https://github.com/Cult-of-GBA/BIOS)** — la BIOS de sustitución con licencia libre incorporada al programa.
* Iconos de **[Noun Project](https://thenounproject.com)**, [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/), adaptados para los dibujos de los mandos: *Xbox controller* de David Swanson, *Pro controller* de Eliran Bensadoun, *DualShock 4* de Simone Sciacovelli, *Controller* de Umar Irshad.

## Licencia

[PolyForm Noncommercial 1.0.0](LICENSE), la misma licencia que GBARecomp, sobre
el que se construye este proyecto. Solo uso no comercial.

*The Legend of Zelda*, *Four Swords* y *A Link to the Past* son marcas de
Nintendo. Este proyecto no está afiliado ni respaldado por Nintendo ni por los
autores de GBARecomp.
