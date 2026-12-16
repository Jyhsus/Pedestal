# Parches locales a los submódulos

*English version: [README.md](README.md)*

Los cambios del motor van en [GBARecomp](https://github.com/mstan/gbarecomp).
Hasta que se aceptan allí, viven aquí como parche, redactado como un pull
request para upstream (asunto, descripción y diff), y se aplican al árbol de
trabajo del submódulo. El puntero del submódulo sigue en un commit de
upstream, así que los clones funcionan.

Aplícalos después de clonar o de actualizar el submódulo:

```sh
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
git -C recomp-ui apply ../patches/recomp-ui/0001-launcher-host-ui.patch
git -C recomp-ui apply ../patches/recomp-ui/0002-launcher-gl-init-check.patch
git -C recomp-ui apply ../patches/recomp-ui/0003-launcher-external-window.patch
git -C recomp-ui apply ../patches/recomp-ui/0004-launcher-ui-zoom.patch
git -C recomp-ui apply ../patches/recomp-ui/0005-keybinds-gba-defaults.patch
```

El parche del launcher es el mismo tipo de archivo para
[recomp-ui](https://github.com/mstan/recomp-ui): tampoco hagas commits dentro
de `recomp-ui`, y es normal que `git status` muestre `m recomp-ui`.

El número 0004 no está en este repositorio (un parche local, sin publicar).

0006 depende de 0005: aplícalo después de 0005. Se escribió y midió sobre él,
y CMake lo comprueba después de la comprobación de 0005, así que un árbol sin
0005 se detiene ahí. Como texto también se aplica sin 0005, cosa que no se ha
compilado ni probado. Se midió con el parche 0004, sin publicar, también
aplicado; este archivo conserva una línea de contexto para aplicarse sin él. La
pila de este repositorio (0001–0003, 0005, 0006) se compiló y comprobó el 27
nov 2026, sin medir tiempos (docs/DESIGN.es.md §10).

0007 está escrito sobre 0003: aplícalo después de 0003 y quítalo antes de
quitar 0003. 0008 está escrito sobre 0001–0007: aplícalo el último. Con el
parche 0004, sin publicar, también aplicado, los siete parches se aplicaron en
orden a una copia limpia de las fuentes fijadas del motor el 28 nov 2026 y
coincidieron con el árbol en uso, y los ocho hicieron lo mismo el 30 nov 2026. La pila tal como se publica aquí,
sin el 0004 (0001–0003, 0005–0008 y recomp-ui 0001), se aplicó a un clon limpio
en las revisiones fijadas el 2 dic 2026; compilaron las fuentes propias del
programa y las pruebas fs_*, y las 8 pruebas fs_* pasaron. El ejecutable
completo no se enlazó en esa copia.

0009 solo cambia `multiplayer_session.cpp` y `runtime_bus_bridge.*`, que no toca
ningún otro parche; se aplica por sí solo a las fuentes fijadas (comprobado el 8
dic 2026). 0010 está escrito sobre 0009 y cambia los mismos archivos: aplícalo
después de 0009. 0009 y 0010 se aplican por sí solos a las fuentes fijadas;
con el 0004 no publicado también aplicado, 0001–0010, aplicados en orden a
fuentes fijadas limpias, coincidieron con los archivos en uso (ambas cosas
comprobadas el 8 dic 2026). 0011 vuelve a cambiar `multiplayer_session.cpp`:
aplícalo después de 0010. 0001–0011, aplicados en orden a fuentes fijadas
limpias, coincidieron con los archivos en uso (comprobado el 8 dic 2026).

0012 está escrito sobre 0007 y 0008: aplícalo después. El 0003 de recomp-ui va después de 0001 y 0002.
Los dos se generaron el 14 dic 2026 contra el árbol en uso; no se comprobó aplicarlos a un clon limpio.

CMake se detiene con un mensaje si falta un parche necesario. No hagas commits
dentro de `gbarecomp`; es normal que `git status` muestre `m gbarecomp` (el paso
de la BIOS también cambia un archivo allí).

| Parche | Motivo | Upstream |
|---|---|---|
| `gbarecomp/0001-runtime-request-quit.patch` | `gbarecomp::request_quit()` termina `run_game()` de forma limpia desde un hook, para que salir de Four Swords vuelva al launcher con la partida guardada en disco (docs/DESIGN.es.md §8.1) | PR pendiente |
| `gbarecomp/0002-link-hub-transfer-time-override.patch` | `GbaLinkHub::set_multiplayer_transfer_cycles()` permite a un juego acortar una transferencia por cable; Four Swords usa 5.243 ciclos con 2-4 GBAs, o el saludo del lobby nunca termina (docs/DESIGN.es.md §9-10) | PR pendiente |
| `gbarecomp/0003-host-window-gamepad-switch.patch` | `HostWindow::set_gamepad_enabled()` apaga el mando propio de la ventana, para que el multijugador local dé a cada jugador su mando y ningún dispositivo mueva a dos jugadores (docs/DESIGN.es.md §10) | PR pendiente |
| `gbarecomp/0005-ppu-wide-candidate-init.patch` | El compositor ampliado inicializa solo las columnas que usa, en lugar de dos matrices de 1280 elementos en cada línea; mismos píxeles y menos CPU en cualquier vista ampliada. Escrito y medido con el parche 0004, sin publicar, también aplicado; la pila sin él se compiló y comprobó el 27 nov 2026, sin medir tiempos | Sin enviar. 26 nov 2026: salida idéntica en 20.000 estados aleatorios y en juego; cerca de 0,9–1,1 ms menos por frame con cuatro vistas 16:9 (docs/DESIGN.es.md §10) |
| `gbarecomp/0006-ppu-wide-bg-tile-rows.patch` | En las 240 columnas nativas de un fondo que ningún proveedor de coordenadas cubre, el compositor ampliado lee cada entrada de mapa y cada fila de tile una sola vez y salta las filas transparentes, en lugar de repetir la búsqueda en cada píxel; mismos píxeles, mismas llamadas a los proveedores y menos CPU en cualquier vista ampliada | Sin enviar. Aceptado por el responsable el 27 nov 2026 dentro de las condiciones probadas. 27 nov 2026: salida idéntica en 6.052 escenas construidas, 20.000 estados aleatorios y repeticiones; cerca de 1,7–2,0 ms menos por frame en juego y menú con cuatro vistas 16:9; p99 sin medir; tiempos de un árbol con el 0004 sin publicar (docs/DESIGN.es.md §10) |
| `gbarecomp/0007-host-window-host-ui.patch` | `HostWindow::set_host_ui()` permite a un juego recibir antes los eventos de la ventana y dibujar sobre la imagen, y `set_screen_model()` cambia el color de pantalla de una ventana abierta; lo usa el menú de pausa del juego local, que además evita que Esc termine la sesión (docs/DESIGN.es.md §12). Sin una interfaz registrada no cambia nada | Sin enviar (28 nov 2026) |
| `gbarecomp/0008-runtime-builtin-bios.patch` | `RunOptions::builtin_bios` permite que un juego incorpore al programa una BIOS de sustitución con licencia libre: no se pide, lee ni recuerda ningún archivo de BIOS, el launcher no muestra la fila de BIOS y el juego local acepta la imagen (docs/DESIGN.md §8.2). Sin él nada cambia; el ejecutor en línea no se modifica | Sin enviar (30 nov 2026) |
| `gbarecomp/0009-session-lazy-local-devices.patch` | Una sesión multijugador avanzaba todos los dispositivos de todas las GBA en cada pasada del planificador (unas 13 000 pasadas por fotograma con cuatro GBA). Ahora solo los puertos serie avanzan en cada pasada; los demás dispositivos de cada GBA se ponen al día cuando les toca un evento, antes de que esa GBA ejecute y al final del fotograma. Mismos instantes de evento, así que la misma emulación (docs/DESIGN.es.md §10) | Sin enviar. 8 dic 2026: un build instrumentado con la misma lógica dio hashes de estado, imagen y audio idénticos en dos repeticiones de 4 GBA (7800 y 11 500 fotogramas); este parche, en el build del juego, recorrió la repetición de 11 500 fotogramas con las mismas líneas de estado cada 600 fotogramas (sin hashes). Mediana de 0,8–1,6 ms menos por fotograma con 4 GBA (builds instrumentados), más rápido en 5 de 6 pares por escenario, medido con el PC en uso; sin medir con el equipo quieto ni con 2–3 GBA |
| `gbarecomp/0010-session-light-device-catch-up.patch` | Con 0009, poner al día los dispositivos de una GBA seguía haciendo un bind completo (contexto ARM, pila de retornos, reinicio de las pruebas de espera), unos 40 000 por fotograma con cuatro GBA. Los dispositivos nunca usan el estado de la CPU, así que ahora la puesta al día solo selecciona el bus, el vídeo y la temporización de esa GBA; cada GBA sigue recibiendo un bind completo antes de ejecutar. Se omite vaciar un mapa de sitios de espera que ya está vacío (docs/DESIGN.es.md §10). Aplícalo después de 0009 | Sin enviar. 8 dic 2026: un build instrumentado con el mismo cambio dio hashes de estado, imagen y audio idénticos a los del build con 0009 en dos repeticiones de 4 GBA (7800 y 11 500 fotogramas). Mediana de 0,65 ms (tutorial, 6 de 6 pares) y 0,47 ms (tramo del bosque, 5 de 6; un par con un pico del equipo fue 1,5 ms más lento) menos por fotograma que con 0009 con 4 GBA (builds instrumentados), con el PC en uso; sin medir en el build normal del juego, con el equipo quieto ni con 2–3 GBA |
| `gbarecomp/0011-session-cable-slice-cap-from-port-0.patch` | Con tramos nativos, el tramo de cada GBA acababa como mucho 63 ciclos después del ciclo de la sesión, para que ninguna transferencia de cable iniciada entretanto pudiera completarse antes de que otra GBA parase; con cuatro GBA este tope causaba la mayoría de los ~18 700 tramos por fotograma. Solo el puerto 0 puede iniciar una transferencia de cable, así que los 63 ciclos se cuentan ahora desde el reloj del propio puerto 0 (o desde el ciclo de la sesión cuando una interrupción pendiente lo despierta); el puerto 0 no lleva tope, y nadie lo lleva mientras el puerto 0 está en espera sin nada pendiente. El inalámbrico sigue con 63. Una comprobación lanza un error si una transferencia fuera a completarse antes del límite del tramo de alguna GBA (docs/DESIGN.es.md §10). Aplícalo después de 0010 | Sin enviar. 8 dic 2026: un build instrumentado con el mismo cambio dio hashes de estado, imagen y audio idénticos a los del build con 0010 en dos repeticiones de 4 GBA (7800 y 11 500 fotogramas); la comprobación nunca saltó; tramos por fotograma 18 782 → 8827 (tutorial). Media de 1,3–1,6 ms menos por fotograma que con 0010 (5 de 6 pares en cada ventana), sin superar la dispersión entre pares porque el equipo alternaba entre un estado rápido y uno lento entre ejecuciones; entre ejecuciones en el mismo estado del equipo, más rápido en las 15 comparaciones (5–22 %). 9 dic 2026: repeticiones del tutorial con 2 y 3 GBA (7800 fotogramas) dieron hashes idénticos a 0010 y la comprobación nunca saltó. 9 dic 2026: Con la BIOS original (un build de referencia local `FSR_FREE_BIOS=OFF`, build del juego sin hashes), la repetición del tutorial con 4 GBA enlazó en la sala y entró en la fase con las mismas líneas de estado de juego que con 0010 y sin errores del cable ni de la comprobación; la repetición del bosque, grabada arrancando con la BIOS de sustitución, terminó en el fotograma 1004 con las dos, así que ahí no comprobó nada. Sin comprobar con inalámbrico ni jugando |
| `gbarecomp/0012-host-window-external-window.patch` | `HostWindow::set_external_window()` permite a un juego dibujar en una ventana suya (nunca destruida, renderizador OpenGL, pantalla completa a cargo del juego, F11) y `set_fade()` oscurece la imagen; va sobre 0007 y 0008 | | Local (14 dic 2026) |
| `recomp-ui/0001-launcher-host-ui.patch` | `launcher_backend_set_host_ui()` permite a un juego dibujar la cabecera, las páginas y el pie del launcher, fijar su tema y sus fuentes, y arrancar la partida con las comprobaciones del propio botón PLAY; `launcher_backend_browse_rom()` (30 nov 2026) abre el selector de ROM original desde un botón del juego; la usan las páginas Sala (docs/DESIGN.es.md §12). Además, dos ganchos de prueba: las teclas de guion llegan al backend SDL2, y un mando virtual, que puede declarar los identificadores USB de un fabricante. Un juego que no se registre conserva el launcher original | Sin enviar (27 nov 2026) |
| `recomp-ui/0002-launcher-gl-init-check.patch` | El launcher ignoraba el valor que devuelve `ImGui_ImplOpenGL3_Init()`: en una ventana sin OpenGL 3 (sin controlador, una máquina virtual) la siguiente carga de textura se cerraba con `0xC0000005`. Ahora el fallo se registra con el renderizador y la versión, se avisa al anfitrión con el nuevo callback `LauncherHostUi.gl_failed` (sin él, un cuadro de mensaje simple en inglés), el launcher se cierra antes de cargar ninguna textura y `launcher_backend_gl_failed()` dice al anfitrión que salga con un código de error. Se aplica después del 0001 (3 dic 2026; comprobado en Windows Sandbox, PROGRESS) | Sin enviar (3 dic 2026) |
| `recomp-ui/0003-launcher-external-window.patch` | `launcher_platform_set_external_window()`: el launcher dibuja en la ventana del juego y ni la redimensiona, ni la destruye, ni cierra SDL | | Local (14 dic 2026) |
| `recomp-ui/0004-launcher-ui-zoom.patch` | `launcher_platform_set_ui_zoom()`: el anfitrión dibuja el launcher más grande que la escala del escritorio, hasta donde sigue cabiendo su disposición mínima. Escrito sobre 0003: se aplica después y se quita antes | | Local (14 dic 2026) |
| `recomp-ui/0005-keybinds-gba-defaults.patch` | Teclas por defecto del teclado para la Game Boy Advance: A en Z, B en X, L en A, R en S, Start en Intro, Select en Retroceso; `x` e `y` sin tecla. Solo los valores por defecto: un `keybinds.ini` existente conserva sus teclas (docs/DESIGN.es.md §12) | | Local (15 dic 2026) |

Cuando upstream acepte un parche, actualiza el submódulo a una versión que lo
incluya y borra el archivo del parche, su fila aquí y la comprobación de CMake.
