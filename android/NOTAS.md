# Notas del port a Android (para retomar)

Última sesión: 2026-11-22. Rama `android-port`, todo sin commit. Plan general en `ROADMAP_ANDROID.md`.

**Lista de lo que falta, en orden: `android/PENDIENTE.md`** (prueba de la APK 00:24, cierre del hilo GE con B5 y limpieza,
actualización con upstream).

**Trabajo en curso (rendimiento de CPU): `android/PLAN_HILO_GE.md`** (hilo GE; fase 1 hecha y probada en el teléfono con
la APK 13:56; «fase 1b» = recortes del hilo GE, APK 15:07 sin probar; la fase 2 queda pendiente de decisión del usuario,
ver el plan). Diagnóstico temporal que queda: `TTT_GLPROF` (gpu_gl.h, `glp_install`/`glp_report`).

## Estado

- La APK se arma en el teléfono con `python3 android/build_apk.py -j 4` (sale en `~/CLAUDE-PROYECTOS/game2/apk-tools/TTTRecomp.apk`
  y se copia a `/sdcard/TTTRecomp/TTTRecomp.apk`). Es personal: lleva código traducido del EBOOT del usuario, no se comparte.
- Datos en `/sdcard/TTTRecomp/{game,assets,games}` con `android/install_data.sh` (las tres carpetas hacen falta;
  sin `games/` no hay fuentes de nombres ni iconos). Registro de cada partida: `/sdcard/TTTRecomp/run_android.log`
  (la anterior queda en `run_android.prev.log` si se renombra antes de reinstalar).
- Funciona: arranque, menús, partida nueva y guardado, combate a 30 fps estables en Adreno 830 (driver GLES nativo),
  audio, modo inmersivo, imagen limitada a 16:9 (`TTT_MAX_ASPECT`), controles táctiles nuevos.
- Antes de armar la APK se recompila el binario de Termux (los `.o` de `generated/src` son los que entran en `libmain.so`):
  `sh android/mk_termux.sh [objetos]` (por defecto recompila `window.o`; el Makefile no sigue los `.inc` y pone
  `input.h`/`icons.h` como cabecera de todos los objetos aunque solo los incluye `window.cpp`: tras tocarlos, `touch` a los
  demás `.o` evita recompilar `gpu.o` y compañía). Después `python3 android/build_apk.py -j 2` y copiar la APK a
  `/sdcard/TTTRecomp/TTTRecomp.apk`.

## Conclusión de la última prueba (aspecto "plano")

**Los luchadores no tenían contorno negro y es un fallo del repo original, no del port.** Pasa en cualquier plataforma.

- El renderer por software del repo (`TTT_GLRAST=0`, la referencia fiel al GE de la PSP) sí dibuja el contorno.
- El renderer OpenGL no lo dibujaba ni en OpenGL ES (Adreno nativo, Zink) ni en OpenGL 4.6 de escritorio (Zink con
  `TTT_GLES=0`), y sin errores del driver (`TTT_GLDEBUG=1` solo avisa de `GL_TEXTURE_LOD_BIAS`, inexistente en ES).
- Causa: la ruta GL sustituye el contorno del juego por su «delineado absoluto» (`ol_pass`, en `gpu_gl.h`), que solo se
  activa si `ol_fit` es verdadero (ajuste profundidad GE ↔ profundidad de vista de los luchadores, `z = A + B / vz`).
  Ese ajuste estaba dentro de `toon_normals()` / `toon_normals_gv()`, que salen antes (`if (!any) return;`) cuando ningún
  luchador está marcado como toon, o sea con `TTT_CEL=0`, que es el valor por defecto. Con el cel apagado `ol_fit`
  nunca se ponía y no había contorno. Con `TTT_CEL=1` sí aparecía (así se confirmó).
- Arreglo: el ajuste pasa a `ol_fit_cpu()` / `ol_fit_gv()`, llamadas también en la salida temprana. Verificado en Termux
  (demo del título): el contorno aparece con la configuración por defecto, igual que en el renderer por software.
- Pendiente: que el usuario lo confirme en el teléfono en un combate.

Otras conclusiones de esa prueba:
- El "suavizado" es del repo y se deja como está: `TTT_SCALE=1` (480x272) ampliado con `TTT_FILTER=2`, más el
  desenfoque de movimiento `TTT_FX_MBLUR=2`. Se cambia en `graphics.cfg` (no hay menú F1 en Android todavía).
- Nombres en las barras de vida: en el repo solo existen con las barras BT3 (`TTT_HUD_BT3=1`, `charge_list.inc`,
  `nm_draw`). Con el HUD original no se dibujan. Falta que el usuario confirme con una captura de PPSSPP si el HUD
  original de la PSP muestra nombres.
- `graphics.cfg` tiene prioridad sobre las variables de entorno: para pruebas hay que escribir los valores en el archivo
  (script de pruebas `cfgrun.sh` en el scratchpad, se pierde al reiniciar).

## PR para el repo original (MarquitoK/TTTRecomp)

Parche aislado, el arreglo del contorno junto con el de la luz de ki del mapa (comparten código), contra upstream v1.1.0
(e0ce858): `android/upstream/outline_map_light_fix.patch` (rehecho el 2026-12-05; aplica limpio). No incluye nada del port a Android. No se ha enviado: el usuario decide.

Título propuesto: **GL renderer: fighters lose their outline when cel shading is off**

Descripción propuesta:

> With the default settings (`TTT_CEL=0`) the OpenGL renderer draws no outline on the fighters, while the software
> renderer (`TTT_GLRAST=0`) does. The GL path replaces the game's own outline with the absolute outline pass
> (`ol_pass`), which only runs when `ol_fit` is set. That depth fit (GE depth vs view depth of the fighters) was
> computed inside `toon_normals()` and `toon_normals_gv()`, and both return early when no fighter is marked toon,
> which is always the case with cel shading off. So `ol_fit` stayed false and the outline never appeared.
>
> This moves the fit into `ol_fit_cpu()` and `ol_fit_gv()` and also calls them on that early return. Behaviour with
> `TTT_CEL=1` is unchanged.
>
> Found while porting to Android (Adreno 830), and reproduced with Mesa (Zink over Turnip) in both GLES 3.2 and
> desktop GL 4.6 core. I could not test it on Windows.

Para mandarlo: fork del repo, rama nueva desde su `main`, `git apply android/upstream/outline_map_light_fix.patch`, commit y PR.
Avisar en el PR de que no se probó en Windows.

## Sesión 2026-11-19 (tarde): menú, teclado, controles

- Confirmado por el usuario: el contorno sale en la APK. Botones táctiles "mejor que antes, aunque podrían pulirse más".
- Nuevo `runtime/ui/menu_sdl.inc` (incluido por `window_sdl.inc`): menú de ajustes táctil, teclado del nombre, editor de
  controles, contador de FPS, `settings.cfg` (idioma, encaje, sonido 3D). `android.cfg` guarda controles y `max_aspect`.
- En la APK los `.cfg` viven en `/sdcard/TTTRecomp/generated/src/`.
- Probado en Termux:X11 (ventana 1280x590 = forma del teléfono, `TTT_TERMUX=0` + `TTT_WINDOW` en graphics.cfg): menú con
  teclado y con ratón, idioma al momento, editor (arrastrar, Listo guarda), teclado del nombre ("trunks" llega al juego).
  Sin probar en el teléfono: teclado de Android (IME), botón atrás, vuelta de segundo plano.
- Las capturas del usuario (PPSSPP vs APK, `~/storage/shared/Game1/Game2/Game2/`) muestran que en GL faltan el nombre del
  rival y el círculo de fijación. Reproducido en Termux; con `TTT_GLRAST=0` el círculo sí aparece. No es `TTT_TEXT_NAMES`.
- Utilidades de prueba en el scratchpad de la sesión: `run.sh`, `shot.sh`, `mk.sh`, `bin/xclick` (clic/arrastre XTest).

## Rendimiento (sesión 2026-11-19, mediodía)

El usuario no llega a 60 fps con x4 (1920x1088), 60 fps y efectos. Medido:
- Registro del teléfono (x1, 30 fps, combate): el hilo de emulación ya gastaba ~16,5 ms por cuadro (GE 5,9, código
  traducido 3,8, envío a GL 3,8, presentación 1,0): "sin espera" daba 50-60 fps equivalentes. A 60 fps el límite
  principal es la CPU de ese hilo, antes que la GPU.
- Perfilador propio por muestreo (LD_PRELOAD, scratchpad `prof/sampler.c` + `prof/report.py`; simpleperf está bloqueado
  sin root). Ojo: las direcciones de retorno en la pila llevan PAC (bits altos), hay que enmascararlas a 39 bits.
- Encontrado y corregido en el hilo de emulación (−14 % de trabajo por cuadro en la demo):
  1. `perf_clock()` en ARM usaba `steady_clock::now()` (clock_gettime), llamado por cada orden GE y primitiva: 10-14 %.
     Ahora lee `CNTVCT_EL0` (perf.h).
  2. `getenv` en caminos calientes (glr_flush_queue, atm_pass, primitive_one, wat_on, toon_tpal...): ~2 %. Caché con
     invalidación en setenv/unsetenv/putenv (window_sdl.inc, solo SDL).
  3. TLS emulado de Termux (`__emutls_get_address` en cada thread_local): ~2 %. `-fno-emulated-tls` (Termux y APK);
     Bionic exige alinear el TLS del ejecutable a 64 (variable `tls_align64`); la APK recompila gpu.o y online.o con -fPIC.
- Sin medir aún en el teléfono con los ajustes del usuario: falta saber si después de esto manda la CPU o la GPU
  (mirar `presenta` / `intercambio` / `espera` en los informes `perf N:` del registro).
- Siguiente palanca grande: el procesado de la lista GE va en el hilo del juego (`ge_advance` ~53 % del trabajo del hilo,
  `primitive_one`, `gv_prim`). Llevarlo a un hilo propio (como PPSSPP) solaparía GE y código del juego. Es un cambio grande.

## Rendimiento (sesión 2026-11-19, tarde): registro del usuario y driver nativo

Registro del usuario (APK de las 10:36, x4, 60 fps, efectos, combate): ~41 fps. Por cuadro ~24 ms = ~13,8 ms de trabajo del
hilo del juego (generado 2,7, ge 4,6, raster 4,5) + **10,4 ms en `intercambio` (el swap)**, con `espera` ~0.
Medido desde Termux con el **driver nativo de Qualcomm** (modo nuevo `TTT_NATIVE_EGL=1`, ver abajo), demo de combate, mismos ajustes:
- Fuera de pantalla va a 55-60 fps con el swap casi gratis: la GPU no es el límite por sí sola.
- Con `glFinish` en cada cuadro (`TTT_NATIVE_SYNC=1`) la espera a la GPU es de 13-24 ms; bajar de x4 a x3 casi no la
  cambia (21 → 19 ms): el coste no es de píxeles. Apagar efectos uno a uno: sombras suaves −3,5 ms, atmósfera −2,7, el
  resto (desenfoque, bloom, contorno) dentro del ruido.
- Una ruptura de pasada (copia o cambio de destino) cuesta ~0,06 ms en este driver (benchmark `bench/rpb.c` del
  scratchpad); en combate hay unas 40 por cuadro (14-18 copias de la máscara de bits de las sombras, `glr_copy_rect`).
- **El teléfono baja frecuencias por temperatura**: tras unos minutos de pruebas los núcleos grandes quedan topados a
  ~1,7 GHz (de 4,47). El mismo combate pasa de ~10 a ~16 ms de CPU. Todo ahorro de trabajo cuenta doble.
Corregido:
1. **Esperas activas**: las esperas de vblank y de lectura del mando (`subsystems.inc`) giraban preguntando la hora los
   últimos ~2 ms, dos veces por cuadro (18 % del tiempo "ocupado" del hilo en el perfil). Ahora `wait_tail` duerme con
   `nanosleep` fino (fuera de Windows). No da fps directos, pero quita calor (= menos bajada de frecuencias).
2. `raw_clock` de la ventana SDL usa el contador de la CPU en ARM64 (antes `SDL_GetPerformanceCounter`).
3. **Soltar al juego antes del swap (`psp_hook_release`): PROBADO Y DESACTIVADO.** APK 11:47 en el teléfono: parpadeos
   negros, fallos visuales y peor ritmo. El hilo del juego empieza a dibujar el cuadro siguiente (borra/escribe los
   destinos) en su contexto GL mientras la ventana aún no ha mostrado el anterior: entre contextos distintos Adreno no
   ordena eso solo. Además el swap en paralelo tardaba 17-19 ms (= cola de GPU) y el raster del juego se bloqueaba en el
   driver. Ahora apagado por defecto; `TTT_EARLY_RELEASE=1` lo enciende. Para que fuera correcto haría falta una valla
   (`glFenceSync` tras el dibujo de la ventana + `glWaitSync` en el contexto del juego antes de su primer comando).
4. **Consultas de tiempo de GPU en GLES**: la APK 11:47 las activó sin querer (al añadir los nombres EXT): cada 4 cuadros
   consultas + `glFlush` por zona, y valores basura en el registro ("gpu: ms por cuadro 1.7e13"). Ahora en GLES solo con
   `TTT_GPU_PROF=1`.
Conclusión del registro 11:47: en combate el límite es la GPU (swap = 17-19 ms). El juego va a 60 o, si un cuadro pasa
de 16,7 ms, espera al vblank siguiente y queda a 30 (registro anterior: 30,00 fps clavados). Hay que bajar el coste de
GPU a x4 con efectos: sombras suaves, atmósfera, desenfoque de movimiento (TTT_FX_MBLUR=3), copias de la máscara.
Registro APK 12:01 (usuario, "mejora grata"): menús y el comienzo del combate a 60; después la CPU sigue en ~12 ms
pero el swap sube de 0,2 a 9 ms (46-52 fps) con la misma escena: la GPU se ralentiza con el calor. En Termux tras varias
pruebas: GPU topada a 443-734 MHz (de 1200), núcleo grande a 1,7 GHz (de 4,47), 55-64 °C. A/B intercalado (TTT_AB) de
sombras suaves, atmósfera, desenfoque, bloom y contorno en modo sincronizado: ninguno da una diferencia estable (±1-7 ms
de ruido, a veces "apagado" sale más lento): el coste está repartido y manda la temperatura. Tirones aparte: compilar
un pase la primera vez (54 ms), lecturas de disco (sceIoRead 20-90 ms) y subidas de textura al cambiar de escena.
Añadido: el informe imprime "relojes GPU x/max MHz, temperatura, CPU grande, CPU 0" (sysfs de Qualcomm) cada periodo.
Herramientas nuevas (solo Termux):
- `TTT_NATIVE_EGL=1`: el driver GLES del teléfono (/system/lib64/libEGL.so) dibuja en un pbuffer, sin Mesa ni X11
  (`TTT_NATIVE_EGL_SIZE=3120x1440` para el tamaño de la pantalla del teléfono). La ventana X queda negra. Ritmo con una
  valla dos cuadros atrás, como una cadena de swap. `TTT_NATIVE_SYNC=1`: `glFinish` por cuadro.
- `TTT_GPU_PROF=2`: tiempo por zona con `glFinish` (en Adreno las consultas de tiempo dan basura). Poco útil: el coste fijo
  de cada `glFinish` domina.
- `TTT_AB=CLAVE=VALOR` (+ `TTT_AB_S`, 4 s): alterna un ajuste dentro de la misma partida e imprime el tiempo por cuadro
  de cada lado cada 30 s. Con escenas que cambian, 4 s se correlaciona con la escena: usar periodos largos o una escena fija.
- Las consultas de tiempo en GLES usan los nombres EXT (`glGetQueryObjectui64vEXT`).

## Sesión 2026-11-19 (tarde, 15-16 h): registro 12:29 (Batalla 100, Namek tierra) y cuadros negros

Registro del usuario (APK 12:24, guardado como `/sdcard/TTTRecomp/run_android.1229.log`): Batalla 100, 2 vs 2 (Goku y 18
contra Cui y Célula), Planeta Namek (tierra), x4, 60 fps, efectos.
- Rendimiento: limitado por la GPU y por la temperatura. Ya en los menús la GPU estaba topada a 607 MHz (de ~1200) a 54 °C.
  En combate: 60 fps al principio, luego 45-52 fps con `intercambio` 6-10 ms y, al final, 32-34 fps con la GPU a 389 MHz
  (intercambio 15-19 ms, picos de 70-80 ms). La CPU del hilo del juego sigue en ~10-12 ms por cuadro.
- Dos avisos del renderer GL en cada cuadro de ese combate (nunca vistos en la demo): «mascara de bits junto a mezcla»
  (las siluetas de las sombras, un bit por luchador en el destino 4444 0x11580000, dibujadas con mezcla: GL ignoraba la
  máscara y pisaba los bits de los otros luchadores) y «stencil junto a mezcla de alfa doble» (no copiaba la referencia
  de stencil al alfa). Corregido: con máscara + mezcla el shader hace la mezcla GE contra la copia del destino
  (`bl_on`, `bl_fac`) y después aplica la máscara; el stencil con alfa doble usa la misma mezcla de doble fuente que sin
  doble (`salida_mezcla` ya lleva el alfa doblado). Verificado forzando la ruta en la demo (sin cambios visibles, sombras bien).
  En el registro nuevo debe salir «gl: mascara de bits 0x... con mezcla en el shader (fuente F destino D ecuacion E)».
- **Cuadros negros en los efectos (humo, explosiones) con `TTT_FX_ATM` encendido**, en Termux (Mesa/Zink) y en cualquier
  mapa: el factor de mezcla constante (GE `FIX`, `GL_CONSTANT_COLOR` + `glBlendColor`) se pierde tras el pase de
  atmósfera y el destino se multiplica por 0. Los efectos aditivos usan fuente 2·alfa, destino FIX blanco. Corregido:
  constante blanca = `GL_ONE`. Con el driver nativo de Adreno (`TTT_NATIVE_EGL=1`) NO pasaba: es un fallo de Mesa, no
  explica lo que ve el usuario en el teléfono. Las constantes que no son blancas siguen usando `glBlendColor`.
- Falta saber qué errores visuales ve el usuario en el teléfono: pedir capturas.
- Herramientas de esta sesión (scratchpad, se pierden): `burst.sh` (ráfaga de capturas X11 + lámina), `bin/montage.py`,
  `bin/pngsheet.py`. Truco para probar un mapa en la demo: intercambiar las carpetas `assets/Packfile/Maps/03_map_city_ruins`
  y la del mapa (la demo carga el 03); devolverlas después.

## Sesión 2026-11-19 (17 h): coste de GPU en combate (registro 16:09)

Registro del usuario (APK 16:03, guardado como `/sdcard/TTTRecomp/run_android.1609.log`): Batalla 100 en Namek (tierra) y
Entrenamiento. CPU del hilo del juego ~11,5 ms por cuadro (generado 2,5, ge 3,5, raster 4, presenta 0,7). Con la GPU a
967 MHz o más va a 60; con el tope térmico en 734 MHz baja a 45-50 (intercambio 6-9 ms). El usuario ve además **cuadros
negros en el cielo al terminar un combate**, poco constantes: sin reproducir; pedir una captura.
Herramientas nuevas:
- El informe `perf N:` imprime «GPU ocupada X%, M ciclos por cuadro» (`gpu_clock_stats` de kgsl: µs ocupada por nivel de
  reloj × MHz). Ojo: los ciclos suben algo con el reloj (las esperas a memoria cuentan más ciclos a más MHz).
- A/B por cuadro: `TTT_AB=CLAVE=VALOR TTT_AB_S=f TTT_NATIVE_SYNC=1` alterna cada 2 cuadros y solo cuenta el segundo (el
  juego empieza un cuadro antes de que llegue el cambio); imprime «ab: GPU M ciclos por cuadro» cada `TTT_AB_R` s.
  Con `TTT_AB` puesto, `ab_live()` hace que sombras suaves, efectos (fx_params), atmósfera y sol se relean en cada uso.
  Es la única medida estable que he encontrado (A/B de varios segundos o ejecuciones separadas: ruido de ±20 %).
- `TTT_GPU_PROF=2` (zonas con glFinish) ya funciona en GLES (la comprobación de GLES iba antes y lo anulaba).
- Scratchpad (se pierde): `bench.sh` (demo con el driver nativo y los ajustes del teléfono, tabla), `ab.sh`, `tab.py`,
  `bench/sh.c` (microprueba del shader de sombra suave).
Reparto medido (demo de combate, x4, ajustes del teléfono, % de los ciclos de GPU por cuadro):
- Luz del ki en el mapa (con bloom): **16-28 %**. No por el cálculo sino porque los vértices con `pf > 0.5` sacaban todo el
  escenario del programa ligero al completo.
- Sombras suaves: la versión vieja costaba un 18 % más que la nueva; la nueva aún cuesta ~10 % frente a apagadas.
- Atmósfera: 16 % (Mejorada frente a BT3: ~1,5 %). Bloom en sí: 2,5 %. Desenfoque de movimiento: ~0.
Corregido:
1. **Sombra suave**: la máscara de CLUT es un bit, así que la paleta solo da la entrada 0 o la `clut_masc`; el resultado es
   la mezcla de esos dos colores por la proporción de bits (igual que antes, ±1/255 en la microprueba). En GLES usa
   `textureGather` del canal que lleva el bit (`soft_g`); 104 lecturas por píxel pasan a 15. Microprueba: 6,7 → 2,0-2,7 ms
   por pantalla. `TTT_SHADOW_GATHER=0` = por texel.
2. **Luz del ki en el programa ligero** (`GLR_FS_LITE` lleva `vpo`, `toon_px`, `fx_lp`, `fx_lc`, puestos con
   `glProgramUniform4f(v)`): −16 %. `TTT_LITE_KI=0` lo apaga en las ejecuciones A/B.
3. **Bloom rápido**: si el bloom es el único efecto de pantalla del cuadro, el brillo se mezcla sobre el destino (suave:
   `ONE, ONE_MINUS_SRC_COLOR` = 1-(1-c)(1-g)) sin copia de pantalla ni el shader de efectos (`FXC_FS`). Solo −1,5 %.
   `TTT_FX_FASTBLOOM=0` = siempre el pase completo.
Total en combate: ~30 % menos trabajo de GPU. Capturas antes/después en X11: sin diferencias visibles.
Sin hacer: variantes del shader de atmósfera por función (16 %); `TTT_DEPTH_TEX=1` (profundidad sin copia, experimental,
sin probar); aviso «operacion de stencil sin reflejo en alfa 546» (0x222: reemplazar siempre, también si falla la
profundidad; 30 cuadros en la intro del combate).

## Problemas del repo original para PR (MarquitoK/TTTRecomp)

Cada uno por separado, contra el `main` del repo, sin nada del port:
1. **Contorno de los luchadores en GL con `TTT_CEL=0`**: listo en `android/upstream/outline_map_light_fix.patch` (ver arriba).
2. **El parche `hud_bt3` quita el círculo de fijación con el HUD clásico** (ver sesión 2026-11-20). Arreglo de verdad en
   el repo: aplicar esa entrada solo con el HUD BT3 (en el runtime, no en el paso de assets). No está preparado.
3. **`getenv` en caminos calientes** del renderer (cada cuadro, por pasada/primitiva). En Windows el getenv del CRT también
   recorre el entorno (y toma un bloqueo). Propuesta: leer los ajustes una vez y releerlos solo cuando el menú los cambia.
4. **Despacho HLE por nombre**: `psp_hle_` compara el nombre de la función con cadenas `strcmp` en cada llamada
   (~600 por cuadro, ~1 % del hilo). Propuesta: resolver el id a un manejador una sola vez.
5. **`GqZone` hace `glFlush` por zona** cuando mide la GPU: en GPUs por mosaicos parte la pasada de render. Solo afecta
   a la medición (TTT_GPU_PROF), menor.
6. **El juego espera al swap de la ventana** (fibras: el gancho corre con el juego parado). Con vsync en PC pasa lo mismo.
   Propuesta: soltar al juego tras enviar el cuadro y antes del swap, PERO con una valla GPU entre el contexto de la
   ventana y el del juego (sin ella hay parpadeos negros, visto en Adreno). Sin terminar en el port; no proponer aún.
7. **Nombre del rival con el HUD clásico**: `cl_wrap` (`charge_list.inc`) se saltaba siempre la función del juego que lo
   dibuja (0x089E6604) y solo dibujaba el suyo con el HUD BT3. Listo en `android/upstream/bar_name_fix.patch`.
8. **FMA en la VFPU con clang** (ARM64 o x86 con FMA): redondeos distintos al PC en productos escalares/vectoriales. Listo en
   `android/upstream/vfpu_fp_contract.patch` (solo un pragma en `cpu/vfpu_exec.h`).
No son del repo (son del port): perf_clock en ARM, TLS emulado. Las esperas activas son a propósito en Windows (Sleep va por ms).

## Fase 2 terminada (2026-11-19, 19:27): motor de entrada de PC en SDL

- `input/input.h` compila en SDL con `#ifdef _WIN32` solo alrededor de los dispositivos (XInput, DirectInput, HID, atajos de
  Windows). `input/sdl_compat.h` (DWORD, VK_*, GetAsyncKeyState, CRITICAL_SECTION... sobre SDL) e `input/devices_sdl.inc`
  (copia de teclado/ratón/mandos hecha en el hilo principal: `input_sdl_poll`). `input_read` corre en `psp_window_sample`
  (hilo del juego) y, si el juego lleva 250 ms sin leer, desde el gancho del cuadro. `input_publish` suma los botones táctiles.
- Iconos: `cv_text` con `stb_truetype` (`runtime/third_party/stb_truetype.h`, dominio público). `input_mode` 2 = táctil: en la
  APK arranca así; `icons_compose`/`icons_text` devuelven falso y quedan los glifos PSP. Una tecla o un mando cambian el modo.
- Ratón: es ratón del motor salvo que los controles táctiles estén visibles (entonces es un dedo). Un clic ya no muestra los
  controles táctiles en Termux (con `TTT_TOUCH=1` sí). `raton_visto`: en el teléfono los toques mueven el estado de ratón de SDL
  y no deben contar como clic.
- Esc ya no abre el menú de ajustes (es «Atrás» del juego, como en PC). Teclas de PC por defecto: WASD, clic izq. golpe,
  clic der. ki, E guardia, F dash, Shift carga, Espacio subir, Ctrl bajar, Tab pausa, 1-6 especiales con Shift.
- Probado en Termux:X11 (Zink): título, menús, Free Battle, movimiento, secuencia de especial (`TTT_INPUT_LOG=1` →
  «input: secuencia special_attack1»), cruz y START táctiles, cambio de iconos teclado ↔ táctil, Esc atrás, ruta con «ñ».
- Sin probar: mando físico (no hay en Termux) y la APK nueva en el teléfono.
- `scratchpad/bin/xcombo` (mantiene una tecla y pulsa otra con XTest) para probar especiales.

## Pendiente (orden sugerido)

1. Rendimiento: **APK 19:26 probada, 60 fps sostenidos** (ver sesión 2026-11-21). Margen ~20 % a 525-734 MHz; si la GPU
   baja a 443 MHz volvería a caer. Lo que queda: atmósfera (~16 %), bloom (~15 %), contorno del juego (~5 %), sombras (~3 %).
2. Bug de juego (visto por el usuario): tras un golpe fuerte que lanza al rival, triángulo para teletransportarse detrás
   lo deja en una dirección que no corresponde. Candidato encontrado y arreglado: FMA en la VFPU (sesión 2026-11-21 noche).
   Falta que el usuario lo repita con la APK nueva y, si sigue, que mire si en PPSSPP pasa igual (puede ser del juego).
3. ~~Nombre del rival~~: arreglado (sesión 2026-11-21, `android/upstream/bar_name_fix.patch`). Falta verlo en el teléfono.
4. Volver de segundo plano (contexto GL): revisado y con registro `ciclo:` (sesión 2026-11-21 noche). El primer registro
   del teléfono acaba al irse a segundo plano (sesión 2026-11-21 mañana); la APK 11:31 registra más pasos: falta repetirlo.
5. `GL_TEXTURE_LOD_BIAS` no existe en ES: emular el sesgo en el shader si se nota.
6. Red (sockets, libcurl; falta el permiso INTERNET en el manifiesto).

## Sesión 2026-11-21 (mañana): registro de la APK 03:14 (APK 11:31)

Registro del usuario (`run_android.0314.log`, 11:27, x4/60/efectos):
- **60 fps en todo el combate** (perf 5-28), GPU a 525-607 MHz, 7,7-8,8 M ciclos por cuadro, 76-93 % ocupada. Arranque 2,9 s.
- Los picos de 1-9 s con «planif» son el juego parado con el menú abierto (no son tirones).
- **Regresión de la 03:14**: Android SDL da el **acelerómetro** como joystick (3 ejes, 0 botones) y el mapeo supuesto de
  `pads_guess` lo convirtió en mando («TTT generico», `leftx:a0,lefty:a1`): inclinar el teléfono movía el stick y el modo de
  entrada saltaba entre «mando» y «tactil» decenas de veces por combate (iconos y controles táctiles cambiando). El filtro
  `nb < 4 && na < 2` lo dejaba pasar. Arreglo: `SDL_HINT_ACCELEROMETER_AS_JOYSTICK=0` y `pads_guess` exige ≥4 botones y
  descarta nombres con «Accelerometer»/«Sensor». Antes de la 03:14 no influía (solo se leen `SDL_GameController`), así que no
  es la causa del fallo del teletransporte, que es anterior.
- Segundo plano: el registro acaba en `ciclo: a segundo plano` → `menu: abierto`, sin `ciclo: de vuelta`. No se sabe si el
  usuario volvió (cuelgue al volver) o si Android cerró la app (lo normal con un juego grande; SIGKILL no deja rastro).
  Nuevo registro desde el vigilante de eventos (hilo de Java): `ciclo: en segundo plano / volviendo / memoria baja /
  el sistema cierra la app (aviso del sistema)`. «volviendo» sin «de vuelta» = cuelgue en la vuelta.
- Sin mando Bluetooth ni prueba del teletransporte en este registro.
- **APK 11:31 copiada a `/sdcard/TTTRecomp/TTTRecomp.apk`, sin probar.**

## Sesión 2026-11-21 (noche): mandos, ciclo de vida y coma flotante

Mando genérico Bluetooth (`ui/window_sdl.inc`, `pads_open`):
- Cada mando abierto escribe `input: mando NOMBRE (tipo ..., vibracion si/no)` y `input: mapeo GUID,...` (la línea de SDL).
- `gamecontrollerdb.txt` en la carpeta de `android.cfg` (`/sdcard/TTTRecomp/generated/src/`) se carga con
  `SDL_GameControllerAddMappingsFromFile`: si el mando sale mal, se copia su GUID del registro y se escribe una línea propia.
- Un joystick que SDL no reconoce como mando (`SDL_JOYDEVICEADDED` también llama a `pads_open`) recibe un mapeo supuesto:
  botones 0-3 cara, 4-5 hombros, 6-7 select/start, 8-9 sticks, 10 guide; ejes 0-1/2-3 sticks, 4-5 gatillos; cruceta 0.
  Se escribe `input: joystick sin mapeo: ...` y `input: mapeo supuesto: ...`. Probado con `SDL_JoystickAttachVirtual`
  (12 botones, 4 ejes, 1 cruceta): pasa a mando, Start/stick/cruceta responden. En Android casi nunca hará falta: SDL arma
  un mapeo propio con los KEYCODE_BUTTON_* de Android. El atrás de un mando llega como BACK (Select), no abre el menú;
  sin botón Guide, el menú es Start+Select.

Volver de segundo plano (revisión del código de SDL 2.32.10, sin teléfono):
- El gancho de la ventana corre en el hilo principal con el juego (fibra) parado; `eventos()` → `SDL_PollEvent` →
  `Android_PumpEvents_Blocking`: al pausar, `android_egl_context_backup` suelta el contexto (el actual según SDL, `gl_rc`,
  activado siempre con `SDL_GL_MakeCurrent`) y se bloquea; Java destruye la superficie solo tras eso (espera hasta 500 ms).
  Al volver crea la superficie nueva y `android_egl_context_restore` reactiva `gl_rc` con ella. Los contextos de los hilos
  de trabajo no tienen superficie. Si el juego está en una carga larga sin visitar el gancho (>500 ms), Android destruye la
  superficie con el contexto aún activo: el intercambio falla una vez y se recupera al volver.
- Registro nuevo: `ciclo: a segundo plano`, `ciclo: de vuelta, superficie WxH, contexto activo|NO ACTIVO` (`gl_is_current_main`).
- Si el driver perdió el contexto, SDL crea otro sin compartir nada y manda `SDL_RENDER_DEVICE_RESET`: ahora el juego se
  cierra con `ciclo: el driver perdio el contexto GL...` (rehacer todo el estado GL no compensa; en Adreno moderno no pasa).
- `configChanges` del manifiesto ya incluye `keyboard|keyboardHidden|navigation`: conectar el mando no reinicia la actividad.

Coma flotante (candidato al fallo del teletransporte):
- clang usa `-ffp-contract=on` por defecto: en ARM64 `acc += s*t`, `s0*t1 - s1*t0` salen como `fmadd`/`fmsub` (un redondeo).
  La VFPU (`cpu/vfpu_exec.h`) va en línea en el código traducido (`PSP_VFX`), así que vdot/vhdp/vdet/vcrsp/vqmul/vtfm/vmmul
  del juego redondeaban distinto que en PC (x86-64 sin FMA, dos redondeos). Medido con `llvm-objdump`: 20 objetos traducidos
  con FMA (f_16 1013, f_00 351, f_08 143...) + `vfpu.o` 82. Un signo cerca de cero (lado, dirección) puede cambiar.
- Arreglo: `#pragma clang fp contract(off)` al principio de `vfpu_exec.h` (lo incluyen los `decl_*.h`, así que cubre todo el
  código traducido; los .o traducidos no dependen de las cabeceras en el Makefile: recompilados a mano). Comprobado: 0 FMA.
  `gpu.o`, `hooks.o`, `boot.o`, `window.o` siguen con FMA (dibujo y añadidos del runtime, no lógica del juego).
- Para el repo: en Windows con GCC no cambia nada; con clang (llvm-mingw o -mfma) evita la misma diferencia. Candidato a PR.
- Las conversiones float→int (`psp_fcvt_*`, `f2i_sat`) ya saturan igual en todas las plataformas.

Otros:
- Fase 4: los registros del teléfono no tienen fallos de compilación de shaders (variantes incluidas): cerrado.
- `GL_TEXTURE_LOD_BIAS` en ES: solo afecta al sesgo −0,5 de las texturas escaladas con filtro (`TF_BIAS`, ruta `upc`); en ES
  la llamada da GL_INVALID_ENUM y no se aplica (algo más borrosas que en PC). Emularlo = `texture(tex0, vuv, sesgo)` con un
  uniform en GLR_FS y el programa ligero; sin hacer, poco visible.
- Sin hacer: asignar botones desde el menú táctil (el motor de acciones de `input.h` es grande; con un mando mal mapeado
  basta `gamecontrollerdb.txt`).
- Comprobado en Termux:X11 (combate libre, capturas): cámara, modelos, HUD y nombres bien tras quitar la FMA.
- **APK 03:14 (2026-11-21) copiada a `/sdcard/TTTRecomp/TTTRecomp.apk`, sin probar en el teléfono.** Qué mirar mañana: el
  teletransporte tras lanzar al rival, salir y volver a la app (líneas `ciclo:` en el registro), el mando Bluetooth (líneas
  `input: mando`/`mapeo`), el nombre del rival sobre su barra pequeña.

## Sesión 2026-11-21 (tarde): hilo GE, fase 1 (APK 12:59 y 13:56)

- Fase 1 del hilo GE hecha (detalle en `PLAN_HILO_GE.md`): hilo del juego 12,67 → 9,20 ms por cuadro en combate (Termux,
  driver nativo).
- APK 12:59: el usuario vio **parpadeos negros en la cinemática previa al combate de la ciudad en ruinas** y sombras que
  pierden intensidad un instante. Causa de los parpadeos: **carrera en los vértices diferidos** (`gv_take`, gpu.cpp): un hilo
  de cálculo podía reclamar un índice del lote siguiente antes de que el hilo GE lo rellenara (procesaba datos viejos y el
  elemento real no se calculaba). Ya existía antes del hilo GE; el hilo la hizo más probable. Arreglo: `gv_clm`/`gv_pub`
  llevan el número de lote en la mitad alta (`gv_gen`).
- La misma carrera (o el cambio de tiempos) llegó a colgar una demo en Termux con `TTT_GE_SYNC=1` (hilo GE girando en
  `gv_defer_run`). Con el arreglo, sin atascos en Termux ni en el teléfono.
- También: `pintar_gl` (window_sdl.inc) espera al hilo GE antes de pintar (protección; las visitas de la ventana ocurren cada
  ≤4 ms durante la lógica).
- **APK 13:56 en el teléfono: dos combates sin parpadeos** (registro sin «lote atascado»). Aparentemente resuelto.
- Pendiente menor: las sombras que pierden intensidad un instante (sin confirmar si siguen con la APK 13:56).
- Truco de prueba: cualquier `TTT_...=valor` en `graphics.cfg` del teléfono se aplica al arrancar (p. ej. `TTT_GE_THREAD=0`).
- Para sacar la pila de un hilo colgado en Termux sin depurador: `tgkill(pid, tid, SIGABRT)` (syscall 131 desde Python con
  ctypes); `fatal_error` imprime la pila de ese hilo y sale. Símbolos con `nm` restando la base (dirección de `fatal_error`).

## Sesión 2026-11-21: registro de la APK 19:26 y nombre del rival (APK 22:52)

Registro del usuario (`run_android.log` 19:35, APK 19:26, x4/60/efectos, ~2,5 min de combate):
- **60 fps de principio a fin.** GPU a 525-734 MHz (tope bajando de 1200 a 660 por temperatura, 48-58 °C), 7,5-9,4 M ciclos
  por cuadro, ocupada ~80 %. Con la APK 14:43 esos mismos relojes daban 41-47 fps. Margen ~20 %: a 443 MHz no llegaría.
- Arranque: entradas revisadas en 2,8 s.

Nombre del rival sobre su barra pequeña (fallo del repo, en todas las plataformas):
- Referencia: capturas de PPSSPP del 19 (`/sdcard/DCIM/Screenshots/Screenshot_20261119_0914*_PPSSPP.jpg`): «CPU» + nombre
  («Dr. Gero», «Monstruo Bu», «Súper Vegetto») sobre una placa gris translúcida, junto a la barra pequeña del objetivo.
- Causa: `cl_wrap` en `runtime/core/hooks/charge_list.inc` intercepta 0x089E6604 (el virtual +0xF8 de la clase de barra, que
  dibuja el nombre) y **siempre** devolvía `true` (no corre la del juego); solo dibujaba el suyo (`nm_draw`) con el HUD BT3
  (`hud_on`). El comentario decía «never in the original HUD», pero el original sí lo muestra. Con el HUD clásico
  (`TTT_HUD_BT3=0`, el de por defecto) no salía nada. `TTT_BAR_NAMES` no influye.
- Arreglo: con `!hud_on` devuelve `false` (corre la función del juego). Con el HUD BT3 queda igual. Parche aparte para PR:
  `android/upstream/bar_name_fix.patch` (sin enviar; decide el usuario).
- Comprobado en Termux:X11 (Zink, x1): «Frieza Soldier», «Gotenks», «Zarbon», «Frieza», «Trunks (Fighting Teen)» con su placa.
  La placa es muy tenue sobre hierba y se ve clara sobre cielo (igual que en PPSSPP); `TTT_BARS_LAYER` no tiene que ver (la capa
  solo actúa con `TTT_BARS_BEHIND=1`). Nombres largos pueden tocar el contador de tiempo (a ver en PPSSPP si pasa igual).
- Cómo se encontró: `TTT_TEXT_LOG` solo registra textos con glifos de botón (`on = e && atoi(e)` además deja 2 en 1); con una
  versión temporal que registra todo se vio que en combate el juego no pedía dibujar ningún nombre. Diagnósticos quitados.
- APK 22:52 copiada a `/sdcard/TTTRecomp/TTTRecomp.apk`, sin probar en el teléfono.
- Ayudas de esta sesión en su scratchpad (se pueden perder): `shots.sh tag n intervalo [ENV]` (combate libre + capturas ppm a
  resolución completa), `bin/crop.py` (recorte ppm → png), `getent.py pak dir n...` (entradas originales de la ISO).

## Sesión 2026-11-20: círculo de fijación y placa del rival (APK 14:43)

- Causa: **no es el renderer GL**. El parche de assets `games/ttt/asset_patches/hud_bt3.txt` modifica la entrada 131 de
  `Battle_UI/battle_ui_en.pak` y `battle_ui_es.pak` (`131_target.ags`, la animación del anillo): le añade una pista para que el
  anillo amarillo solo destelle al fijar un objetivo (estilo BT3). El paso de assets lo aplica siempre, así que con el HUD
  clásico (`TTT_HUD_BT3=0`) el anillo y la placa «CPU» con la barra pequeña del rival desaparecen en combate.
  ISO: 9408 bytes (blake2b-16 `0fe118d5…`); parcheada: 10048 bytes (`1e5bac83…`).
- La entrada vive en `assets/Shared/Battle_UI/battle_ui/battle_ui/target.ags` (enlace de `shared.txt`, compartida por en/es),
  no en la carpeta abierta del pak. Restaurada al original de la ISO en Termux y en `/sdcard/TTTRecomp/assets/Shared/...`.
- `android/asset_patch_skip.txt`: lista de entradas (`pak#entrada`) que `tools/asset_patches.py --apply` deja como en la ISO.
  Además `iso_entry` ahora desenvuelve el gzip de las entradas de la ISO. Se quitaron sus claves de `applied.json`.
- Contrapartida: con el HUD BT3 el anillo ya no se comporta como en BT3 (siempre visible). Arreglo bueno = elegir la entrada
  según el HUD en el runtime.
- La diferencia con `TTT_GLRAST=0` (que según la nota de ayer sí dibujaba el círculo) no quedó explicada.
- Verificado en Termux:X11 (Zink, GL, HUD clásico, Free Battle): anillo y placa visibles en todos los cuadros de combate.
- Quitados todos los diagnósticos temporales de la investigación: `RINGDIAG` (`hud_bt3.inc`, `wrappers60.inc`, que vuelven a ser
  iguales al repo), `HUDTRACE`/`ht_scan` (`gpu.cpp`, `TTT_HUD_TRACE`, `TTT_HUD_TEX`) y `HUDTRACE`/`ZFILL` (`gpu_gl.h`,
  `TTT_HUD_TRACE2`, `TTT_ZFILL`). Copia de antes de limpiar: `~/CLAUDE-PROYECTOS/game2/bak_ringdiag/`.
- Observación aparte: `asset_patches.py --check` no ve las entradas que `unify_assets` movió a `assets/Shared/` («target
  missing», 22 fallos y 84 «por aplicar»). Ya pasaba antes; no afecta al juego, pero el informe engaña.
- Termux:X11 sin la app abierta: `termux-x11 :0 &` basta para correr el juego y sacar capturas (`xshot`).

## Prueba del usuario en el teléfono (2026-11-20, APK 14:43)

- Partida larga: va bien hasta que la temperatura frena el teléfono (ralentización térmica, ya conocida).
- **El anillo de fijación se ve. El nombre del rival NO se ve.** En Termux salía la placa «CPU» con la barra pequeña; falta
  comparar con PPSSPP qué texto debería ir ahí (¿nombre del personaje?) y por qué no sale. Fallo del repo: preparar el
  arreglo como parche para PR (`android/upstream/`), sin enviarlo; el usuario decide.
- Mando: el usuario solo tiene un **mando genérico Bluetooth** (no oficial Xbox/PlayStation). Lo probará más tarde. Ojo con
  el mapeo: SDL_GameControllerGetType dará probablemente «desconocido»; puede necesitar entrada en la base de datos de
  mandos de SDL (`SDL_GameControllerAddMapping`) si no lo reconoce.

## Sesión 2026-11-20 (noche): segunda ronda de GPU con el registro de dos partidas (APK 19:26)

Registro del usuario (`run_android.log` 16:21, APK 16:08, dos combates: isla y Namek):
- Arranque: entradas revisadas en 3,4 s (antes 9,4 s). Los dos picos de 1,2-1,5 s en combate son la pausa (menú abierto).
- Combate: 9-11,4 M ciclos de GPU por cuadro. Primer combate con la GPU a 734 MHz → 60 fps (63-70 °C); el segundo a
  607/525/443 MHz → 44-56 fps (intercambio 20-40 %). CPU del juego sin problema.

Traza de un cuadro (trazador temporal, ya quitado) y A/B por cuadro (`abs.sh`, driver nativo, ajustes del teléfono):
- El **contorno propio del juego** son 3 dibujos a pantalla completa con paleta desde destinos de GL: pantalla (alfa como
  CLUT32, índice alfa & 0x7F) a 0x11580000 565; el mismo desplazado con ABSDIFF; y la máscara de vuelta (CLUT16, desp. 5,
  90 tiras, 6,3 Mpx) con mezcla multiplicativa. Todos con el programa completo: 11-13 % de GPU.
- **Sombras suaves**: un rectángulo de suelo enorme (uv −10..12) con 13 gathers por píxel; la silueta ocupa poco: 10-15 %.
- **Escalado final** (`window_sdl.inc`, Catmull-Rom 16 lecturas + nitidez 4, ~3,6 Mpx a 3120x1440): 14-17 %, sobre todo
  por calcular `cr()` 32 veces por píxel.
- Bloom suave: ~20 % tras lo anterior; atmósfera ~16 %.
- Perfil por zonas con `TTT_GPU_PROF=2` (glFinish por zona; tiempos inflados en mosaicos, áreas útiles). Nueva zona
  «sombras suaves» (`GQ_SHD`).

Hecho (cada uno medido por A/B en combate; % de ciclos de GPU por cuadro):
1. **Mapa de ocupación de la silueta** (`sh_occ_build`, `TTT_SHADOW_OCC=0` lo apaga): antes del dibujo de la sombra, una
   pasada R8 de 1 téxel por bloque de 8x8 marca dónde hay algún bit (16 gathers del canal en GLES, `texelFetch` fuera).
   El shader mira los bloques bajo todas las lecturas (4 gathers) y si están vacíos usa la entrada 0 de la paleta sin leer.
   Se rehace por cuadro o si algo dibujó en el destino (`occ_touch`). Solo con coordenadas en clamp. **−11 %**.
   Comprobado exacto: modo de prueba con consultas de oclusión, 5000 dibujos de sombra, 0 píxeles distintos. (La primera
   versión, bloques de 32x32 con 512 hilos de 1024 lecturas, costaba casi lo que ahorraba.)
2. **Programa ligero con paleta** (`GLR_FS_LITEC`, `TTT_LITE_CLUT=0` lo apaga): dibujos con `use==2`, sin sombra suave ni
   máscara de bits, con vértices planos (`glr_vtx_plain(..., false)`), ABSDIFF incluido. Uniforms copiados en `glr_state`
   y subidos al usarlo. **−9,6 %**. Prueba temporal: 3840 combinaciones aleatorias, 0 diferencias (nativo y Zink).
3. **Bloom en `GL_R11F_G11F_B10F`** (`TTT_BLOOM_FMT=16` = RGBA16F; las dos pirámides se pueden alternar en vivo):
   **−4/5 %**. Error de redondeo de 1-2/255 en brillos fuertes.
4. **Catmull-Rom con 9 lecturas bilineales** en el escalado final (pesos por eje una vez, los dos centrales juntos): **−15 %**.
   Prueba temporal contra el de 16 lecturas: diferencia máxima 2/255 (4 con nitidez 1, en ruido puro), media 0,04 en imagen
   suave. En Zink sin diferencia de coste (ventana pequeña). `window.cpp` (Win32) conserva el de 16.
- Probado y descartado: `glInvalidateFramebuffer` antes de las pasadas del bloom (0 %, el driver ya lo hace).
- Zink (A/B de tiempo por cuadro): mapa de sombras −4,75 ms, programa ligero −2 ms.
- Demo en el driver nativo tras todo: combate 3,7-5,9 M ciclos por cuadro (antes 6-9 en la misma demo).

## Sesión 2026-11-20 (tarde): optimización con el registro de la partida (APK 14:43)

Registro del usuario (`run_android.log` de las 14:48, x4, 60 fps, efectos, combate largo):
- Limitado por la GPU y la temperatura. Unos **11 M ciclos de GPU por cuadro** (9,3 ms a 1200 MHz), estables toda la
  partida. Con la GPU a 734 MHz (63-70 °C) va a 60; a ~75 s de combate el tope baja a 525 → 41-47 fps (intercambio 30-50 %),
  luego 443. Para 60 a 525 MHz hacen falta ≤8,7 M ciclos (−22 %); a 443, ≤7,4 M (−33 %). CPU del juego ~10 ms por cuadro.
- «vaciados por cuadro … motivos: destino 4» NO son lecturas del destino: `PC_VDEST` también cuenta los vaciados de la cola
  alrededor de las capas BT3 del mapa (`scroll_draw`, `obj_draw`, agua). El nombre del contador engaña.
- Arranque: 9,4 s revisando entradas, 8 s en listados de carpeta (`/sdcard` es FUSE: cada `stat` va al demonio de medios).

Traza de un cuadro de combate (driver nativo, demo; trazador temporal ya quitado): 133 dibujos, 23 cambios de framebuffer,
8 copias. Orden: escena en 0x10880000 → efecto propio del juego (pantalla leída como CLUT32 a 0x11580000 565, segundo dibujo
con mezcla ABSDIFF = copia de pantalla completa por `glr_copy_box`, vuelta a la pantalla como CLUT16 con suma) → siluetas de
sombra en 0x11580000 ancho 256 (6 dibujos con máscara de bits, cada uno con su copia 248x248) → efectos → atmósfera (blit de
profundidad + copia de pantalla + pasadas pequeñas + pase principal) → bloom (pirámide de 6 niveles) → HUD.
Los cortes de pasada cuestan ~0,06 ms en este driver (ya medido con `bench/rpb.c`): con ~10 por cuadro, poco.

A/B por cuadro de ciclos de GPU (demo, ajustes del teléfono, driver nativo; `abs.sh` del scratchpad, se pierde):
atmósfera −16 %, sombras suaves −11/−15 %, bloom −7/−15 %, desenfoque 0, contorno no se puede alternar en vivo.
Dentro de la atmósfera (después de los cambios): pase principal ~6,5 %, pasadas pequeñas ~1 %, blit de profundidad ≤1 %,
niebla 1-2 %, nivel 2 frente a 1 ~1 %. Ruido de la medida: ±2 %.

Hecho:
1. **Variantes del shader de atmósfera** (`atm_src`, `at_variant`): `ATM_FS` lleva `#if AT_WAT/AT_RAIN/AT_PAN/AT_HAZE/
   AT_SPK/AT_FLARE` alrededor de agua, lluvia, desenfoque de giro, calima, llamas y destello; cada cuadro usa la variante con
   solo lo que puede activarse (bits conservadores), compiladas al primer uso y guardadas (`at_vars`; las que fallan van a
   `at_bad` y usan el completo). `TTT_ATM_SPEC=0` = shader completo (se puede alternar en vivo con `TTT_AB`).
2. **Sin copia de pantalla (bit 64, `AT_FBF`)**: sin agua/lluvia/giro/calima el pase principal solo lee su propio píxel, así
   que en GLES con `GL_EXT_shader_framebuffer_fetch` (`gl_fbfetch()`, `TTT_FBFETCH=0` lo apaga) declara `inout vec4 o` y las
   pasadas pequeñas leen `d->tex` directamente. En combate ~70 % de los cuadros la usan (el resto lleva desenfoque de giro).
   `gl_es_source` sube las líneas `#extension` del shader por delante de las precisiones. Zink no tiene la extensión.
   Medido: −3,3 % (solo variantes) y **−4,1 %** con la lectura directa. Comprobado: capturas X11 (Zink, variantes 00/04) y
   volcados del driver nativo alternando completo/variante en cuadros seguidos (diferencias del mismo orden que el movimiento).
   Se compilan por adelantado la completa, la 40 (o 00 sin la extensión) y la 04.
3. **Arranque** (`disc.h`): fuera de Windows `list_dir_raw` usa `readdir` + un `fstatat` por entrada (antes `file_size` y
   `last_write_time` hacían dos `stat` por ruta completa; mismos valores, comprobado en las 177 201 entradas de assets/).
   `ls_prefetch` puede recorrer subcarpetas (cola con hilos) y en Linux/Android lista todo `Packfile` y `Shared` por adelantado
   en 6 hilos (`TTT_LS_TREE=0` = solo lo que tocan los mods, como antes). Medido con los datos de `/sdcard` desde Termux:
   revisión de entradas 7,6 s → 1,7 s (en frío 5,8 s; el método viejo en frío ~17 s en la microprueba).

Descartado / sin hacer:
- **Vulkan**: no ataca el límite (GPU y temperatura, no el driver); la ventaja de Vulkan en mosaicos (controlar las pasadas)
  se consigue en GLES (framebuffer fetch, `glInvalidateFramebuffer`); reescribir el renderer serían meses. Zink→Turnip (GL
  sobre Vulkan) ya fue peor que el GLES nativo.
- Framebuffer fetch para la máscara de bits de las siluetas y el ABSDIFF del efecto del juego: ahorraría las 7 copias de
  destino (~0,5 ms) pero exige un segundo programa principal (dual source y fetch no van juntos) con todos sus uniforms.
- Bloom: pirámide en `GL_R11F_G11F_B10F` en vez de RGBA16F (mitad de ancho de banda), o empezar a 1/4: sin medir.
- Pase principal de atmósfera a media resolución: cambiaría el aspecto, decisión del usuario.
- APK 16:08 copiada a `/sdcard/TTTRecomp/TTTRecomp.apk`, sin probar en el teléfono.

