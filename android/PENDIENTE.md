# Pendiente (lista para retomar)

Actualizado: 2026-12-23. Ramas `android-port` (OpenGL) y `android-vulkan` (la que se compila), las dos en el fork. Detalle de cada tema en `PLAN_HILO_GE.md`, `NOTAS.md` y
`ROADMAP_ANDROID.md`. Orden sugerido de arriba abajo.

## 0000000000. Bloqueo del modo historia (2026-12-23)

- Capítulo 3 (y toda selección de compañero de la historia): «Confirm Character» se quedaba en «No». El campo sigue
  actualizándose debajo, `psp_input_context` daba «historia» y las flechas del teclado y el stick no llegaban al menú (la
  cruceta del mando sí). Sondas nuevas en `recomp.txt` (4 estados de la pantalla) y `psp_story_select_vb`: contexto «menús».
- `analyzer.py`: 7 funciones del overlay 13933 no se traducían (van detrás de un bucle infinito `b .`). `08A88114` se llama
  en los capítulos 1 a 3; las que guardan el estado de un personaje antes de un combate no se han visto fallar jugando.
- Hay que repetir `analyzer.py` y `generator.py`. Capítulos 1 (binario viejo), 2 y 3 (con arreglo) completados en Termux.
- Al acabar un capítulo, «Caminante Dragón» se quedaba sin lista: `box_id` (avisos de guardado omitidos) recordaba direcciones
  de cajas ya destruidas y la lista nueva caía en una. Ahora se compara la clase del objeto (+0x40). Con el fallo, los
  finales de los capítulos 2 y 3 en Termux también se habían quedado ahí; con el arreglo, el 2 vuelve a la lista.
- Volver del segundo plano cerraba el juego con Vulkan: SDL manda `SDL_RENDER_DEVICE_RESET` porque no hay contexto GL. Se
  ignora si `vk_ready()`. Probado en Termux repitiendo los eventos; con OpenGL sigue parando si se pierde el contexto.
- [x] Teléfono: APK probada por el usuario. [ ] Capítulos 4 a 31 sin recorrer. [x] Pasado al repo RPG (merge).

## 000000000. Merge con upstream 133f922 (2026-12-21)

Diez commits de upstream: Power Impact con animaciones y cámara de Sparking Zero, personajes nuevos de mods, voz al elegir
personaje, arreglos de PD y CMAN de técnicas. Un solo conflicto (`gpu.cpp`, `psp_gpu_fig_body`). Merge en `android-port`
(c4d5545) y de ahí a `android-vulkan` (fb6e377).
- `recomp.txt` cambia: hay que repetir `recompiler/generator.py` (salen distintos `f_12`, `f_15` y `f_23`).
- Datos: cambian `games/` y el selector de modos de `menu_multiplayer` (`assets/`). Ya copiados a `/sdcard/TTTRecomp`.
- Probado en Termux con el driver del teléfono (`--benchmark`, x4): Vulkan y OpenGL a 60 fps, sin errores en el registro.
  Trabajo por cuadro 4,0-5,1 ms antes y 4,3-6,0 después (Vulkan, 2 y 3 pasadas, algunas con otra carga a la vez): dentro
  del ruido, no demuestra ni mejora ni pérdida.
- `android-port` solo se ha comprobado con `-fsyntax-only`.
- [ ] Teléfono: Power Impact, Batalla PD y voz al elegir personaje no se han jugado.

## 00000000. Vulkan revisado + preajustes gráficos (2026-12-10)

El usuario implementó el backend Vulkan el 9-12 (con Antigravity; `runtime/gpu/vk.h`, `gpu_vk.h`, `ui/window_vk.inc`,
`tools/compile_vk_shaders.py`). Se elige en Gráficos > Rendimiento > API gráfica (`TTT_GFX_API=vulkan`).
- Arreglado: imagen lavada con «Reflejo del sol». `ATM_FS` de OpenGL tiene dos ramas `md == 5` (viene del primer commit de
  upstream), así que el resplandor del sol nunca se ve en OpenGL; Vulkan lo activaba. Ahora los dos se ven igual.
- Arreglado: franjas en el suelo a x1 (imágenes nuevas sobre memoria reutilizada sin borrar; además la liberación diferida
  no contaba los comandos aún sin enviar del otro grabador).
- Arreglado: en Android la swapchain se habría recreado en cada cuadro (`SUBOPTIMAL` por `preTransform` identidad).
- Arreglado (fallo de upstream): cierre al cargar el plantel, `psp_shared_rel` llenaba su mapa sin candado.
- Preajustes: fila «Preajuste gráfico» en Gráficos > Pantalla (`MN_PRESET` en `ui/menu_sdl.inc`): PSP original, Mejorado HD,
  Estilo BT3 y Personalizado (copia en `graphics_custom.cfg`). Solo tocan la pestaña Gráficos.
- Comparar OpenGL y Vulkan sin ventana: `TTT_NATIVE_EGL=1` / `TTT_NATIVE_VK=1`, `TTT_VK_DUMP_PPM` + `TTT_VK_DUMP_FRAME`
  (cuadros de combate). Con ventana en Termux:X11: `VK_ICD_FILENAMES=.../freedreno_icd.aarch64.json`.
- [ ] Teléfono: jugar con Vulkan (rendimiento, volver desde segundo plano) y mandar `run_android.log`.
- [ ] «Al bajar la resolución desapareció la barra para cambiarla»: sin reproducir en Termux (x1, antes y tras reiniciar).
- [ ] El instalador (`rt_lib.py`) no se ha probado con los archivos de Vulkan.

## 0000000. APK de medición de tirones (2026-12-08 noche, APK 22:16)

Sesión de las 21:19: 62 cuadros perdidos de ~49 200, casi todos en dos combates contra Super Vegito (cuadros de 30-45 ms
esperando el intercambio, GPU recortada a 525 MHz en los peores); el registro no decía qué efecto había en pantalla.
- Registro por cuadro (`runtime/gpu/framelog.h`): se activa con `medir.txt` en `generated/src` de la carpeta del juego (puesto
  en el teléfono) o `TTT_MEDIR=1`; escribe `medicion_cuadros.csv` (trabajo de GPU del contador kgsl, área en pantallas por
  tipo de dibujo, luces del ki, variante de atmósfera, efectos de pantalla). El trabajo de GPU va ~1 cuadro por detrás.
  Mapa y luchadores residentes solo salen como triángulos (`r_*`). Borrar `medir.txt` al terminar.
- Firma de carpetas (`runtime/disc/sig_walk.inc`): un hilo lista `Packfile` y `Shared` tras el arranque y la firma de cada
  carga usa esas listas (antes ~0,15 ms por archivo: 83 ms con un combate en marcha); al volver a la app se rehacen.
  `TTT_SIG_WALK=0` apaga, `2` compara con el disco (Termux: 601 iguales, 0 distintas).
- [x] Teléfono (sesión de las 22:16, `run_android.2216.log` + CSV; `medir.txt` ya quitado). Combate: 11,6 min, 20 cuadros
      perdidos, 38 de 41 596 cuadros de 25 ms o más; esos llevan 34 pantallas de efectos 3D translúcidos frente a 3,7 y 12,7 M
      de ciclos frente a 6,1. Ajuste lineal (R² 0,6): ciclos M = 4,0 + 0,10 x pantallas de efectos 3D + 0,12 x 2D + 0,48 x
      sombra + 0,09 x luces de ki. La columna `cuadro` es la del `pico:` del registro; ventana perf = (cuadro-1)//300+1.
- [x] Teléfono: firma de carpetas 5-13 ms en las cargas de menú (antes 60-100).
- [ ] Pantalla de pausa a 42 fps en 23 ventanas: el sistema limitó GPU a 525 MHz y CPU grande a 1958, la GPU se quedó en
      342 (75 % ocupada) y el hilo GL espera a la GPU dentro de `vaciado: dibujos`. Esa espera en pausa ya salía en el
      registro del 7-12 (sin medición), sin perder cuadros por ir a más reloj; en los de noviembre no.
- Idea del usuario, sin decidir: efectos propios más baratos como opciones en F1 > Rendimiento. Primero medir.

## 000000. Merge con upstream 5e74a2c y APK instaladora 0.3.0-alpha (2026-12-08)

22 commits (batallas PD, mecánicas SZ, cambio de cuerpos, efectos de animación con evento propio). Adaptaciones en el commit
del merge. Termux: assets 0 fallos, benchmark a 60 fps con 0 errores GL. Instalación desde cero simulada con el contenido de
la APK (6 min, `libmain.so` sin símbolos pendientes). APK personal y datos en `/sdcard/TTTRecomp` (registro anterior:
`run_android.2155.log`). Release v0.3.0-alpha. El borrador v0.2.0-alpha (sin APK) sigue ahí.
- [ ] Teléfono: APK personal (combate normal; una batalla PD desde Entrenamiento o Batalla libre; menú táctil > Juego).
- [ ] Teléfono: instalación completa con la instaladora 0.3.0 (no se prueba desde la 0.1.0).
- [x] Batallas PD con toques: botón CAMBIO (`TC_PD`), solo durante la batalla PD con 2+ miembros; tocar cambia, deslizar
      arriba/abajo elige; se quita/añade en Ajustes > Controles > Mover controles (`pd` en `android.cfg`). Probado en
      Termux. No está en la release 0.3.0-alpha.
- [ ] Sin probar: mantener + deslizar con el mod de barras SZ (no está instalado).
- [x] Termux (disco con mayúsculas distintas), `SELECT_3D=1` y sin cachés: `disc: falta Menus/menu_title.pak` y el juego leía
      la ISO sin parches (el selector PD de Batalla libre no se veía). La precarga guardaba vacía la carpeta pedida en
      minúsculas. Arreglado en `disc.h`. En `/sdcard` (no distingue mayúsculas) no pasaba.
- [ ] Termux/Zink: el destello solar (`FX_SUN`) llena el combate de bloques de colores (también con llvmpipe bajo Zink);
      el merge no toca el efecto. Ver si en el teléfono sale.
- [ ] El perfil PGO es de antes del merge: regrabar si se nota en la CPU. La instaladora no usa PGO.

## 00000. Registro del 2026-12-07 y APK 14:41

`run_android.2238.log` (APK 22:38, ~46 min): 60 fps en combate casi todo el tiempo; GPU 75-94 % ocupada a 600-967 de
1200 MHz (~10 M ciclos por cuadro), máx. 67 °C, sin recorte por calor; CPU con margen. Quedan tirones sueltos: de 498
tramos de 5 s con escena 3D, 30 tienen algún cuadro de más de 34 ms; la zona que más pesa es `planif` (visita al hilo de la
ventana), sin detalle en ese registro. Un tirón de 110 ms al compilar la variante 60 del shader de atmósfera.
APK 14:41 en `/sdcard` (la anterior: `TTTRecomp_anterior.apk`), sin commit:
- Variantes de atmósfera con llamas y destello compiladas al arrancar (`glr_prewarm`).
- Partes `ventana: gancho/eventos/entrada/pintar/intercambio/...` en las líneas `pico:` (solo medición).
- Además lleva por primera vez al teléfono los commits `7ec097d`, `6204b49` (luz del ki), `b5c565c` (teclas), `73afc66`.
- [ ] Teléfono: jugar y revisar `pico:` con `planif` alto: qué parte `ventana:` se lleva el tiempo. Si el gancho es largo y
      sus partes no, es latencia al despertar el hilo: probar `TTT_THREAD_PRIO=1`.
- [ ] Ojo: luz del ki en el suelo igual que antes.

### En vivo, primeros minutos con la APK 14:41 (el usuario: los fallos vienen con el calor y las sesiones largas)

- GPU limitada por calor: `max_clock_mhz` 607-967 de 1200 a los 5 min, 55 → 68 °C. En combate ~10 M ciclos por cuadro; a 607
  MHz caben 10,1 M y a 443 MHz 7,4 M. Meta: **<= 7,4 M (~-25 %) sin cambio visual**.
- Los tirones `planif` son `ventana: intercambio` (eglSwapBuffers bloqueado 16-55 ms).
- Pendiente, con el teléfono libre (no medir mientras juega): A/B por cuadro por efecto; candidatos exactos: variantes sin
  `discard` (el lite lleva `discard` tras un uniform: sin early-Z/LRZ), `glInvalidateFramebuffer` en pases que pisan todo el
  destino (hoy no hay ninguno), contorno del juego, luz del ki. CPU: 3 hilos de vértices diferidos para ~500 vértices.

### Medidas del 2026-12-07 tarde (`run_android.1441.log`, ~29 min) y APK ~16:10

- Teléfono: 60 fps casi siempre, límite térmico de GPU sobre todo 734 MHz (mín. 525), máx. 68 °C, mediana 9,6 M ciclos.
- Arreglado: `glr_m3d_zoom` y `glr_m3d_under` sin `gl_hop` (en Android corrían sin contexto GL: el zoom al rostro de la
  selección Sparking no se dibujaba y soltaba miles de `gl: error compilando shader` con texto basura).
- Peso de cada efecto (benchmark del juego, driver del teléfono, A/B por cuadro): bloom con luz del ki 10-13 % (luz del ki
  sola 6-10), atmósfera 4-7, sol 0-4, nitidez 2-4, Catmull 2, sombras suaves y motion blur ~0.
- Probado sin ganancia (descartado): shader de presentación especializado (0 %), `TTT_GPU_DEFER=0` (<1 % de CPU).
- Early-Z: el grueso del escenario va con alpha test > 120 + mezcla + escritura de Z: requeriría saber el alfa mínimo de
  cada textura; ganancia dudosa, aparcado.
- CPU: ~15,5 ms por cuadro (3 hilos). **PGO: 14,3 ms (-8 %)**, con relojes más bajos; el usuario lo descartó en su día:
  preguntar antes de meterlo. Perfil en `generated/pgo.profdata` (benchmark; no versionar). Para usarlo:
  `-fprofile-use` en todos los objetos, incluidos los que `build_apk.py` recompila con -fPIC. El juego sale con `_Exit`:
  para grabar un perfil hay que llamar a `__llvm_profile_write_file` antes.
- Sin explicar: en el teléfono un menú 2D cuesta 5,2 M ciclos y en Termux (sin pantalla) ~3 M. Sospecha: composición del
  sistema a 120 Hz. Prueba pedida: mismo combate con la pantalla a 60 Hz sin cerrar el juego. Si baja, pedir 60 Hz desde
  la app (`Surface.setFrameRate`).

### Log de calor `run_android.1809.log` (2026-12-07 17:41-18:09, APK 16:06)

- 60 fps hasta ~17:58; luego el teléfono limita la GPU a 525/443 MHz en oleadas y cae a ~50 fps (mín. 40 en ventanas de
  5 s). El combate pide ~9,7 M ciclos por cuadro: 60 fps exige >= 580 MHz. Para aguantar 525 hace falta -10 %, 443 -25 %.
- La temperatura de la GPU (62-63 °C) es la misma con y sin límite: el límite parece venir de la temperatura del teléfono.
- Zoom al rostro: dibujado 2 veces, 0 errores GL (falta que el usuario diga si lo vio).
- Resolución interna x4 -> x3 (benchmark, 2+2 pasadas): 6,0 -> 4,3 M ciclos (-28 %). Propuesto al usuario: probar x3 desde
  el menú (pide reinicio; cambiarla en caliente no está soportado: `psp_scale` se fija al arrancar).
- Sin respuesta aún: prueba de 60 Hz, PGO. Candidato pequeño sin probar: la superficie de pantalla pide depth 24 +
  stencil 8 (`gl_attributes`) y no se usan.

### RESUELTO el gasto de GPU solo-teléfono (2026-12-08): los botones táctiles

- `touch_draw_all` dibujaba cada disco con un triángulo de pantalla completa (3120x1440) y `discard`: 32 por cuadro.
  El benchmark en Termux nunca los dibujaba. Ahora se recortan con scissor (mismo triángulo: 0 píxeles distintos en una
  prueba de 640 figuras). A/B con botones forzados (`android.cfg` `show 1`): combate 10,6 -> 6,7 M ciclos (-37 %).
- PGO activado (aprobado por el usuario): `mk_termux.sh` y `build_apk.py` usan `generated/pgo.profdata` si existe
  (`sh android/mk_termux.sh all` tras ponerlo o quitarlo). CPU 15,4 -> ~13 ms por cuadro. Regrabar tras un merge grande:
  copia de generated/src en generated/pgo, `-fprofile-generate`, boot.o con `-include` que llame a
  `__llvm_profile_write_file` antes de `_Exit`, benchmark, `llvm-profdata merge`.
- Medido y descartado: shader principal casi vacío solo -12 % (techo de reescribirlo, casi todo luz del ki), copias de
  pantalla 3-7 % (techo), culling (50 mil triángulos y ~95 dibujos: no pesa). Quitar depth/stencil de la superficie: ya
  no se persigue. El usuario NO quiere x3, 60 Hz ni modo calor: meta = 60 fps estables a x4 (juega a 120 Hz, sin cargador).
- [x] Teléfono (`run_android.log` del 2026-12-08, ~35 min, 352 tramos de combate): mediana 6,0 M ciclos por cuadro
      (antes 9,75), 54 °C (antes 62), 2 tramos < 57 fps (antes 38), 60 fps aun con la GPU limitada a 525 MHz, 0 errores GL.
      Meta cumplida. Tirones sueltos `planif` como antes.

## 0000. Merge con upstream e0ce858 = v1.1.0 (2026-12-05)

34 commits de upstream (Kaio-ken por niveles, nivel de CPU Maestro, cámara BT3 1:1, choque aéreo de Sparking a 60, vibración
rehecha con la lógica de BT3, efectos por eventos de animación (impact frame, contorno de aura, estela, metálico), reglas de
red con firma de versión, índice persistente de carpetas, canciones nuevas desde mods, kits de transformación, ISO original
sin GU y copias limpias en `game/orig`, pestaña Juego en ajustes, clave de desbloqueo). Adaptaciones:
- Hilo GE partido: `psp_afx`, `psp_afx_t`, `psp_afx_pos` (los escribe `rumble.inc`, los lee `fx_frame`/`afx_pass` en el hilo GL)
  viajan en la copia por lista (`GeSnap`, `ge.cpp`) con la cámara de la misma lista; los hooks escriben los `_g`.
  `psp_ge_icon_range` toma el jugador del búfer del HUD en el hilo del juego (upstream lo lee al registrar el rango).
- Índice de carpetas (`disc.h`): el archivo usa la ruta con sus mayúsculas (`lx_dir`; en Linux/Android la ruta en minúsculas
  no existe y creaba un árbol basura). Fuera de Windows no hay vigilante de `assets/`: `install_data.sh` no copia el índice y
  borra el del teléfono (las claves son rutas absolutas). Si se copian archivos a mano en `assets/`, borrar
  `assets/cache/ls_index.bin`.
- `extract_assets.py`: el desenvuelto gzip de upstream (tamaño gzip del índice) sustituye al nuestro en la extracción; el
  nuestro queda en `comparar`/`verificar`. `asset_patches.py`: lectura de la ISO de upstream + nuestra lista de excepciones.
- `android/asset_patch_skip.txt` vacío: upstream ya deja la entrada 131 (anillo de fijación) como en la ISO y el anillo BT3 va
  en una entrada nueva (`301_target_bt3.ags`).
- `build_from_iso.py`: copias limpias de upstream (`game/orig`) con nuestro `--eboot`.
- SDL: `psp_window_rumble_set` (vibración BT3; `SDL_GameControllerRumble` ya sustituye y vuelve a contar), clave de desbloqueo
  `losijue30s` con teclado físico en el menú principal (`menu_sdl.inc`, `ck_key`/`ck_draw`), menú táctil con las pestañas de
  upstream (Sistema, Gráficos con 5 subpestañas, Juego con Jugabilidad/HUD/Menús, Sonido, Controles) y las filas nuevas
  (choque aéreo, efectos de animación, estilo de selección, entrada 3D, voz al elegir). Biblioteca: `OV_TAB_MODS`.
- Termux: combate con `TTT_GLGUARD=1`, 0 errores GL; índice armado y servido en el segundo arranque (4144 carpetas).
  APK 22:38 en `/sdcard` y datos sincronizados.
- [ ] Teléfono: fps en combate, `gl: error` (0), menú táctil (pestaña Juego), vibración con mando, Kaio-ken / efectos de
      animación (hacen falta mods que los usen), anillo de fijación con el HUD clásico, arranque con el índice nuevo.
- [x] Teléfono (APK 22:38): el usuario jugó dos partidas, todo bien (2026-12-05).
- [x] APK instaladora con el merge: 91,0 MB, `/sdcard/TTTRecomp/TTTRecomp-installer.apk` (sube a 0.2.0-alpha, versionCode 2, release v0.2.0-alpha; al
      actualizar, la app recompila el juego por la fecha de instalación). Falta probar una instalación completa en el teléfono.

## 000. Merge con upstream c0b6118 (2026-12-01)

Commit `7108909`: 16 commits de upstream (filtro de estados GL repetidos, sombra desenfocada por adelantado, menús 3D
nativos, efectos residentes, programa ligero con paleta, supports BT3, extracción de assets en paralelo...). Detalle de las
adaptaciones en el mensaje del commit. Termux con driver nativo: 60 fps, 0 errores GL; sombra de upstream -6 % de GPU en
combate frente a la nuestra (A/B por cuadro), queda por defecto. APK personal 12:04 en /sdcard (datos sincronizados).
- [ ] Teléfono: fps, `gl: error` (0), sombras de los luchadores (ahora desenfoque previo: `sombra: silueta ... desenfocada`),
      menús 3D (panel de selección, elegir mapa), llamas de sparking detrás del escenario, selección BT3.
- [ ] APK instaladora nueva con el merge (extracción en paralelo: probar el tiempo de instalación).

## 00. Optimización de GPU tras el merge (2026-11-29 tarde, APK 16:51)

Registro del teléfono con la APK 13:44 (`run_android.1344.log`): 60 fps casi siempre, 0 errores GL, luchadores nativos
(5-8 cuerpos, ~1000 prims por cuadro); GPU 85-98 % ocupada a 607-734 MHz (~10 M ciclos por cuadro), tramos a 58-59.
Medido con A/B por cuadro en el driver nativo (demo, ajustes del teléfono), % de ciclos de GPU en combate:
- Bloom apagado -35 %: casi todo es la **luz del ki en el mapa** (va colgada del bloom): -25 % antes del arreglo.
  El bloom en sí 2-5 %, atmósfera 2 %, sombras suaves 4 %, nitidez del escalado 2-3 %, Catmull-Rom frente a bilineal 3-5 %,
  cel 3 frente a 0 2-10 % (A/B de 4 s), contorno propio del juego ~4-5 % (pasadas 1+2 ~2 %, pasada 3 ~2 %),
  efectos 3D 6-9 %, mapa 3-5 %, luchadores 0-4 %.
- Ojo: las pruebas de «no dibujar una categoría» que incluyen el borrado de pantalla dejan la profundidad sin borrar y la
  escena siguiente falla la prueba de profundidad: el «2D -18 %» era eso. Medir siempre con borrados intactos.
Hecho (commits locales, sin cambio visual):
- [x] `a5b4113`: la comprobación de upstream para grupos del mapa residentes (`gplain`) sacaba del programa ligero todo lo
      que lleva luz del ki; aquí el ligero ya la calcula. **-16/17 %**. Más cota por píxel (`ki_a`, `ki_cut` = medio paso
      de 8 bits, `TTT_KI_CUT`) que salta el cálculo donde no puede cambiar el píxel: -2/4 %. Probado: `break` en los
      bucles del shader lo empeora (sin desenrollar); con `continue` bien.
- [x] `ad8fea7`: el juego borra la pantalla en 15 columnas de 32 px (modo 0x701); una serie de sprites de borrado que
      cubre la tijera es un `glClear` (`TTT_CLR_STRIPS=0` lo apaga). **-2/3 %**.
- Probado y descartado: `glInvalidateFramebuffer` de profundidad al final del cuadro (0 %); borrar el destino entero sin
  tijera (0 en combate, -6/9 % solo en menús); dibujar 1 de las 3 capas de la pasada 3 del contorno (≤2 %).
- [x] Teléfono, APK 16:51 (`run_android.1651.log`, 2026-11-30): ~25 min, 242 tramos de combate, mediana 60, p10 59,98,
      solo 2 % por debajo de 57 (la APK 09:31 tenía 21 %), 0 errores GL, máx. 68,8 °C. Tramos bajos con la GPU a 389 MHz.
      Falta que el usuario confirme a ojo: luz del ki en el suelo y nada raro al empezar cuadro.
- [x] 2026-12-05 (Termux, driver nativo, demo, A/B por cuadro, `scratchpad/h/bench.sh`): solo la comprobación por píxel de
      la luz del ki (con luces y sin calcular nunca la luz: `TTT_KI_CUT=100000`, A/B `TTT_FX_VFXMAP=0`) costaba 7-12 % en
      combate. Ahora es una sola expresión vectorial con `ki_q` precalculado en la CPU: **-2/7 %** (media 3-5 %) frente al
      bucle; 0 decisiones distintas en 8 M puntos float32 aleatorios; el cálculo de la luz no cambia. El recorte por dibujo
      ayudaría poco: el radio de corte (~22 radios de la luz) cubre casi todo el mapa.
- [x] 2026-12-05: la luz del ki en sí con los mismos vectores (r2 = den - rr, coseno desde -P.fn/2 - p.fn): **-2/11 %**
      más en combate. Cerca del centro de una luz esa forma pierde precisión (|P|^2 y |p|^2 se cancelan: hasta 94 pasos de
      error en un píxel), así que dentro de r2 < 1e-4 (|P|^2 + rr + |p|^2) va el bucle de antes: diferencia máxima 0,05
      de paso de 8 bits en 36 M canales float32 aleatorios (modelo en C++, scratchpad `kv3.cpp`).
- Siguientes candidatos: efectos 3D (6-9 %), luz del ki aún 16-20 % (10 de luz real cerca; el test por píxel ~7 %: se
  podría saltar por dibujo con cajas en la CPU), escalado final (Catmull 9 lecturas + nitidez 4).

## 0. Merge con upstream a53eed8 (2026-11-29) y después optimización de GPU

Registro del teléfono de la APK 09:31 (`run_android.0931.log`, ~58 min de campaña): mediana 60 fps, pero el 21 % de los tramos
de combate va a 44-56 fps, todos con la GPU limitada por calor a 443 MHz y ocupada 95-98 % (7,5-9,8 M ciclos por cuadro;
a 443 MHz caben 7,4). La CPU no limita. Hace falta quitar a la GPU un 15-22 % sin recortes visuales. El usuario vio además
fallos y un bloqueo en la campaña (sin describir aún: preguntar).

Orden elegido por el usuario: **primero el merge con upstream**, luego medir con su benchmark y optimizar la GPU (contorno
propio del juego en una pasada, cadena del bloom, tráfico de memoria; ver la propuesta en la conversación del 29).

Merge de origin/main a53eed8 (44 commits: dibujos residentes en GPU con transform feedback `TTT_GPU_RES`, luchadores nativos
`TTT_NATIVE_FIGHTERS`, reserva de texturas `TTT_TEX_POOL`, 2D con varias texturas `TTT_GL_MULTITEX`, envío temprano
`TTT_GL_EARLY_FLUSH`, benchmark `TTT_BENCHMARK=1`, selección BT3/Sparking en más modos y en red):
- [x] Commit previo `ae2ee33` (emboscada/picado a 60 fps + `tp_diag` temporal).
- [x] Conflictos (`gpu_gl.h` 27, `gpu.cpp` 2, `window.cpp` 2, `wrappers60.inc` 2) resueltos para el hilo GL partido:
  - Datos por vaciado de la ruta residente (`gr_pt`, `gr_ct`, `gr_mstage`, `gr_up`, `gr_jobs`, `gr_bt`, `gr_ft`, `gr_smp`,
    `gr_so`, `gr_sn`, `gr_ref`, `gr_nv/np/nc`, `gr_refok`) viajan en `FlushPkt` (macros `gr_* -> fq.gr_*` en el lado GL).
    El fin del lote del lado de lectura (`gr_gen++`, `gr_reset` → `gr_mtop = 0` + `gr_clear_draws`) va en `pk_pack`; el lado
    GL limpia su paquete con `gr_fq_clear` (sustituye a `gr_end`). `gr_job_k` pasa detrás de las macros (escribe el paquete).
  - `gr_gl_dec()`: el programa y los búferes residentes se crean en el hilo GL (`gl_sync`) aunque los pida la lectura.
  - Reserva de texturas en el lado de lectura (nombres; edad 4 cuadros, no 3; los borrados con `gl_post`).
  - `glr_tex_par` usa los campos `ch_*` de `TexState` (+ `ch_dyn` nuevo), no `e.chain->` (la entrada puede cambiar).
  - Uniforms de `glr_state` con `glm_*` (upstream deja el programa ligero enlazado entre dibujos: `glr_lite_keep`);
    `glm_4f` nuevo para la mezcla con máscara de bits. El programa ligero con paleta nunca en trabajos residentes.
  - Anillo de vértices: sin él cuando hay vértices residentes (`gr_nv`): el transform feedback escribe en `gv_vbo`.
  - `ol_fit_gv` también ajusta con los trabajos residentes (centros de cajas de huesos) y sigue calculando `fz_cur`.
  - Mezcla de los dos perfiladores de GPU (`TTT_GPU_PROF=2` con glFinish + marcas de tiempo de upstream).
- [x] Upstream deja la ruta residente, los luchadores nativos y la cel por GPU dentro de `#ifdef _WIN32`: aquí `#if TTT_HAS_GL`
      (6 bloques de `gpu.cpp`, igual que hicimos con `gv_prim`). Su shader (`GR_VS`) pasa por `gl_es_src` + precisión de
      `samplerBuffer` en GLES. `benchmark.inc`: `cpuid.h` solo en x86. SDL: `psp_window_present_gpu/bm_end/ram_mb`.
- [x] `GL_TEXTURE_LOD_BIAS` ya no se pone en GLES (`glr_lod_bias`): la nueva comprobación de errores de upstream lo
      mostraba (0x500, ya pasaba antes sin verse).
- [x] Termux, driver nativo (demo): 60 fps, `TTT_GLGUARD=1` sin avisos, `gpu_res: listo`, ~500 prims residentes por cuadro.
      Hilo GE −28 % (4,6 → 3,3 M ciclos por cuadro). GPU: A/B por cuadro de `TTT_GPU_RES` dentro del ruido (±3-5 %);
      `TTT_GL_EARLY_FLUSH=0` no ahorra GPU. `TTT_GPU_RES`, `TTT_NATIVE_FIGHTERS` y `TTT_GL_EARLY_FLUSH` se releen con `TTT_AB`.
- [x] Zink: combate con capturas bien (las franjas negras arriba en las capturas son de xshot en este X11: salen igual con
      el runtime de antes del merge, comprobado). Mismos 30 avisos de stencil que antes.
- [x] Parches para upstream `outline_fix` y `map_light_far_fix`: rehechos juntos (comparten `ol_fit_cpu`/`ol_fit_gv`) en
      `android/upstream/outline_map_light_fix.patch`, aplica limpio sobre e0ce858 = v1.1.0 (2026-12-05). Los viejos y
      `bar_name_fix` (sustituido por upstream) borrados. `vfpu_fp_contract` y `ambush60_fix` aplican.
- [ ] Teléfono: APK del merge (ver fecha en la conversación). Comprobar fps, «hilo GE», líneas `gpu_res:`/`nativo:`,
      `gl: error` (debe haber 0), luchadores/sombras/contornos, selección BT3, y que el picado/emboscada sigan bien.

## 1. Seguir probando en el teléfono (APK 14:57, 2026-11-23: merge con upstream)

APK 14:57 = la 13:21 + upstream 732dd81 (selección BT3, fase de mapa BT3, personajes con clave, creador de mods...).
- [x] Partida normal y combates: nada roto con el merge (confirmado por el usuario, 2026-11-24). Registro guardado en
      `run_android.1457.log`: ~28 min, 12 combates en 10 mapas (aldea Namek incluida), mediana 60 fps, p10 58,3. Bajón a
      45-49 fps unos 35 s (perf 267-271, ruinas de la ciudad) = calor: GPU fijada a 389-443 MHz, 98 % ocupada, 59-60 °C;
      se recupera sola a 60. Picos de ~390 ms = carga de cada combate (uno por mapa, como antes). Luz del ki en el mapa:
      30 líneas, ninguna fuente fuera de 2·N+20 (máx. 211 unidades). Avisos `stencil sin reflejo en alfa` = los mismos 30
      que en registros anteriores. Al final: segundo plano → «el sistema cierra la app» → «volviendo» (preguntar qué se hizo).
- [ ] Opcional: `TTT_SEL_STYLE=1` en `graphics.cfg` y Entrenamiento → Free Training (selección estilo BT3).


En `/sdcard/TTTRecomp/TTTRecomp.apk`: B5 (presentación asíncrona) + limpieza del diagnóstico, sin cambios de comportamiento.
La APK 13:00 (B5) ya se probó: ~5,5 min, mediana 60 fps, sin fallos (`run_android.1300.log`), pero el usuario jugó poco.
El registro de la APK 00:24 (28 min, mediana 60 fps, mínimo 55,7; solo Páramo e Isla, la aldea no se jugó) está en
`run_android.0024.log`.

- [x] Registro de la APK 13:00: fps y líneas `presentacion:` bien (listo ~0,76 ms, pintado ~0,4 ms; hilos GE/GL ~25 %).
- [ ] Destellos negros o cuadros viejos (sobre todo en escenas a 30 fps y al abrir/cerrar el menú F1/atrás): si salen,
      probar con `TTT_GL_ASYNC=0` en `graphics.cfg` para saber si es B5.

- [x] Aldea Namek sin el velo blanco/cian: confirmado por el usuario (2026-11-23).
- [ ] Un mapa con muchos ki (ráfagas, rayos): el suelo debe seguir iluminándose con el color del ki.
- [ ] La Isla: tenía otra luz lejana (blanca), así que puede verse algo menos lavada. Confirmar que no queda peor.
- [ ] Pedir `run_android.log`. Buscar `cel: luz del ki en el mapa ... (luchadores hasta N)`: todas las fuentes deben quedar
      por debajo de 2·N+20 (antes había una a ~7000 unidades con N = 0).
- [ ] Repetir lo que no se probó con la APK 22:22: pantalla dividida, varios cambios de mapa, segundo plano y volver.
- Registros guardados: `run_android.2309.log` (APK 22:22, capturas de la aldea) y `run_android.prev_2222.log` (APK 15:07).
  El de las 22:48 (22 min, 60 fps, hilo GE 5,6 ms) se sobrescribió, pero sus cifras están en `PLAN_HILO_GE.md` (B4).

## 2. Aldea Namek: hecho y confirmado en el teléfono (2026-11-23)

Causa: la «luz del ki en el mapa» (`map_light_frame`, solo con bloom) tomaba por un ki una pieza clara del escenario a ~7000
unidades. El filtro de lo lejano (`vcl_add`) usa la profundidad de los luchadores (`fz_prev`), y esa profundidad solo se
calculaba con cel encendido. Arreglo en `gpu_gl.h`:
- `ol_fit_cpu`/`ol_fit_gv` también calculan `fz_cur`.
- Sin luchadores dibujados, el límite fijo es 1500 unidades.

- [x] Marcado en `ROADMAP_ANDROID.md` (Fase 5) y en B4 de `PLAN_HILO_GE.md`.
- Parche para el repo original: `android/upstream/map_light_far_fix.patch` (contra origin/main e16b485, comprobado con
  `patch --dry-run`). No se ha enviado: lo decide el usuario.

## 3. Fase del hilo GE: cerrada (2026-11-23)

El usuario prefiere terminarla del todo, pensando en un posible modo de 120 fps.

- [x] **B5: presentación asíncrona** (2026-11-23, `TTT_GL_ASYNC=1` por defecto). Detalle y medidas en `PLAN_HILO_GE.md` (B5).
      No añade un cuadro de retraso: la latencia SetFrameBuf→pintado sube menos de 0,5 ms. Probada en el teléfono (APK 13:00).
- [x] **Limpieza del diagnóstico temporal** (2026-11-23, APK 13:21): quitados `TTT_GLPROF` (gpu_gl.h) y `TTT_SHOT_AT` (gpu.cpp).
      Se quedan como opciones de depuración, apagadas por defecto: `TTT_GLGUARD=1` (gpu_gl.h; avisa si se llama a GL fuera
      del hilo GL, hace falta para el merge con upstream) y `TTT_ALL_MAPS=1` (stages.inc; la aldea Namek en Termux).
      Comprobado en Termux: combate bien y `TTT_GLGUARD=1` sin avisos.
- [x] Fase 3 del plan (framebuffer fetch para máscara de bits y ABSDIFF): hecha, medida y **descartada** (2026-11-23).
      Quita el 87 % de las copias, pero en el Adreno 830 la GPU gasta +60-94 % en combate (también en modo no coherente).
      Guardada en `android/experimentos/fbf_mask_absdiff.patch`; detalle en `PLAN_HILO_GE.md` (Fase 3).
- Nota sobre 120 fps: la CPU ya da (unos 171 fps «sin espera»). El límite es la GPU (~80 % ocupada a 60 fps con el
  teléfono caliente): haría falta resolución x2 o menos efectos. La lógica a 120 necesitaría un parche como `patch_60fps.py`
  (cosa de upstream) o cuadros intermedios.

## 4. Actualizar con upstream (origin/main 732dd81, 32 commits): hecho (2026-11-23, APK 14:57)

- [x] Commit local de nuestro trabajo: `39cf925` en `android-port` (sin push; identidad local neutra en `.git/config`).
      Fuera del commit (`.git/info/exclude`): `build_state.json`, `tools/at3_to_wav` (binario), `android/backup/` (dato del juego).
- [x] `git merge origin/main` (upstream avanzó de e16b485 a 732dd81: +9 commits de la selección BT3 / fase de mapa).
      Conflictos resueltos:
  - `charge_list.inc`: lo de upstream (su arreglo del nombre de la barra; `android/upstream/bar_name_fix.patch` sobra).
  - `wrappers60.inc`: versión de upstream (LF) + nuestros renombrados `psp_*_g` (lado del juego del hilo GE).
  - `gpu_gl.h`: metal de Cel BT3 (`metal_up`/`metal_nf`) viaja en `FlushPkt` (se toma en `pk_snap` bajo `tpal_mx`); el
    `scr_fade` nuevo (lee memoria del juego) va en `PkSnap`; `glr_m3d_pin` y `glr_m3d_paste(..., pin)` saltan al hilo GL.
- [x] Interfaz nueva: `params_editor.h` y `roster_view.h` solo entran por `menu.h` (bloque Win32): no se compilan en SDL.
      `select_menu.inc` y `scene3d.inc` no usan Win32.
- [x] Parches de `android/upstream/`: `outline_fix`, `vfpu_fp_contract` y `map_light_far_fix` NO están en upstream y
      aplican limpio sobre 732dd81. `bar_name_fix` queda sustituido.
- [x] Regenerar `generated/src` (`recomp.txt` +8 líneas en `[wrappers]`, `patch_roster.py` cambiado) y compilar, sin errores:
      `build_from_iso.py --iso ~/storage/shared/Game1/Game2/Game2/Game2.iso --eboot .../ULUS10537_EBOOT.BIN --root . --resume
      --until compilar --jobs 2` (luego sin `--until` para el paso de assets).
- [x] Assets: 17 parches nuevos (`free_mp_navbar.txt`), 0 fallos; `install_data.sh` hecho (game/, assets/, games/).
- [x] Probado en Termux con `TTT_GLGUARD=1` (sin avisos): combate con y sin `TTT_GE_SPLIT`, selección 3D, selección
      estilo BT3. Upstream solo activa el estilo BT3 (`TTT_SEL_STYLE=1`) en Entrenamiento → Free Training y en
      Multijugador → Local con 2 humanos o más; en Free Battle sigue la selección del juego.
- [ ] Metal de Cel BT3: sin probar (hacen falta personajes BT3 con tablas de metal; ninguno instalado).
- [x] APK 14:57 en `/sdcard/TTTRecomp/TTTRecomp.apk`.
- Reglas: conservar CRLF en los ficheros CRLF (Python en modo binario o con `newline=''`).

## 5. Otros pendientes del roadmap (sin prisa)

- [ ] Teletransporte: **arreglada la emboscada (círculo) a 60 fps** (2026-11-25, APK 23:38). Registro del teléfono de la APK 23:27
      (`run_android.2327.log`): de 5 emboscadas (acciones 96/97), 2 dejaban al luchador detrás del rival (cos −1) y el rival se
      alejaba. Causa en `0x0894545C` (acciones 49 y 96-99; gemela `0x08945718`, acción 50): predice con la velocidad del rival
      (`0x0893F0A8`) × cuadros de 30 Hz y, si es < 4,63 por tick, usa la dirección de su espalda. A 60 fps la velocidad por tick es
      la mitad (3,24 frente a 6,48 a 30 fps, medido), así que siempre usaba la espalda: bien si el rival miraba al atacante, mal si
      no. Arreglo: envoltura nueva de `0x0893F0A8` en `recomp.txt` + `wrappers60.inc` (dobla la velocidad solo para esas dos
      llamadas; `TTT_AMBUSH60=0` lo quita). Termux: 9/9 emboscadas delante del rival y el rival rebota al llegar (impacto).
      Parche `android/upstream/ambush60_fix.patch` (contra origin/main 052ead0; sin enviar). `f_13.cpp` se editó a mano igual que
      lo haría el generador: al regenerar sale igual.
      **Teléfono, APK 23:38** (`run_android.2338.log`): 9 emboscadas (96/98), todas delante del rival y con impacto: arreglada.
      **Picado tras el triángulo arreglado a 60 fps** (2026-11-26, APK 09:31): contra un rival lanzado (acción 227), la
      persecución 45 → 52 (subida) → 169 (picado que lo empuja al suelo, 204/205) caía por detrás y no conectaba. Causa: el
      manejador de la 52 (`0x08968598`) apunta con `0x08947E48` = posición del rival + velocidad × 13 cuadros (4 de subida +
      9 de picado, constantes de 30 Hz) y la velocidad sale de `0x0893F304` (gemela de `0x0893F0A8`), por tick: a 60 la mitad
      de adelanto. Arreglo: envoltura de `0x0893F304` que la dobla solo para la llamada de `0x08947E48` (ra `0x08947EB4`;
      `TTT_AMBUSH60=0` lo quita también). Termux: antes 0 de 3, después 4 de 4 picados conectan. Va en el mismo
      `android/upstream/ambush60_fix.patch`. `f_13.cpp` editado a mano como el generador (`f_0893F304_orig` + envoltura).
      Detalle: a 60 la subida de la 52 dura 4 ticks (32,35 por tick), o sea la mitad de tiempo que a 30; no impide el golpe.
      Otras llamadas de `0x0893F304` (`0x08941A0C`, `0x089462DC`, `0x0894723C`, `0x0896D530`) sin tocar: no multiplican por
      cuadros fijos (producto escalar, módulo, un cuadro). `tp_diag.inc`: ahora también 52/169 con `TTT_TP_LOG=2`, y
      `TTT_TP_EVERY=1` registra cada tick (por defecto cada 3).
      Herramienta nueva en `tp_diag.inc`: `TTT_TP_LOG=2` registra cada escritura del juego que mueve o gira a un luchador en
      45/96-99 con su pc, función y últimas llamadas (gancho en `psp_st_slow` y `psp_fn_count_slow`). Quitar `tp_diag.inc`, su
      llamada, el include y los ganchos (`step_census.inc`, `traces.inc`) al cerrar el tema. **Quitado el 2026-12-05.**
- [ ] Nombre del rival sobre su barra pequeña: arreglado, falta verlo en el teléfono (con upstream llega su propio arreglo).
- [ ] Volver de segundo plano con el juego vivo (registro `ciclo:`): en el último registro el sistema cerró la app.
- [ ] Mando Bluetooth genérico del usuario (`gamecontrollerdb.txt`, `input: mapeo supuesto`).
- [x] Limpieza (2026-12-05): quitados los interruptores A/B de optimizaciones ya decididas, con su valor por defecto fijo:
      `TTT_LITE_KI`, `TTT_KI_CUT`, `TTT_CLR_STRIPS`, `TTT_BLOOM_FMT`, `TTT_FX_FASTBLOOM`, `TTT_SHADOW_GATHER`, `TTT_SHADOW_OCC`,
      `TTT_ATM_SPEC`, `TTT_NATIVE_FX_ZW` (las menciones en notas antiguas son historia). Se quedan como salida de emergencia en
      GPUs no probadas (se pueden poner en `graphics.cfg`): hilo GE, GL asíncrono, `TTT_VRING`, `TTT_GLES`, `TTT_FBFETCH`,
      `TTT_MAP_ZBIAS`, `TTT_GLDEBUG`/`TTT_GLGUARD`; y las herramientas de medida `TTT_AB*`, `TTT_NATIVE_EGL*`, `TTT_GPU_PROF`.
- [x] Asignar teclas/botones desde el menú táctil (2026-12-05): Controles > Táctil (más vibración del mando: intensidad y
      prueba), Combate, Especiales, Menús, Historia. Fila «Asignaciones de»: mando o teclado y ratón (por defecto el mando si
      hay uno). Tocar una fila (o Aceptar) espera el botón que la sustituye; «+» (o derecha) añade, «-» (o izquierda) quita la
      última; 5 s, un toque o Esc cancelan. Teclas y botones también por evento; sticks, gatillos y ratón por sondeo (como
      `ov_cap_step` de PC). Nombres y descripciones de las acciones movidos de `overlay.h` a `ui/action_names.h` (compartidos;
      en un merge, los cambios de upstream a esa tabla van ahí). Probado en Termux con teclado (asignar, añadir, quitar,
      cancelar). Falta en el teléfono: mando Bluetooth real y teclado físico. La compilación de Windows no se probó (solo
      se movió la tabla).
- [ ] `GL_TEXTURE_LOD_BIAS` no existe en ES: emular el sesgo en el shader si se nota.
- [ ] GPU: atmósfera ~16 %, bloom ~15 %, contorno del juego ~5 %, sombras ~3 %.
- [ ] Red (fase 6): sockets BSD y libcurl; falta el permiso INTERNET en el manifiesto.

## Cómo probar en Termux (scripts en el scratchpad, se pueden perder)

- `battlem.sh tag [ENV...]` con `MAPR=n`: n veces a la derecha en la selección de mapa.
  - Desde Páramo: 4 = Namek (tierra); 5 = Namek (aldea), solo con `TTT_ALL_MAPS=1`.
  - Opciones: `W` espera, `N` capturas, `I` intervalo.
- Ajustes del teléfono en Termux: pasarlos con `CFGX="TTT_FX_ATM=2 TTT_FX_BLOOM=2 ..."`. `graphics.cfg` manda sobre el
  entorno, así que una variable suelta no sirve.
- Si cambias carpetas de assets, `TTT_DISC_RESCAN=1` evita la caché (el mapa se sirve de la ISO: cambiar las carpetas no sirve).
