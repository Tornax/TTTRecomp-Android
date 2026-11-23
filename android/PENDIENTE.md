# Pendiente (lista para retomar)

Actualizado: 2026-11-23. Rama `android-port`: commit local 39cf925 + merge de upstream 00d908b (sin push). Detalle de cada tema en `PLAN_HILO_GE.md`, `NOTAS.md` y
`ROADMAP_ANDROID.md`. Orden sugerido de arriba abajo.

## 1. Seguir probando en el teléfono (APK 14:57, 2026-11-23: merge con upstream)

APK 14:57 = la 13:21 + upstream 732dd81 (selección BT3, fase de mapa BT3, personajes con clave, creador de mods...).
- [ ] Partida normal y un combate: que nada se haya roto con el merge.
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

- [ ] Teletransporte con triángulo tras un golpe fuerte que salía en mala dirección: se arregló la FMA de la VFPU. Falta que
      el usuario lo repita (y, si sigue, compararlo con PPSSPP).
- [ ] Nombre del rival sobre su barra pequeña: arreglado, falta verlo en el teléfono (con upstream llega su propio arreglo).
- [ ] Volver de segundo plano con el juego vivo (registro `ciclo:`): en el último registro el sistema cerró la app.
- [ ] Mando Bluetooth genérico del usuario (`gamecontrollerdb.txt`, `input: mapeo supuesto`).
- [ ] Asignar teclas/botones desde el menú táctil (hoy se edita `controls.cfg`).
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
