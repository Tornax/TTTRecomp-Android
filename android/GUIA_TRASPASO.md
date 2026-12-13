# Guía de traspaso: port de Android de TTTRecomp

Para MarquitoK o para quien quiera reutilizar este trabajo. Estado a 13 de diciembre de 2026. Es GPL-3, como el
original: toma lo que te sirva. El repositorio no contiene archivos del juego ni código generado a partir de él.

Si solo te interesan los arreglos para PC, ve a [Lo que también sirve para PC](#lo-que-también-sirve-para-pc).

## Ramas

| Rama | Qué es |
|------|--------|
| `android-port` | Port con OpenGL ES. Incluye el `main` original hasta `5e74a2c` (8-12-2026). |
| `android-vulkan` | `android-port` más un backend de Vulkan **experimental** (2 commits). |

La instaladora publicada en Releases (0.3.0-alpha) es anterior a los últimos cambios (botón de cambio en batallas PD,
arreglos de disco, preajustes gráficos, registro de medición) y no lleva Vulkan.

## Qué está hecho

| Parte | Dónde |
|-------|-------|
| Runtime sobre SDL2 + OpenGL ES 3.2 (Windows conserva su ruta Win32) | `runtime/platform.h`, `ui/window_sdl.inc`, `gpu/gl.h` |
| Fibras en ensamblador AArch64 | `runtime/core/fiber_asm.h` |
| Teclado, mandos y táctil sobre el motor de entrada de PC | `input/sdl_compat.h`, `input/devices_sdl.inc` |
| Menú táctil (el F1 de PC), editor de controles, asignación de botones, preajustes | `ui/menu_sdl.inc` |
| El GE en su propio hilo y GL en otro | `gpu/ge_thread.h`, `gpu/workq.h`; diseño en [PLAN_HILO_GE.md](PLAN_HILO_GE.md) |
| Online, LAN y biblioteca de mods con libcurl | `net/online_curl.inc`, `ui/library_*.inc` |
| APK instaladora: compila el juego en el teléfono desde la ISO del usuario | `android/instalador/`, `android/rt_lib.py`; diseño en [PLAN_INSTALADOR.md](PLAN_INSTALADOR.md) |

## Compilar

Las dos formas (instaladora, o a mano en Termux) están en [README_ANDROID.md](../README_ANDROID.md). Scripts:
`tools/build_from_iso.py` (traduce y compila), `android/mk_termux.sh` (recompila el runtime), `android/build_apk.py`
(APK) y `android/install_data.sh` (datos al teléfono).

El `Makefile` generado no sigue los `.inc` de `ui/` ni de `gpu/`: tras tocar uno, pasa su objeto a `mk_termux.sh`
(por ejemplo `sh android/mk_termux.sh window.o gpu.o`).

## Trampas que ya costaron tiempo

- **Botones táctiles.** Cada disco se dibujaba con un triángulo de pantalla completa y `discard`: 32 pantallas por
  cuadro. Con scissor salen los mismos píxeles con un 37 % menos de GPU en combate (commit `a19c0c4`). Es lo primero
  que mirar si haces controles propios.
- **Reloj.** En ARM, leer `steady_clock` por cada orden del GE costaba un 10-14 % del hilo. Se lee `CNTVCT_EL0` (`perf.h`).
- **Esperas activas.** Dan calor y el teléfono baja frecuencias. Fuera de Windows se duerme con `nanosleep`.
- **Coma flotante.** clang en ARM64 fusiona multiplicación y suma, y la VFPU redondea distinto que en PC
  (`vfpu_fp_contract.patch`).
- **Java/JNI desde una fibra.** No se puede entrar (ART aborta). La vibración, por ejemplo, se pide al hilo principal.
- **Contextos GL en hilos de trabajo.** En Android, `SDL_GL_MakeCurrent(NULL, ctx)` dice que ha ido bien sin activar
  nada. Se comprueba con EGL y se usa `eglMakeCurrent` sin superficie (`gl.h`).
- **Acelerómetro.** SDL lo ofrece como joystick: `SDL_HINT_ACCELEROMETER_AS_JOYSTICK=0`.
- **`/sdcard` es lento** (FUSE). Listar con `readdir` + `fstatat` y precargar en varios hilos bajó la revisión del
  arranque de 7,6 a 1,7 s.
- **Soltar al juego antes del intercambio de buffers** daba parpadeos negros en Adreno (faltaría una valla entre
  contextos). Está apagado; `TTT_EARLY_RELEASE=1` lo enciende.
- **Framebuffer fetch para la máscara de bits y ABSDIFF.** Probado: un 60-94 % más de GPU en Adreno 830. Descartado
  (`android/experimentos/fbf_mask_absdiff.patch`).

## Cómo medir

- El teléfono baja el reloj por calor, así que comparar dos ejecuciones engaña. `TTT_AB=CLAVE=VALOR` alterna un ajuste
  dentro de la misma partida.
- Sin pantalla desde Termux, con el driver del teléfono: `TTT_NATIVE_EGL=1` (`TTT_NATIVE_VK=1` para Vulkan).
- En Adreno las consultas de tiempo de GPU devuelven basura. Las líneas `perf` del registro usan los contadores `kgsl`.
- Un archivo `medir.txt` en `generated/src` (o `TTT_MEDIR=1`) escribe `medicion_cuadros.csv`, una línea por cuadro.
- Los `TTT_*` de `graphics.cfg` mandan sobre las variables de entorno y se aplican sin recompilar.

## Estado y límites

- Solo probado en un Galaxy S25 Ultra (Adreno 830). Mali y Adreno antiguos: sin probar.
- Combate a 60 FPS con resolución x4. En sesiones largas el sistema limita el reloj de la GPU; los cuadros lentos que
  quedan coinciden con muchos efectos translúcidos superpuestos.
- **No se ha compilado en Windows.** El port intenta no tocar la ruta Win32, pero si vas a mezclarlo, esa es la primera
  prueba.
- Sin probar: partidas completas online y LAN, mando Bluetooth, botón de cambio en una batalla PD real e instalación
  completa con la instaladora 0.3.0-alpha.

## Vulkan (rama `android-vulkan`, experimental)

- Archivos: `gpu/vk.h` (backend), `gpu/vk_ubo.h`, `gpu/gpu_vk.h` (la parte del GE) y `ui/window_vk.inc`. Cabeceras de
  Khronos en `runtime/third_party/` (Apache-2.0).
- Se elige en Gráficos > Rendimiento > API gráfica, o con `TTT_GFX_API=vulkan`. Si no arranca, vuelve a OpenGL.
- **Los shaders de Vulkan son copias aparte**, en `tools/compile_vk_shaders.py`. Si cambia un shader de OpenGL hay que
  cambiar el suyo a mano y regenerar `vk_spv.inc` (necesita `glslangValidator`).
- El primer commit es el backend. El segundo guarda los shaders compilados entre arranques
  (`vk_pipeline_cache.bin`) y los prepara en segundo plano, porque compilarlos al primer uso paraba el juego entre 65 y
  380 ms cada vez.
  - **No se ha probado jugando.** Solo sin pantalla: los dos peores cuadros al entrar en combate pasaron de 340-410 ms
    a 30-70 ms.
  - Abierto: en 3 de 7 pasadas sin pantalla con ese cambio hubo ráfagas de cuadros de 200-330 ms, y en 0 de 5 sin él.
    Causa sin identificar.
- Le falta la variante de atmósfera sin copia de pantalla que sí tiene OpenGL.
- Sin probar: la instaladora con estos archivos, y Windows (hay código para cargarlo, pero nunca se ha compilado allí).

## Lo que también sirve para PC

Parches en [`upstream/`](upstream/), contra el `main` original en `5e74a2c`. Los cinco aplican con `git apply`;
ninguno se ha probado en Windows.

| Parche | Qué arregla |
|--------|-------------|
| `shared_rel_lock.patch` | Cierre al cargar el plantel: un mapa que varios hilos llenaban sin candado. |
| `outline_map_light_fix.patch` | Luchadores sin contorno con el cel apagado, y un objeto lejano del mapa tomado como luz de ki (escenario teñido). |
| `ki_light_darkening.patch` | La luz del ki oscurecía suelos claros (parecía una sombra enorme en Isla). |
| `ambush60_fix.patch` | A 60 FPS, las emboscadas y el picado del triángulo caían detrás del rival lanzado. Hay que regenerar el código del juego. |
| `vfpu_fp_contract.patch` | Si se compila con clang, la VFPU redondea como con GCC. No se ha visto que arregle un fallo concreto. |

Sin preparar como parche:

- **«Reflejo del sol» no se ve en OpenGL.** `ATM_FS` tiene dos ramas `if(md == 5)` y la primera termina en `return`,
  así que la del resplandor no se ejecuta nunca.
- Rayas en la orilla del río de Mountain Road: efectos que escriben profundidad y grupos residentes del mapa
  (commit `a3749f0`).
- Menos GPU en la luz del ki sin cambio visual (commits `7ec097d` y `6204b49`).

## Notas internas

[NOTAS.md](NOTAS.md), [PENDIENTE.md](PENDIENTE.md) y [ROADMAP_ANDROID.md](../ROADMAP_ANDROID.md) son el diario de
trabajo. Sirven para saber por qué se hizo algo, pero hay entradas superadas.
