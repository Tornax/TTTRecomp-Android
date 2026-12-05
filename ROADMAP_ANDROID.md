# Roadmap: TTTRecomp en Android

Rama de trabajo: `android-port`. Objetivo: que el port nativo corra en teléfonos Android (ARM64),
primero dentro de Termux (para iterar rápido) y después como APK.

## Diagnóstico de partida (v0.1.2-alpha)

| Pieza | Estado en Windows | Portabilidad |
|---|---|---|
| Código traducido (`generated/`) | C++ generado desde el EBOOT | Portable: sin intrínsecos ni ensamblador, memoria PSP como arreglo |
| `recompiler/`, `patchers/`, `tools/*.py` | Python estándar | Portable (probado en Termux, Python 3.14) |
| Planificador de hilos (`core/threads.cpp`) | Fibers de Win32 | Ya tiene ruta con `std::thread` |
| Renderer (`gpu/gpu_gl.h`, ~5100 líneas) | OpenGL 3.3 core | GL puro; encerrado en `#ifdef _WIN32` solo por el cargador WGL |
| Cargador GL (`gpu/gl.h`) | WGL + `opengl32.dll` | Hay que reescribirlo (SDL2) |
| Ventana / bucle / presentación (`ui/window.cpp`) | Win32 + GDI | Hay que reescribirlo (SDL2) |
| Entrada (`input/input.h`, `input/rumble.h`) | `GetAsyncKeyState` + XInput | Reescribir sobre SDL (teclado, mando, táctil) |
| Audio (`audio/sound.h`) | `waveOut` | Reescribir sobre SDL audio |
| Menú F1 (`ui/overlay.h`) | Dibuja con la fuente del juego | Casi portable (temporizadores Win32) |
| Editores / gestor de mods nativo (`ui/menu.h`, `ui/*_editor.h`) | Ventanas Win32 + GDI | Solo PC: quedan fuera en móvil |
| Red (`net/`) | Winsock + WinHTTP | Sockets BSD + libcurl (fase posterior) |

Actualizado con upstream (2026-12-05): merge de origin/main e0ce858 (v1.1.0) en `android-port`, probado en Termux;
APK 22:38 sin probar en el teléfono. Detalle en `android/PENDIENTE.md` (sección 0000).

## Fases

### Fase 0: entorno y pipeline
- [x] Termux: clang 21, Python 3.14, make, SDL2 2.32, Mesa, Termux:X11.
- [x] Localizar la ISO (ULUS10537).
- [x] **EBOOT descifrado**: la ISO retail trae `EBOOT.BIN` cifrado (`~PSP`) y `BOOT.BIN` en blanco.
      El pipeline exige el ELF descifrado. Se obtiene con PPSSPP (Herramientas de desarrollo →
      volcar archivos → EBOOT) y se pasa con `--eboot`. El volcado trae 348 bytes de relleno: se recorta solo.
- [x] Entradas comprimidas del PACKFILE (872; el campo «alterno» del índice es el tamaño gzip y el juego las infla).
      `extract_assets.py` las guarda descomprimidas (coinciden con los 695 hashes originales de los parches) y las marca
      como no comprimidas en el manifiesto, para que el disco virtual no le pida al juego inflarlas.
- [x] `build_from_iso.py` en Linux: el paso de assets ya no se salta por no existir `toolchain/`.
- [x] `build_from_iso.py --eboot RUTA` para usar un EBOOT descifrado externo.
- [x] Pipeline compila en Linux/Termux (sin `windres`, `launcher.exe` ni DLLs de MinGW).

### Fase 1: compilar y enlazar en Linux sin ventana
- [x] Corregir estrechamientos `uint64_t → long` (en Linux `long` es de 64 bits).
- [x] Arreglar la ruta sin GL de `gpu.cpp` / `boot/hle.inc` (símbolos que solo existían en Win32).
- [x] `perf.h` ya tenía reloj portable en ARM; `gpu.cpp` usaba `<cpuid.h>`/`_mm_pause` (x86) → `platform.h`.
- [x] Runtime completo compila en Termux (clang 21, SDL); solo faltan las tablas del código generado.
- [x] Enlazar `tttrecomp` completo (13 884 funciones, 25 MB ARM64). En Termux `backtrace()` viene de `-landroid-execinfo`;
      la implementación de `stb_image` vivía solo en la parte Win32 de `online.cpp`.

### Fase 2: capa de plataforma SDL2 (`TTT_SDL`)
- [x] `gpu/gl.h`: cargador por `SDL_GL_GetProcAddress`, contexto 3.3 core y contextos compartidos por hilo.
- [x] Renderer GL activado fuera de Windows (`TTT_HAS_GL` en lugar de `_WIN32`).
- [x] `ui/window_sdl.inc`: ventana, presentación por GL, pantalla de carga, bucle de eventos, FPS.
- [x] Entrada básica: teclado + `SDL_GameController` + táctil → botones/stick PSP (mapeo directo).
- [x] Motor de acciones de `input/input.h` portado (una sola fuente para Windows y SDL): contextos menú/combate/historia,
      toques, dobles toques, secuencias de especiales, choque de rayos, prompts, rueda de transformación, varios jugadores
      locales, `controls.cfg` (mismo archivo y mismos códigos de tecla de Windows en todos los sistemas).
      `input/sdl_compat.h` sirve los nombres de Win32 que usa el motor; `input/devices_sdl.inc` es la capa de dispositivos
      (teclado, ratón y hasta 4 mandos SDL; familia Xbox/PlayStation por `SDL_GameControllerGetType`). El motor corre cuando
      el juego lee el mando (`psp_window_sample`, como en Windows) con una copia del estado que hace el hilo principal.
      Los botones táctiles son los de la PSP y se suman a la salida tal cual. Esc vuelve a ser «Atrás» (el menú: F1, atrás
      de Android, Guide, Start+Select). Probado en Termux:X11: menús, combate libre, especial con Shift+3, rueda del ratón.
- [x] Iconos de botones (`input/icons.h`): el texto de las teclas, antes con GDI, sale de `stb_truetype` con las fuentes del
      sistema (`/system/fonts`, `TTT_ICON_FONT`). Modo táctil (`input_mode` 2, el de arranque en la APK): se quedan los
      símbolos originales de la PSP, que coinciden con los botones en pantalla; con teclado o mando se componen sus iconos.
- [x] Audio: cola de SDL (`SDL_QueueAudio`) en lugar de `waveOut`.
- [x] Partidas y rutas de archivos en UTF-8: fuera de Windows las rutas ya son UTF-8 de punta a punta (`fopen`, `u8path`);
      probado arrancando desde `…/año_ñandú/TTT_Pokémon/…` y cargando la partida.
- [x] Asignar teclas/botones desde el menú táctil (2026-12-05): pestaña Controles con subpestañas Táctil, Combate, Especiales,
      Menús e Historia, como el menú F1 de PC (`menu_sdl.inc`); probado en Termux con teclado, falta mando real en el teléfono.

### Fase 3: correr en Termux:X11
- [x] Prueba mínima SDL+EGL+GL en Termux:X11 con llvmpipe: contexto, shaders, contexto compartido por hilo.
- [x] **El juego corre**: pantalla de título, menú principal (entrada por teclado/XTest), demo de combate en 3D.
- [x] Ventana: el clang de Termux define `__ANDROID__`; la ventana se decide por el driver de vídeo de SDL
      (`android` → pantalla completa; Termux:X11 sin gestor de ventanas → ventana del tamaño de la pantalla X).
- [x] Rendimiento medido (Zink, Adreno 830): título 60 fps (~116 equivalentes); combate 27-28 de 30 fps.
      Reparto en combate: GE 20 %, presentación 20 %, cambio de hilos (planif+intercambio) 20 %, espera 18 %.
- [x] Zink + Turnip: **Adreno 830 acelerado** (`zink Vulkan 1.4 (Adreno 830 (MESA_TURNIP))`, OpenGL ES 3.2).

### Fase 4: OpenGL ES 3.0
- [x] Cabecera automática `#version 320 es` + precisiones al compilar en contextos ES (se detecta del contexto real).
- [x] Los 41 shaders literales compilan en GLES 3.2 (llvmpipe y Adreno/Turnip); arreglado `int * float` en 9 vertex shaders.
- [x] Shaders armados en tiempo de ejecución (variantes de atmósfera, programas ligeros): los registros del teléfono no muestran
      ningún fallo de compilación en Adreno.
- [x] Envoltorios ES: `glClearDepth`→`glClearDepthf`, `glDrawBuffer`→`glDrawBuffers`, MSAA→`glTexStorage2DMultisample`; lienzo BGRA con permutación en el shader.
- [ ] Sin equivalente en ES: `GL_DEPTH_CLAMP` (salvo extensión), `GL_TEXTURE_LOD_BIAS`, leer profundidad con `glReadPixels` (solo editor de renders).

### Fase 5: APK (compilada en el propio teléfono, sin PC ni Gradle)
- [x] `android/build_apk.py`: `libSDL2.so` con el backend Android de SDL (`android/build_sdl.py`, fuentes de su Android.mk,
      enlazado contra los stubs del NDK y no contra el Mesa de Termux) + `libmain.so` (los objetos ya compilados, con
      `boot`/`window` recompilados con `-DTTT_APK=1`) + `SDLActivity` (javac + d8) + aapt + zipalign + apksigner (clave local).
      APK de 9 MB. Notas: el aapt2 de Termux está roto (protobuf/abseil), se usa aapt; `patchelf` quita el RUNPATH a Termux.
- [x] `TTT_APK`: `main` pasa a `SDL_main`; datos en `/storage/emulated/0/TTTRecomp` (misma estructura que el repo,
      `TTT_DATA_DIR` lo cambia), registro en `run_android.log` ahí mismo; permiso «Acceso a todos los archivos».
- [x] `android/install_data.sh`: copia `game/` y `assets/` con rsync (las actualizaciones solo copian lo cambiado).
- [~] Probar la APK en el teléfono. Primera prueba: arranca (Adreno 830, GLES 3.2 nativo) y se cierra al iniciar el audio.
      Causas y arreglos: (1) Java no admite llamadas desde la pila de una fibra (ART aborta en `AttachCurrentThread`):
      el audio de SDL se inicia en el hilo principal, la vibración se aplica desde el bucle de eventos y un `SDL_ENV.*` en el
      manifiesto evita que `SDL_getenv` llame a Java en cada consulta. (2) En Android, `SDL_GL_MakeCurrent(nullptr, ctx)`
      suelta el contexto en vez de activarlo sin superficie: los hilos del juego lo activan por EGL directamente.
      Segunda prueba: menús y audio bien a 60 fps. «New Game» volvía al título porque el teclado del nombre (Osk) no existe
      en SDL y respondía «cancelado»; ahora se acepta con el nombre actual (GOKU o `--name`). En segundo plano se pausa el vigilante.
      Tercera prueba: combate a 30 fps estables (el objetivo) con el driver nativo de Adreno. Arreglos: modo inmersivo
      (barras de Android ocultas, también el recorte de la cámara); `TTT_MAX_ASPECT` (16:9 por defecto) porque a ~2,1:1 el
      ensanchado del repo dejaba esquinas sin fondo y paneles flotando; los `color_4.pak` de relleno de la ISO (64 bytes)
      ya no cuentan como color (el luchador salía invisible y el menú de pausa colgaba el juego pidiendo memoria).
      Cuarta prueba: faltaban los nombres en combate porque `install_data.sh` no copiaba `games/` (fuentes, iconos,
      renders del repo); ya lo copia y la APK avisa si falta. Controles táctiles rehechos (stick flotante, botones con zona
      y deslizamiento, cruceta de 8 direcciones, símbolos, vibración corta; el círculo se salía de la pantalla).
      Quinta prueba: los luchadores sin contorno («plano») es un fallo del repo en todas las plataformas: el delineado de GL
      (que sustituye al del juego) solo calculaba la profundidad de los luchadores dentro de las normales del cel, que salen
      antes si `TTT_CEL=0` (valor por defecto). `ol_fit_gv`/`ol_fit_cpu` lo calculan siempre; el renderer por software
      (referencia) sí lo dibujaba. Candidato a PR al repo original. `TTT_GLDEBUG=1` muestra errores del driver;
      `TTT_GLES=0` usa GL de escritorio en Termux (Zink) para comparar.
- [x] Teclado del nombre (`ui/menu_sdl.inc`): el diálogo Osk del juego abre el teclado del sistema (`SDL_StartTextInput`
      desde el hilo principal) con un cuadro dibujado con la fuente del juego; Aceptar / Borrar / Cancelar, Intro, atrás.
- [x] Menú de ajustes (`ui/menu_sdl.inc`): el F1 de PC rehecho para táctil con las mismas piezas del juego y los mismos ajustes
      (`graphics.cfg` vía `ui/graphics.h`, `settings.cfg`), filas más altas, arrastrar para desplazar. Pestañas Sistema (idioma,
      créditos, cerrar), Gráficos (6 subpestañas), Sonido y Controles (táctiles). Congela el juego (`psp_window_clock` en pausa).
      Se abre con el botón de menú táctil, el botón atrás de Android, F1/Esc, Guide del mando o Start+Select. Si un cambio
      necesita reiniciar, al cerrar ofrece cerrar el juego. Contador de FPS portado. Fuera: asignación de teclas, mods, editores.
- [x] Controles táctiles: botón de menú, etiquetas L/R/SELECT/START con la fuente del juego, L/R y menú en las bandas negras
      laterales cuando caben (no tapan el HUD), tamaño, opacidad, stick flotante, vibración y editor para arrastrar cada grupo.
      Todo en `android.cfg` (las variables `TTT_TOUCH*` y `TTT_MAX_ASPECT` dan los valores iniciales). El ratón cuenta como dedo.
- [~] Ciclo de vida Android: al pasar a segundo plano se abre el menú (el juego queda en pausa al volver). Revisado el
      camino de SDL: el hilo principal se bloquea dentro de `eventos()` (el juego, en su fibra, espera al gancho), SDL suelta el
      contexto antes de que Android destruya la superficie y lo vuelve a activar con la nueva al volver; los contextos de los hilos
      del juego no tienen superficie y no se tocan. El registro dice `ciclo: a segundo plano` / `ciclo: de vuelta, superficie WxH,
      contexto activo`. Si el driver perdiera el contexto (SDL crea uno nuevo que no comparte nada), el juego se cierra con
      `ciclo: el driver perdio el contexto GL` en vez de quedarse en negro. Falta probarlo en el teléfono.
- [~] Mandos: registro de cada mando (nombre, tipo, vibración, mapeo SDL); `gamecontrollerdb.txt` junto a `android.cfg` (formato de
      SDL_GameControllerDB) se carga al arrancar; un joystick sin mapeo recibe uno supuesto (`input: mapeo supuesto: ...`), probado
      con un joystick virtual de SDL. Falta el mando Bluetooth genérico del usuario.
- [x] Círculo amarillo de fijación y placa del rival (sobre su barra pequeña): no era el renderer GL sino el parche de assets
      `hud_bt3` del repo, que cambia la animación del anillo (`131_target.ags`) para que solo destelle al fijar (estilo BT3) y
      se aplica aunque el HUD sea el clásico. `android/asset_patch_skip.txt` deja esa entrada como en la ISO
      (`tools/asset_patches.py` respeta la lista). Probado en Termux (GL) y en el teléfono (el anillo sale).
- [x] Nombre del rival sobre su barra pequeña (con su placa gris): otro fallo del repo. `cl_wrap` (`charge_list.inc`) se
      saltaba la función del juego que lo dibuja (0x089E6604) y solo ponía el nombre propio con el HUD BT3. Con el HUD clásico
      ahora corre la del juego. Parche aparte para PR: `android/upstream/bar_name_fix.patch`. Probado en Termux; falta el teléfono.
- [x] Aldea Namek lavada en verde/cian (2026-11-22): la luz del ki en el mapa tomaba una pieza clara del escenario a ~7000
      unidades por un efecto; el filtro de lo lejano usaba la profundidad de los luchadores, que solo se calculaba con cel. Otro
      fallo del repo (como el contorno): `android/upstream/map_light_far_fix.patch`. Probado en Termux y confirmado por el usuario en el teléfono (2026-11-23).
- [x] Distribución: el C++ sale del EBOOT del usuario, así que la APK se arma en su propio teléfono y es solo para él.

- [x] Coma flotante igual que en PC: clang en ARM64 fusionaba `a*b+c` en FMA (un solo redondeo) dentro de las operaciones de la
      VFPU (productos escalares y vectoriales, matrices) que van en línea en el código traducido: 20 objetos traducidos y `vfpu.o`
      tenían FMA (f_16: 1013). `#pragma clang fp contract(off)` en `cpu/vfpu_exec.h`. El PC (x86-64 sin FMA) ya redondeaba dos veces.
      Posible causa de direcciones raras (signo de un producto cerca de cero); ver el teletransporte en las notas.
- [x] Teletransporte de emboscada (círculo tras un golpe que lanza al rival; acciones 49, 50 y 96-99) a 60 fps (2026-11-25):
      aparecía detrás del rival y el golpe fallaba. Fallo de la capa de 60 fps del repo: el juego predice dónde estará el rival
      con su velocidad por tick × cuadros de 30 Hz y, por debajo de 4,63 por tick, usa su espalda en lugar de su vuelo. A 60 la
      velocidad por tick es la mitad (vuelo 3,24 en vez de 6,48), así que siempre usaba la espalda. Envoltura de `0x0893F0A8`
      (`wrappers60.inc`): dobla la velocidad solo para `0x0894545C` y `0x08945718` (`TTT_AMBUSH60=0` lo quita). Comprobado en
      Termux: 9 de 9 emboscadas delante del rival y con impacto. Parche: `android/upstream/ambush60_fix.patch` (sin enviar).
      Teléfono (APK 23:38): 9 de 9 emboscadas con impacto.
- [x] Picado tras la persecución con triángulo (acciones 52 → 169, empuja al rival al suelo) a 60 fps (2026-11-26): contra un
      rival lanzado caía detrás de él. Misma causa: `0x08947E48` apunta a posición + velocidad × 13 cuadros de 30 Hz con la
      velocidad por tick de `0x0893F304`. La envoltura de `0x0893F304` la dobla solo para esa llamada. Termux: 4 de 4 conectan
      (antes ninguno). En el mismo parche `ambush60_fix.patch`.

- [x] El acelerómetro del teléfono no cuenta como mando (`SDL_HINT_ACCELEROMETER_AS_JOYSTICK=0`; el mapeo supuesto exige
      ≥4 botones): con la APK 03:14 inclinar el teléfono movía el stick y el modo de entrada saltaba entre mando y táctil.

### Rendimiento (pendiente)

Hilo GE (fases 1, 1b y 2: lectura del GE y GL en hilos aparte, presentación asíncrona) **hecho y probado en el teléfono**
(2026-11-23): en el teléfono, «sin espera» del hilo del juego de ~95 a ~170-235 fps equivalentes. Plan y
medidas en `android/PLAN_HILO_GE.md`. La fase 3 (framebuffer fetch para máscara de bits y ABSDIFF en vez de copias del
destino) se probó y se descartó: en el Adreno 830 la GPU gasta +60-94 % en combate (`android/experimentos/`).
- [x] Fibers en AArch64 (`core/fiber_asm.h`, cambio de contexto en ensamblador, pilas de 16 MB): el planificador baja
      del 10 % al 1 % del cuadro. `TTT_FIBERS=0` vuelve a hilos del sistema.
- [x] Medido: en Termux el límite del combate es el `glFlush`/espera de GPU de Zink→Turnip (7-20 ms, picos de 100-200 ms),
      no la copia de presentación (2-4 ms, igual a 640x362 que a 1280x1024). En la APK se usa el driver GLES nativo.
- [x] Registro del teléfono (APK 14:43, x4/60/efectos): el combate depende de la GPU y de la temperatura (~11 M ciclos de
      GPU por cuadro; 60 fps con la GPU a 734 MHz, 41-47 fps cuando baja a 525). Ver `android/NOTAS.md` (sesión 2026-11-20 tarde).
- [x] Variantes del shader de atmósfera (`TTT_ATM_SPEC`) y lectura del propio píxel por framebuffer fetch (sin copia de
      pantalla, GLES con `GL_EXT_shader_framebuffer_fetch`): −4 % de ciclos de GPU por cuadro en combate.
- [x] Arranque: listados con un solo `fstatat` por entrada y todo el árbol de assets listado por adelantado en 6 hilos
      (`TTT_LS_TREE=0` lo apaga): revisión de entradas en `/sdcard` de 7,6 s a 1,7 s.
- [x] Registro de dos partidas (APK 16:08): arranque 3,4 s; combate 9-11,4 M ciclos de GPU por cuadro, a 525-607 MHz
      44-56 fps. Ver `android/NOTAS.md` (sesión 2026-11-20 noche).
- [x] Sombras suaves con mapa de ocupación de la silueta (`TTT_SHADOW_OCC`): −11 % de GPU, mismo resultado (comprobado).
- [x] Programa ligero para el contorno propio del juego (lecturas con paleta, `TTT_LITE_CLUT`): −9,6 %, mismo resultado.
- [x] Bloom en 11/11/10 bits (`TTT_BLOOM_FMT=16` = antes): −4/5 %.
- [x] Escalado final Catmull-Rom con 9 lecturas bilineales: −15 % (diferencia ≤2/255, ≤4 con nitidez 1).
- [x] **Prueba en el teléfono (APK 19:26): 60 fps sostenidos** en ~2,5 min de combate a x4/60/efectos, con la GPU limitada
      a 525-734 MHz por temperatura (7,5-9,4 M ciclos por cuadro, ~80 % ocupada). Margen ~20 %.
- [ ] Siguiente coste de GPU: atmósfera ~16 %, bloom ~15 %, contorno del juego ~5 %, sombras ~3 %. Cortes de pasada
      y copias de destino: ~10 por cuadro a ~0,06 ms (poco). Vulkan descartado de momento (el límite no es el driver).

### Fase 6: extras
- [ ] Red: sockets BSD (`net/udp.cpp`), HTTP con libcurl (`net/online.cpp`, biblioteca de mods).
- [x] Menú F1 con táctil (ver Fase 5), vibración por SDL.
