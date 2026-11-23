# Plan: hilo GE (rendimiento de CPU) — para retomar tras /clear

Estado (2026-11-23): **fase del hilo GE cerrada.** B5 probada en el teléfono (APK 13:00, `run_android.1300.log`: ~5,5 min,
mediana 60 fps, presentación ~1 ms tras SetFrameBuf). Limpieza hecha: quitados `TTT_GLPROF` y `TTT_SHOT_AT`; se quedan como
opciones de depuración `TTT_GLGUARD=1` (avisa de llamadas GL fuera del hilo GL) y `TTT_ALL_MAPS=1` (todos los mapas, para
probar la aldea Namek en Termux). APK 13:21 en `/sdcard`. Fase 3 (framebuffer fetch) probada el 2026-11-23 y **descartada**: empeora la GPU en el
Adreno 830 (ver «Fase 3» abajo); guardada como `android/experimentos/fbf_mask_absdiff.patch`. Antes (2026-11-22): **fase 2 B1-B3 hecha, `TTT_GE_SPLIT=1` por defecto, APK 22:22 probada en el teléfono (B4): ~22 min a 60 fps, hilo GE 9,4 → 5,6 ms/cuadro; brillo de la Aldea Namek arreglado (luz del ki del mapa, no el hilo GE; confirmado en el teléfono el 2026-11-23).** Antes (2026-11-21, 17 h): **fase 1 hecha y probada en el teléfono (APK 13:56). Fase 1b (recortes dentro del hilo GE) hecha,
APK 15:07 en `/sdcard`, sin probar en el teléfono. El usuario eligió hacer ya la fase 2: diseño en «Fase 2: diseño
detallado» (abajo); progreso en «Fase 2: pasos».** Diagnósticos de la fase 1 quitados (`TTT_GE_DARK`, `TTT_GE_SYNC`, «lote atascado»). `TTT_GLPROF` (tiempo por función GL en el hilo GE) se usó durante la fase 2 y se quitó el 2026-11-23; si hace falta
rehacerlo, la idea era envolver cada función de la lista X de gl.h con una plantilla como la de `TTT_GLGUARD`.
Pendiente menor: sombras que pierden intensidad un instante (sin confirmar).

### Fase 1b (hecha, 2026-11-21 tarde)
Perfil por muestreo del hilo GE (driver nativo, combate de la demo; perfilador propio guardado en `android/tools_prof/`:
`clang -O2 -shared -fPIC sampler.c -o sampler.so -lpthread`, correr con `LD_PRELOAD=…/sampler.so PROF_OUT=x.bin PROF_DELAY=75
PROF_US=1000`, informe `python3 report.py x.bin generated/src/tttrecomp 40 [patrones [N inclusivo]]` **sin recompilar entre
medio** (las direcciones cambian)):
el driver gastaba mucho en `memmove` + `mmap/munmap/calloc` + `ioctl`, y `gt_loop` giraba con `steady_clock::now`.
1. **Anillo de vértices persistente** (gpu_gl.h, `vr_init`/`vr_put`/`vr_frame_end`, junto a `glr_layout`): `gv_vtx` (~2 MB por
   cuadro, 3 vaciados) ya no va con `glBufferData` (cada llamada reservaba y llenaba páginas nuevas: 0,64-1,7 ms por cuadro)
   sino con `memcpy` a un búfer de 16 MB (`TTT_VRING_MB`) con `GL_EXT_buffer_storage` (mapeo persistente y coherente).
   4 segmentos; nunca se parte una subida entre dos; antes de volver a un segmento se espera la valla del cuadro que lo
   escribió por última vez. Las vallas van al final del cuadro (`glr_present`, tras la suya): en Adreno la primera valla del
   cuadro paga el envío de todo, y una a mitad de cuadro partiría la pasada. `glr_layout(base)` reapunta los atributos de
   `gv_vao` al desplazamiento (solo si cambió). Sin la extensión, o con `TTT_VRING=0`, `glBufferData` como antes; en Windows
   apagado (sin probar allí). Zink y el driver nativo tienen la extensión.
   Medido: subida 0,64-1,7 → 0,20-0,29 ms; **A/B por cuadro (`TTT_AB=TTT_VRING=0 TTT_AB_S=f`) hilo GE −1,0/−1,5 ms por cuadro
   en combate (−13/−17 %)**; esperas en el anillo: 0. `ioctl` del hilo GE 4,5 % → 0,65 % de las muestras.
2. **Paletas GL** (`glr_palette`): grupo de 16 texturas reservadas una vez y rellenadas con `glTexSubImage2D`, la misma paleta
   se reutiliza por su hash. Antes se re-especificaba una sola textura (~3 por cuadro, `glTexImage2D` 0,26 ms por cuadro).
   Además es más correcto: dos paletas distintas en el mismo vaciado ya no comparten textura.
3. **Giro de `gt_loop`**: 200 → 50 µs y con `perf_clock` (CNTVCT) en vez de `steady_clock::now` (6 % de las muestras
   «ocupadas» del hilo GE eran ese giro: CPU quemada sin trabajo).
- Capturas en Termux:X11 (Zink) con el anillo encendido y apagado: iguales (modelos, efectos, HUD, sombras, contornos).
- Con la GPU a 342-525 MHz el driver espera a la GPU dentro de las llamadas de dibujo, así que el total GL del hilo GE
  (~2,7-3 ms por cuadro, «glprof») no baja tanto como los ahorros sueltos: parte se convierte en espera. Para medir CPU,
  A/B por cuadro.
- **Para la prueba del teléfono (APK 15:07):** línea `gl: anillo de vertices de 16 MB mapeado de forma persistente`, fps,
  «hilo GE ocupado» y «espera GE» en `perf N:` frente a `run_android.1356.log`; parpadeos o geometría rota = anillo
  (probar `TTT_VRING=0` en el `graphics.cfg` del teléfono).

### Fase 2: datos para decidir (perfil tras la fase 1b)
`glprof` (GL en el hilo GE, por cuadro): ~2,7-3,2 ms. glDrawArrays ~0,5-1 ms (25-40 llamadas; picos en `fx_run` y
`glr_state` = espera a la GPU o compilación de variantes), glFenceSync ~0,45-0,7 (el envío del cuadro), glDrawElements
~0,3-0,5 (90-290), glCopyTexSubImage2D ~0,1-0,25, glBufferData ~0,13 (lotes `glr_vtx` 8-22 e índices), glUniform1i 0,07-0,11
(¡~1400 llamadas por cuadro!).
Reparto inclusivo de las muestras ocupadas del hilo GE: `glr_flush_queue` + presentar ≈ 40-45 %, lectura de listas
(`primitive_one`, `gv_prim`, `prepare_tex_state`…) ≈ 30-35 %, `gv_defer_run` 10 % (de eso ~8 % `sched_yield` esperando a los
hilos de vértices), asignaciones del driver (scudo) ~8 %.
Conclusión: partir en lectura + GL sigue teniendo sentido (la parte GL saldría del camino de `DrawSync`: el juego solo
esperaría la lectura, ~1/3 del hilo GE), pero es el cambio más arriesgado de todo el port (ver «Riesgo» abajo) y no reduce
la CPU total (no ayuda al calor, solo a los fps en CPU lentas). Alternativas más baratas que aún quedan dentro del hilo GE:
índices y lotes `glr_vtx` al anillo (~0,15 ms y menos asignaciones del driver), caché de uniforms (1400 `glUniform1i`),
que `gv_defer_run` no gire con `sched_yield`, `ol_fit_gv` (2,4 % propio).

### Resultado de la fase 1 (Termux, driver nativo, demo de combate, CPU grande limitada a ~1 GHz por calor)
Media de 12 periodos de combate: hilo del juego ocupado **12,67 → 9,20 ms por cuadro (−27 %)**: trabajo propio 4,9 ms +
espera al GE 4,3 ms. Hilo GE ~9 ms (ahora es el que limita: la fase 2 ataca justo eso). Capturas en Termux:X11 (Zink) con
`TTT_GE_THREAD=0/1`: sin diferencias visibles (HUD, nombre, anillo, sombras, polvo, atmósfera).
Teléfono (APK 13:56): 60 fps, sin atascos. Pendiente: estrés (split screen, HUD BT3, cambio de mapa, menús, segundo plano).
Nota: nada de `thread_local` en perf.h/ge_thread.h (los .o de Termux sin -fPIC no enlazan en libmain.so con TLS): se compara
`pthread_self()`.

### Fase 1 hecha (resumen de lo que hay en el código)
- `runtime/gpu/ge_thread.h`: cola de cierres en orden (`gt_post`, `gt_do`, `gt_wait_idle`, `gt_on`), giro 200 µs y condvar.
- `ge.cpp`: `psp_ge_list/stall` encolan; `psp_ge_finish` encola y espera; `psp_ge_present(dir, w, fmt, captura, ventana)`
  (SetFrameBuf, con o sin ventana) encola `to_window`/`capture`/`frame` y espera; `psp_ge_offload(std::function)` para gpu.cpp;
  `psp_ge_idle()`. split_range/split_skip/hud_node/icon_range encolados.
- Instantánea `ge_snap()` (en cada lista/stall/sync/present, solo si cambió): los hooks escriben `psp_cam_m_g`, `psp_wat_cam_g`,
  `psp_fx_ev_g`, `psp_fig_mdl_g`, `psp_charge_dark_g`, `psp_spark_n_g`, `psp_spark_g` (wrappers60.inc, rumble.inc); el render lee
  los nombres sin `_g`. RAM del juego en `psp_ge_ram` (cámara [0x08A7E25C]+0x40, sol [0x08A7E278]+0xDF280, byte 0x08B4E688).
  La explosión del planeta (burst.h) sigue leyendo la RAM en vivo.
- gpu.cpp: blackout/battle_frame/split_views/split_crop encolados; `prims_last` atómica; `split_alt_ok` sin `glr_enabled()`.
- disc.h: `tex_reg_push` (el vector solo crece con el GE parado: el render lo lee) y `psp_ge_idle()` en `disc_map_check`.
- perf.h: zonas propias del hilo GE (`perf_ge_cycles`, `perf_on_ge`), zona nueva `PZ_GEW` «espera GE», línea «hilo GE» en `perf N:`.
- Sin proteger (riesgo aceptado, pueden ir un cuadro por detrás): `psp_local_view_player`, `psp_local_pause_view`,
  `psp_sel3d_open`, callbacks `psp_tex_*`/`psp_room_cut`, `psp_present_nvb`.

Contexto general en `android/NOTAS.md`.

## Fase 2: diseño detallado (2026-11-21)

Medida clave (`TTT_GLPROF=1`, línea «fuera del vaciado»): en combate el lado de lectura hace **0-0,3 llamadas GL por cuadro
fuera de `glr_flush_queue`/presentar** (solo crear texturas nuevas). El problema no son las llamadas, es el estado compartido.

Hilos:
- **Lectura** (el hilo GE de la fase 1, `gt_*`): `ge_advance`, prims, vértices, texturas, paletas (todo lo que lee RAM PSP).
  **Nunca llama a GL** en modo partido (tampoco `glr_enabled()` → `gl_here()`: hay que saltárselo en este hilo).
  `DrawSync`/`ListSync` solo esperan a este hilo (lo único que el juego necesita: que el GE dejó de leer sus listas,
  vértices y texturas).
- **GL** (nuevo, dueño del único contexto del juego; debe ser el primero en tocar GL, porque VAO y FBO no se comparten
  entre contextos): cola de cierres en orden (segunda instancia de la maquinaria de ge_thread.h). Ejecuta paquetes de
  vaciado (`glr_flush_queue`), la presentación (`glr_present`, `glr_blank`, gemelos), subidas/borrados de texturas, paletas
  y los encargos síncronos.
- Interruptor `TTT_GE_SPLIT=0` = fase 1 tal cual (y por defecto apagado hasta probarlo en el teléfono).

Paquete de vaciado (lo arma `psp_gpu_flush_by` en el hilo de lectura; intercambio de vectores = O(1)):
- Vectores: `queue`, `states`, `gv_vtx`, `gv_idx`, `gv_x`, `gv_agv` (+ lo que haga falta de `st_copy`, `at_vc/at_vp/at_nvc/
  at_nvp` de `atm_note`, `wsr_q`, `tpal_rows` si `tpal_dirty`).
- Escalares que escribe la lectura y lee el vaciado (análisis estático, lista completa en la sesión del 21): `psp_cam_m`,
  `rn_enh/rn_flash/rn_fno/rn_wind`, `sm_on`, `split2_frame`, `wat_scol`, `wsr_f`, `cap_dir/cap_map/cap_on`,
  `cap_fresh/cap_main/cap_zdone` (los escriben los dos), `kk_d/kk_rec/kk_ok/bk_d/bk_ok`, `tj_*` (subidas asíncronas),
  `wse_ev`, más la instantánea de los hooks (`ge_snap`: `psp_cam_m`, `psp_fx_ev`, `psp_wat_cam`, `psp_fig_mdl`,
  `psp_charge_dark`, `psp_spark*`, `psp_ge_ram`).
- Mecanismo: el lado GL lee **nombres propios** (renombrar dentro de las funciones solo-GL: `queue` → `fq_queue`, etc.); al
  ejecutar un paquete se intercambian dentro. En modo no partido se ejecuta en el acto (mismo código, se verifica antes de
  meter el hilo).
- Al revés (el vaciado escribe, la lectura lee): `glr_dest_n`/`glr_dest` (pasa a ser de la lectura, ver abajo),
  `gv_tn/gv_tn_cap` (tamaño del búfer de normales), `rn_drawn`, `wat_enh/wat_enh_ok` (los lee `ptcl_build`),
  `glr_current`/`glr_prog` (solo en operaciones raras → síncronas). Revisar uno a uno.

Destinos (`glr_find`, `glr_target_tex`): el registro (dir, ancho, fmt, w, h, nombre de textura) lo escribe la lectura al
armar el paquete, recorriendo los trabajos en orden (mismo orden en que hoy los crea `glr_find` en el vaciado), con
**nombres GL reservados por adelantado** (un grupo de `glGenTextures` que rellena el hilo GL con un encargo síncrono cuando
quedan pocos). `e.gltex` sigue siendo un nombre GL real. El hilo GL crea los objetos (almacenamiento, FBO, profundidad,
MSAA) la primera vez que usa el destino (`fbo == 0`) y sus bucles sobre `glr_dest` saltan los que aún no tienen FBO.
`glr_dest_n` se publica con release después de rellenar la entrada.

Caché de texturas (`chain_of` → `glr_upload_chain`/`glr_upload_async`, `cache_drop` → `glr_tex_free`, `glr_tex_apply`): la
lectura asigna el nombre (del grupo) y encarga la subida con **copia** de los píxeles (en combate ~3 subidas pequeñas por
cuadro); los borrados se encargan en orden. Paletas GL (`glr_palette`): la lectura elige ranura y encarga la subida (1 KB).

Encargos síncronos (la lectura espera; el hilo GL vacía todo lo anterior y lo ejecuta; mientras, puede leer estado de la
lectura porque está parada): `glr_alpha_keep`, `glr_cap_read`, `glr_m3d_copy/paste`, `glr_view_copy` (`alt_paste/alt_save`),
`glr_bars_back` (`kk_begin`, `bk_grab`), `glr_peek`, capturas, `psp_gpu_kinds`, rellenar el grupo de nombres.

Presentación: el juego espera a que la lectura termine su parte de `SetFrameBuf`; la lectura encarga al hilo GL
`glr_present` + `psp_window_texture` (como mucho un cuadro en vuelo en el hilo GL). `toon_frame`, `sm_frame_end` y demás
estado por cuadro: decidir de qué lado va cada uno (`toon_fno` lo lee la lectura).

Contrapresión: como mucho N paquetes (o M bytes) pendientes en el hilo GL; si no, la lectura espera.

Riesgo de estado compartido que el análisis no ve (campos de estructuras, punteros, lambdas): modo de prueba
`TTT_GE_SPLIT=2` = hilo GL pero la lectura espera cada paquete (mismo orden de memoria que la fase 1, distinto hilo);
después asíncrono. Comparar capturas en los mismos cuadros.

## Fase 2: pasos
- [x] A1. Registro de destinos en la lectura + grupo de nombres (sin hilo todavía, comprobar igual).
- [x] A2. Paquete de vaciado + nombres propios del lado GL (sin hilo; comprobar igual).
- [x] A3. Caché de texturas, paletas y borrados como encargos (sin hilo).
- [x] B1. Hilo GL + cola (`gpu/workq.h`, compartida con el hilo GE; `glq` en gpu_gl.h, `gl_post`/`gl_sync`/`gl_hop`);
  `TTT_GE_SPLIT=2` funciona en Zink sin llamadas GL desde la lectura (`TTT_GLGUARD=1` no avisa). Fin de cuadro
  (`glr_blank`, `toon_frame`, gemelos, `glr_present`, `sm_frame_end`) en encargos síncronos. perf.h: línea «hilo GL» y
  `perf_mark` ignora hilos no registrados (arreglaba ciclos por cuadro imposibles).
  **ABIERTO: parches oscuros en el suelo** (parece el rectángulo de la sombra suave con la entrada 0 de la paleta oscura)
  que aparecen también en modo 0 desde A3 (no en a1/a2/von). Sospecha: `glr_palette`/encargos de A3. La demo NO es
  determinista (dos ejecuciones dan capturas distintas): comparar con `TTT_AB` por cuadro o dentro de una ejecución.
  Volcado temporal `TTT_SHOT_AT=n,n` (gpu.cpp, en el cierre de presentación) guarda `shot_NNNNN.png`.
  **CERRADO (2026-11-22): no era un fallo.** Son las sombras propias de los luchadores (silueta 64x64 del destino
  0x04158000 4444 proyectada según la luz), duras porque la config de pruebas de Termux tiene `TTT_SOFT_SHADOWS=0`; con
  sombras suaves (la del teléfono) salen difuminadas. Comprobado: paleta correcta en todos los dibujos (0 discrepancias con
  una verificación temporal de hash), silueta correcta en el volcado del destino, y también salen en `von.png` (antes de la
  fase 2). Un luchador tumbado da una sombra casi rectangular.
- [x] B2. Ya estaba: encargos síncronos (`glr_alpha_keep`, `glr_view_copy`, `glr_m3d_*`, `glr_bars_back`, `glr_cap_read`,
  `glr_read`, `glr_peek`, `glr_blank`, `glr_twin_tex`, `glr_present`), `glr_enabled` sin contexto en la lectura.
- [x] B3 (2026-11-22). Modo 1 = asíncrono (la entrega no espera); la presentación sigue síncrona (`SetFrameBuf` espera al hilo
  GL), así que solo se solapan la lectura y el GL dentro de un cuadro, y `DrawSync` espera solo a la lectura. Estado compartido
  (análisis `xref.py`/`split.py` con raíz `glr_run_pkt`) copiado en cada paquete: `PkSnap` (cámaras de escena `at_*` para
  `atm_pick` vía `at_cams`, `psp_cam_m`, captura `cap_on/cap_map/cap_dir` + evento `cap_new` en vez de `cap_fresh/cap_zdone`,
  que pasan a ser solo del lado GL `gl_cap_fresh/gl_cap_zdone`, lluvia `rn_*`, ondas `wsr_*`) y filas TPAL (`tpal_rows`, se
  copian si cambiaron: antes el lado GL las leía mientras la lectura hacía push_back). El lado GL lee `gsn` (copia del último
  paquete). Lo demás ya salta al hilo GL, se escribe al cargar/fin de cuadro, o tolera ±2 cuadros (`rn_drawn`, `wat_enh_ok`).
  Medida (driver nativo, demo de combate, 60 fps): espera GE del juego 1,6-3,8 ms (modo 0) -> 0,7-1,0 ms (modo 1); «sin
  espera» 121-156 -> 155-181 fps equivalentes. 150 s sin fallos; capturas de personajes (`TTT_GEN_RENDERS=1`), HUD BT3 y
  barras detrás bien; `TTT_GLGUARD=1` sin avisos. **`TTT_GE_SPLIT=1` por defecto** (0 = fase 1). Contrapresión: no hace falta
  mientras la presentación sea síncrona (como mucho un cuadro de paquetes en cola).
- [x] B4. Resultado (registro 22:48, guardado como `run_android.log`): 264 tramos de 5 s, mediana 60,01 fps; hilo GE ocupado
  mediana 5,55 ms (antes 9,38), hilo GL 4,44 ms; «sin espera» mediana 171 fps equivalentes (antes 95). Sin avisos de GLGUARD.
  **Fallo visto por el usuario:** en la Aldea Namek (`05_map_namek_village`, Batalla 100) «un brillo extraño en el suelo, no
  en el cielo». No reproducible en Termux (la aldea no está en Batalla libre de esta partida; Namek tierra se ve bien con la config
  de Termux). **Causa (2026-11-22), no es el hilo GE** (ya pasaba con la APK 15:07): la «luz del ki en el mapa» (`map_light_frame`,
  se activa con el bloom). En la aldea una pieza translúcida clara del mapa a ~7000 unidades (verde, 0.31 1.00 0.51) pasaba como
  efecto y, con radio 0,9·distancia, teñía todo el mapa. `vcl_add` ya descarta lo lejano (2·`fz_prev`+20), pero `fz_cur` (la
  profundidad de los luchadores) solo se calculaba con cel (`TTT_CEL>0`): con cel apagado (por defecto) el filtro no actuaba.
  Arreglo: `ol_fit_cpu`/`ol_fit_gv` también lo calculan, y sin luchadores dibujados el límite es 1500. Probado en Termux con
  `TTT_ALL_MAPS=1` (opción de depuración en `stages.inc`): cielo verde y agua azul; los ki siguen iluminando (fuentes 27-200).
  **Confirmado en el teléfono por el usuario (2026-11-23): la aldea ya se ve bien.** El bloom no era (fuerza 0 y seguía igual). Parche aparte para PR: `android/upstream/map_light_far_fix.patch` (contra origin/main).
  Plan original: APK 22:22 en `/sdcard` (modo 1 por defecto). Pedir registro; comparar con `run_android.prev_2222.log`
  (APK 15:07, fase 1b: 60 fps estables ~7,5 min, hilo GE ~9 ms/cuadro). Estrés: split screen, mapas, segundo plano.
  Limpieza (2026-11-23): quitados `TTT_GLPROF` y `TTT_SHOT_AT`; `TTT_GLGUARD` se queda como opción de depuración.
  Visto una vez (no se repite): con `TTT_GEN_RENDERS=1`, en la primera entrada a la selección el render grande mostraba otro
  personaje (el que se estaba capturando) unos segundos.
- [x] B5 (2026-11-23): presentación asíncrona, `TTT_GL_ASYNC=1` por defecto (0 = como B3; se lee cada cuadro, vale para
  `TTT_AB` o el menú). Solo con `TTT_GE_SPLIT=1` y la ventana SDL (`psp_window_async_ok`; Win32 no). Qué cambió:
  - `psp_gpu_to_window` (gpu.cpp): el fin de cuadro del lado GL (`glr_blank`, `toon_frame`) y la presentación
    (`glr_twin_tex`, `glr_present`, `sm_frame_end`) van con `gl_post`; `SetFrameBuf` ya no espera al hilo GL. Contrapresión:
    como mucho una presentación en vuelo (`gpa_wait`/`gpa_mark`). Sin destino registrado en la lectura (`dest_known`) se
    usa el camino de lienzo de CPU, como antes cuando `glr_present` devolvía false.
  - Estado de fin de cuadro separado por lados (análisis `tools_prof/xref.py` + un `b5.py` con raíces `toon_frame`,
    `sm_frame_end`, `glr_present`...): contador propio de la lectura `dec_fno` (antes leía `toon_fno` del GL en `atm_note`,
    `list_trace`, `ptcl_build`); `sm_frame_end` partido en `sm_frame_dec` (lectura: `sm_fno`, `sm_on`, `sm_rec`) y
    `sm_frame_end(SmEndD)` (GL: `sm_mv`, `gl_sm_on`, que es lo que leen el vaciado y `glr_present`).
  - Ventana (window_sdl.inc): buzón `mb_*` para la textura entregada (`psp_window_texture`/`_mid` entre
    `psp_window_present_begin` y `_end`); una pintura y una presentación nunca se solapan, y el hilo GL hace `glWaitSync`
    con la valla de la última pintura (`mb_used`) antes de reescribir texturas de presentación (FXAA, suave, pb). El hilo
    GL llama a `psp_window_frame_ready_lag` (`cuadro_nuevo`/`n_fps` atómicos); hle.inc solo lo hace si el cuadro no fue
    asíncrono (`psp_gpu_present_async`).
  - Las esperas del juego (subsystems.inc: `wait_tail`, `vblank_rate*`, retraso de lectura) duermen con
    `psp_window_sleep_wake` (despierta al publicarse un cuadro) y ceden con `frame_step` para que el gancho lo pinte ya.
    Sin esto, el cuadro esperaba al final de la espera de vblank y el modo suave pintaba 0-4 intermedias/s.
  - `pintar_gl` ya no llama a `psp_ge_idle()` con hilo GL (`psp_gpu_gl_thread`): con la presentación asíncrona hacía
    esperar al juego dentro del gancho mientras el GE leía el cuadro siguiente («planif» 0,5 → 4 ms). El motivo original
    (fase 1: el hilo GE dibujaba con GL) no existe con el hilo GL.
  - Línea nueva en el registro cada 600 cuadros: `presentacion: listo X ms tras SetFrameBuf, pintado Y ms despues`.
  Medidas (driver nativo, demo, 60 fps, ejecuciones alternas): espera GE del juego 0,7-0,9 → 0,1-0,24 ms/cuadro; «planif»
  0,55 → ~1,0 ms; «sin espera» en combate 164-188 → 191-206 fps equivalentes (~+12 %); latencia SetFrameBuf→pintado
  0,7-1,25 → 1,15-1,8 ms. El A/B por cuadro (`TTT_AB_S=f`) no vale para esto (la presentación diferida mezcla los
  intervalos). Modo suave (Isla, `TTT_SMOOTH=1 TTT_BATTLE_FPS=30`, Zink): 30-31 intermedias/s con 5-8 ms de retraso
  (síncrono: 15-22 con 13-28 ms). 150 s sin avisos de `TTT_GLGUARD`; selección con renders, combate con efectos del
  teléfono y los modos `TTT_GE_SPLIT=0/2` y `TTT_GE_THREAD=0` bien. **Probada en el teléfono (APK 13:00, 2026-11-23):
  ~5,5 min de combate, mediana 60 fps (mínimo 56,3), presentación lista ~0,76 ms tras SetFrameBuf y pintada ~0,4 ms después,
  hilos GE y GL al 25 % cada uno. Registro en `/sdcard/TTTRecomp/run_android.1300.log`. El usuario jugó poco: seguir atento.**

## Por qué

APK 03:14: 60 fps en combate (x4/60/efectos), pero con calor se pierden y en un móvil viejo no se llegaría.
Registro del teléfono (perf 20): el hilo del juego gasta ~11 ms de 16,7 (generado 2,55 + hle 0,43 + **ge 3,02 +
raster 4,02** + presenta 0,44 + planif 0,35). La GPU va al 79 % a 525 MHz. Con calor los núcleos grandes bajan a
~1,7 GHz, los 11 ms pasan a ~16 y el juego cae a 30.

Todo el GE corre dentro de las llamadas HLE del juego, en su mismo hilo: `runtime/gpu/ge.cpp`
(`psp_ge_list`/`psp_ge_stall`/`psp_ge_finish` → `ge_advance` → `psp_gpu_cmd`) → `psp_gpu_flush_by` (gpu.cpp) →
`glr_flush_queue` (gpu_gl.h, zona «raster» = las llamadas GL).

El usuario descartó las ideas «baratas» (superficie a 2340x1080, 60 Hz, ADPF, FP16, PGO) y eligió las de más trabajo.

## Fase 0: medida (HECHA)

Traza temporal `TTT_GE_TRACE=1` (en `ge.cpp`: `psp_ge_trace`, `GeTraceT`; en `hle.inc`, alrededor de
`psp_gpu_to_window` en `sceDisplaySetFrameBuf`). **Quitarla al terminar.** El binario de Termux la lleva.
Por cada cuadro imprime una línea «getrace: cuadro …» y cada 300 cuadros un resumen con simulación de las fases.
La cifra «juego» del resumen está mal (el primer intervalo cuenta desde el arranque); las demás valen.

Resultado (demo de combate, `graphics.cfg` del teléfono, driver nativo):
- Por cuadro: `EnQueue` → **primer `UpdateStallAddr` con TODO el trabajo GE de golpe (4,4-8 ms)** → 2,3-3,7 ms de
  lógica del juego → `DrawSync` (ya sin trabajo) → `SetFrameBuf` (presentación 0,3-0,7 ms).
  Llamadas por cuadro: 1 lista, 2 stall, 1 sync.
- Secuencial (hoy) ~10-11 ms por cuadro. **Fase 1 simulada: −2,9 ms (−27 %)**: la lógica se solapa con el GE, y
  el límite pasa a ser el hilo GE (~7-8 ms). **Fase 2 vieja simulada: solo −0,15 ms más** (el `DrawSync` de cada
  cuadro espera al GE igualmente).

Script de prueba (scratchpad, se pierde): `bench.sh secs tag [ENV...]` = copia el `graphics.cfg` del teléfono
(`/sdcard/TTTRecomp/generated/src/graphics.cfg`) a `generated/src`, corre
`env DISPLAY=:0 SDL_AUDIODRIVER=dummy TTT_NATIVE_EGL=1 TTT_NATIVE_EGL_SIZE=3120x1440 ENV… timeout secs ./tttrecomp ../../game/EBOOT.OLD --window`
y restaura el de Termux (guardar una copia de `generated/src/graphics.cfg` antes). Con 100 s la demo llega al combate.

## Fase 1: hilo GE (SIGUIENTE)

Cola de un productor (el hilo de fibras: ahí corren todas las llamadas HLE) y un consumidor (hilo GE nuevo). El
hilo GE es dueño del contexto GL del juego y de todo el estado de `gpu.cpp`/`gpu_gl.h`.

- **Archivo nuevo `runtime/gpu/ge_thread.h`** (incluido en `ge.cpp`): anillo de mensajes con mutex + condvar,
  giro corto y después a dormir (como `gv_aworker` en gpu.cpp). Mensajes: `LIST(start, stop)`, `STALL(stop)`,
  `FINISH`, `PRESENT(dir, w, fmt)`, `FRAME(dir, w, fmt)` (sin ventana), `CALL` (función + datos copiados) y `SNAP`.
  Más `ge_wait_idle()` (espera a que el hilo GE vacíe la cola).
- **`ge.cpp`:** la parte pública encola; `ge_advance` corre en el hilo GE. `psp_ge_split_range`,
  `psp_ge_split_skip`, `psp_ge_hud_node` y `psp_ge_icon_range` se encolan en orden con las listas (dependen del
  contador `lists`): así se reproduce exactamente lo que hace hoy la versión síncrona.
- **`hle.inc`:** `sceGeListEnQueue`/`UpdateStallAddr` encolan y vuelven. `sceGeDrawSync`/`sceGeListSync` =
  `FINISH` + `ge_wait_idle()`. `sceDisplaySetFrameBuf` encola `PRESENT` y espera a que termine. Después sigue igual
  que hoy: `psp_window_frame_ready`, `perf_frame`, `psp_yield`.
- **Contexto GL:** el hilo GE llama a `gl_here()` (`gl.h`: ya reparte contextos compartidos sin superficie a hilos
  nuevos). El cuadro pasa a la ventana con `valla_ext` (window_sdl.inc) y `glr_fence_var` (gpu_gl.h ~5572), como hoy.
- **Resto de la API `psp_gpu_*` usada fuera de `gpu/`:**
  - Se encolan como `CALL`: `blackout` (mp_menu, mp_account), `tex_forget` (elf.inc, ya va con mutex),
    `layers_set` (disc.h), `layer_scratch` (map3d.inc), `battle_frame`, `split_views`, `split_crop` (local_mp.inc),
    `icon_player`, `dual`.
  - Ya protegidas: `water_*`/`bubble_objs`/`water_sound` (`wt_mx`), `wlevel`/`blevel` (atómicas).
  - `psp_gpu_load` (pacing.inc): pasar `prims_last` a atómica.
  - `psp_gpu_kinds` (mp_menu.inc) y `psp_gpu_split_alt_ok`: `ge_wait_idle()` y luego leer.
  - `psp_gpu_hud_player` (input/icons.h): ver desde qué hilo se llama.
- **Estado del juego leído fuera de banda → instantánea `SNAP`**, copiada en el hilo del juego en cada
  LIST/STALL/FINISH (solo si cambió: es el mismo momento en que hoy lo lee la versión síncrona). El render lee la copia:
  - `psp_cam_m`, `psp_fx_ev`, `psp_wat_cam`, `psp_fig_mdl` (los escribe `core/hooks/wrappers60.inc`).
  - Lecturas directas de la RAM del juego: cámara `[0x08A7E25C]+0x40` (gpu.cpp ~3874), sol `[0x08A7E278]+0xDF280`
    (gpu.cpp ~4967), explosión del planeta (`burst.h` ~205/303) y `0x08B4E688` (gpu.cpp ~5039).
  - `psp_map_*` (lo escribe disc.h al cargar un mapa): `ge_wait_idle()` antes de cargar.
- **`perf.h`:** el modelo de zonas es global y plano (una zona activa). Las zonas del hilo GE se cuentan aparte, y el
  informe `perf N:` muestra los dos hilos más una zona nueva «espera al GE».
- **Interruptor:** `TTT_GE_THREAD=0` vuelve al camino síncrono de hoy. Se activa solo con ≥4 núcleos.
- Los hilos de vértices (`gv_worker`, `gv_aworker`) no cambian: les manda trabajo el hilo GE.
- Nada de Windows (`ui/window.cpp`).
- **Objetivo:** hilo del juego ~3-4 ms por cuadro, hilo GE ~7-8 ms.

## Fase 2 (nueva, después de la 1): partir el hilo GE en lectura + GL

Un hilo lee la lista (ge_advance, vértices, texturas: lo que toca la RAM PSP, ~3-4 ms) y otro hace solo
`glr_flush_queue` (las llamadas GL, ~4 ms). La frontera es cada vaciado (~5 por cuadro): se pasan `queue`, `states`,
`gv_vtx`/`gv_idx`/`gv_x`/`gv_agv` y la lista de subidas de textura con doble búfer, más una instantánea de los globales
que lee `glr_flush_queue` (toon_*, map_l, wat_*, psp_cam_m…).
- **Riesgo:** el lado de lectura consulta estado del lado GL (`hits_target`, `cache_viva`, `pal_live`, `occ_touch`,
  los destinos), así que hay que repartir esa propiedad.
- **Objetivo:** tope ~4 ms por cuadro.
- Decidir con la fase 1 ya medida.

## Fase 2 vieja (APARCADA por si se quiere indagar): un cuadro en vuelo con vallas

Medido en la fase 0: solo −0,15 ms, porque el juego hace `DrawSync` en cada cuadro. Sirve únicamente si algún día el
`DrawSync` deja de esperar, o como colchón contra cuadros sueltos lentos (+16 ms de retraso de entrada).
- `SetFrameBuf` no espera a su `PRESENT`, solo al anterior (como mucho un cuadro de adelanto).
- El hilo GE avisa a la ventana al terminar `psp_gpu_to_window`.
- La ventana pone `glFenceSync` tras su dibujo (`window_sdl.inc`, `psp_window_paint`, antes del swap), y el hilo GE hace
  `glWaitSync` antes de su primer comando GL del cuadro siguiente. Es lo que le faltaba a `TTT_EARLY_RELEASE`
  (`core/threads.cpp`, `psp_hook_release`): parpadeos negros por carrera entre contextos en Adreno, APK 11:47.
- Lo que la pintura de la ventana comparte con el juego (`input_compute` en `paint_body`, eventos, menú) habría que
  protegerlo o pasarlo por copia.
- Interruptor previsto: `TTT_GE_INFLIGHT=0`.

## Fase 3: framebuffer fetch para máscara de bits y ABSDIFF (independiente)

Hoy en `gpu_gl.h`:
- la máscara de bits con mezcla (`glr_copy_rect`, unas 6 siluetas de sombra por cuadro, uniforms `bl_on`/`bl_fac`)
  copia el destino;
- el ABSDIFF del efecto propio del juego (`glr_copy_box`/`glr_copy_fb`, `glr_pend_abs`) también.

Plan:
- Variante del programa principal con `#define FBF 1`: `inout vec4 o` y `d = o`, en vez de leer la copia.
- Solo en GLES con `gl_fbfetch()` (gpu_gl.h ~2602) y sin salida de doble fuente en esa variante.
- Uniforms: al cambiar de programa, copiar los tocados en el vaciado (como el programa ligero, espejo en `glr_state`).
- Interruptor `TTT_FBF_MASK=0`.
- **Esperado:** −7 copias por cuadro, −4/5 % de ciclos de GPU. Medir con
  `TTT_AB=TTT_FBF_MASK=0 TTT_AB_S=f TTT_NATIVE_SYNC=1`.

**Resultado (2026-11-23): DESCARTADA, empeora.** Hecha y medida, pero no se queda en el código. Guardada en
`android/experimentos/fbf_mask_absdiff.patch` (contra el `gpu_gl.h` de la APK 13:21; `patch -p1`). Lo que hacía:
- Variantes de `GLR_FS` y `GLR_FS_LITEC` sacadas del mismo texto (`fbf_src`): `layout(location=0) inout vec4 salida`,
  `salida_mezcla` pasa a variable normal y `texelFetch(dst0, gl_FragCoord)` pasa a `salida`. Solo para estados con la mezcla
  de GL apagada (máscara de bits y ABSDIFF), así que perder la segunda salida de mezcla no importa.
- Uniforms: se enumeran los de `glr_prog` (`glGetActiveUniform`) y al cambiar a la variante se copian los que cambiaron
  (`glGetUniform*` → `glUniform*`), para no tocar los ~60 sitios que los ponen. 50 uniforms.
- `glr_state` se salta `glr_copy_rect` y la copia del ABSDIFF; no en la capa de las barras de detrás (`kk_rec`).
- Zink no tiene la extensión: se prueba con el driver nativo (`bench.sh`, `TTT_NATIVE_EGL=1`) y `TTT_SHOT_AT`.
Medidas (demo, driver nativo, A/B por cuadro):
- Copias de destino en la demo: 32 382 → 4 284 (7 440 → 1 513 Mpx). Eso sí lo cumplía.
- **Ciclos de GPU en combate: +60-94 % con las dos partes** (sin fetch → con fetch: 2,07 → 4,01 M; 2,92 → 5,25 M); en el
  menú, igual. Solo máscara: +45-83 %. Solo ABSDIFF: +6-19 %. Con `GL_QCOM_shader_framebuffer_fetch_noncoherent`
  (`TTT_FBF_NC=1`) y barrera por dibujo: igual (+70-80 %). No es el orden entre fragmentos: leer el propio píxel en medio de ese destino (con profundidad y miles
  de triángulos de las siluetas) encarece el pase entero en el Adreno, mucho más que las copias pequeñas que se ahorra.
  La atmósfera sí gana con fetch (−4 %): es un pase de pantalla completa aparte.
- Imagen: igual dentro del ruido de la demo. Ojo al comparar capturas: la demo alterna entre dos versiones de una
  ejecución a otra y, aun en la misma versión, deja diferencias de 2-3/255 en los bordes (comparar contra otra ejecución
  con el mismo ajuste antes de culpar al cambio). En teoría solo cambia donde un píxel se escribe dos veces con la copia
  viva: el ABSDIFF del contorno son 15 tiras de 128 px sin solape (igual); las siluetas con máscara (mallas 3D, `0x0A0`,
  tijera 248x248 en 0x11580000) leerían lo de sus triángulos anteriores, como la PSP.
- Podría compensar en GPUs donde el fetch es la mezcla normal (Mali): sin probar, por eso solo queda el parche.

## Verificación (cada fase)

- Compilar: `sh android/mk_termux.sh ge.o gpu.o boot.o …`. El Makefile no sigue los `.inc`: borrar el `.o` que los incluye.
- **Imagen:** demo en Termux:X11 (Zink) y con el driver nativo; capturas en los mismos cuadros con el interruptor a 0 y
  a 1. Vigilar parpadeos, texturas cruzadas y el HUD movido.
- **Rendimiento:** `perf N:` con los dos hilos y `TTT_GE_TRACE`.
- **Estrés:** split screen, HUD BT3, cambio de mapa, menú y segundo plano.
- **APK:** `python3 android/build_apk.py -j 2`, copiar a `/sdcard/TTTRecomp/TTTRecomp.apk` y pedir el registro.
  Comparar «CPU grande MHz», temperatura y fps frente a `run_android.0314.log`.
- Archivos CRLF (`ge.cpp`, `hle.inc`, `perf.h`, `threads.cpp`, `gl.h`): tras editar,
  `sed -i 's/\r$//; s/$/\r/' archivo`. Son LF: `gpu.cpp`, `gpu_gl.h`, `window_sdl.inc`.
