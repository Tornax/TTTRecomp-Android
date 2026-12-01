# Plan: APK instaladora (como el setup.exe de upstream)

Creado: 2026-11-30. Objetivo del usuario: una APK publicable en las releases del fork que no lleve nada del juego. El usuario
elige su ISO (y su EBOOT descifrado), pulsa «Compilar» y la app arma el juego en el propio móvil. Con aviso claro de fase
temprana.

## Diseño propuesto: una sola app (instalador y juego a la vez)

- La APK lleva el runtime ya compilado (solo código del repo), SDL2, un compilador (clang + lld de Termux), un Python
  embebido para el pipeline (`tools/`, `recompiler/`, `patchers/`: solo biblioteca estándar) y las cabeceras/sysroot.
- Primer arranque: pantalla de instalación con el aviso de fase temprana. El usuario elige la ISO y el EBOOT, y un servicio
  en primer plano corre `build_from_iso.py`: traduce, compila `generated/` y extrae los assets. Después enlaza `libmain.so`
  (el runtime precompilado más los objetos del juego) en el directorio privado de la app.
- Arranques siguientes: la actividad de SDL carga ese `libmain.so` con `System.load(ruta absoluta)` en lugar de
  `loadLibrary`, y el juego arranca como ahora.
- Ventajas frente a «instalador que genera otra APK»: no hay que firmar ni instalar una segunda APK (sin `aapt`, `d8` ni
  Java en el móvil), y las actualizaciones de la app conservan la compilación y los datos.
- Tamaño estimado de la APK: unos 100-130 MB (libLLVM 128 MB + libclang-cpp 61 MB sin comprimir; Python mínimo ~20 MB).

## Fases

### F0. Prototipos de los riesgos (antes de nada)

Estado 2026-11-30: APK de prueba `android/instalador/f0/` (`build_f0.py` → `apk-tools/TTTRecompF0.apk`, 76 MB, copiada a
`/sdcard/TTTRecomp/`). Lleva clang/lld/python de Termux como `libtc_*.so` (dependencias con nombre `lib*.so`, `patchelf`
sin RUNPATH), `sysroot.zip` (cabeceras de ndk-sysroot + crt + `-resource-dir` de clang, 45 MB sin comprimir) y `python.zip`
(biblioteca estándar sin tests/GUI; sin `_hashlib`/`_ssl`/sqlite/curses). Prueba A (clang/lld, enlace simbólico en files/bin
para que lld vea `ld.lld` como argv[0]), B (`System.load` de lo enlazado en files/, solo lectura), C (Python + clang por
subprocess), D opcional (`/sdcard/TTTRecomp/f0/cmds.txt`: compila `f_04.cpp`/`f_12.cpp` reales; en Termux 5,3 s / 17,2 s).
Simulado en Termux con las mismas rutas relativas: todo bien.
**Teléfono (2026-11-30, S25 Ultra, Android 17 / SDK 37, targetSdk 34): todo bien** (`/sdcard/TTTRecomp/f0.log`):
clang/lld se ejecutan desde `nativeLibraryDir` (directos y por enlace simbólico en files/bin), compilan y enlazan;
`System.load` de la biblioteca enlazada en files/ (marcada solo lectura) funciona y se llama; Python con los 40 módulos
del pipeline y 4 compilaciones en paralelo por subprocess. Extraer sysroot + Python: 0,5 s. Compilar código real dentro
de la app: `f_04.cpp` 1,8 s y `f_12.cpp` 8,9 s (en Termux 5,3 / 17,2 s: la app en primer plano tiene los núcleos grandes).
No hizo falta bajar el targetSdk.
Con `--sysroot` y `-resource-dir` explícitos clang no usa ninguna ruta de Termux (solo añade `-L/system/lib64`: enlaza
contra las bibliotecas reales del sistema, como en Termux).

- [x] clang/lld ejecutados desde una APK: binarios como `lib*.so` en `nativeLibraryDir` (exec permitido con
      `extractNativeLibs=true`), `LD_LIBRARY_PATH` para libLLVM y sus dependencias, `-resource-dir` y `--sysroot` explícitos
      (Termux tiene rutas fijas a `/data/data/com.termux/files/usr`). Compilar un hola mundo y un `f_*.cpp` de `generated/`.
- [x] `System.load` de un `libmain.so` enlazado por la propia app en `files/` (Android 14+: el archivo cargado debe ser de
      solo lectura). Si falla con targetSdk 34, probar targetSdk 28 (permite exec y carga desde el directorio de datos).
- [x] Python embebido (módulos y subprocess probados; el pipeline entero se prueba en F1/F2) (`libpython` + biblioteca estándar recortada, `PYTHONHOME`) ejecutando `build_from_iso.py --until iso`.

### F1. Separar el runtime del juego
- [x] El runtime no incluye ninguna cabecera generada (todas sus `#include` se resuelven dentro de `runtime/`) y solo usa
      9 tablas de datos del juego (`BANKS`, `IMPORTS`, `GAME_CONV60`, `GAME_LEGACY_ENV`, `GAME_FREE_CLASSES` y sus `_N`, de
      `tablas.o`/`game_data.o`): se resuelven al enlazar. El código traducido solo necesita `runtime/psp.h` y
      `runtime/cpu/vfpu_exec.h`, y sale idéntico con o sin `-DTTT_SDL=1` (no depende de SDL ni de los defines de la APK).
- [x] `android/rt_lib.py`: el runtime en `libtttrt.a` (11,5 MB), compilado contra las cabeceras de SDL para Android y con
      `-DTTT_APK=1 -fPIC -fno-emulated-tls`. La lista de fuentes sale de la plantilla del Makefile de
      `recompiler/generator.py` (sigue a upstream). De Termux solo copia `execinfo.h` (`backtrace` llega a bionic en la API 33;
      la APK ya lleva `libandroid-execinfo.so`). Compila con el sysroot de la app (comprobado con la simulación de F0).
- [x] `tools/build_from_iso.py`, modo app (`TTT_APP_CXX`, `TTT_APP_LINK`, `TTT_APP_OUT`, `TTT_APP_ID`): el paso de compilar
      no usa make; compila solo las unidades de `generated/src` en `generated/app_obj` (hilos según `--jobs`, de mayor a
      menor, se reanuda si se corta: `.o.part` + `os.replace`) y enlaza `libmain.so` con
      `--whole-archive libtttrt.a` (SDL_main solo lo pide libSDL2 por `dlsym`).
- [x] `android/build_apk.py --libmain FILE`: empaqueta un `libmain.so` ya enlazado (para probar en el teléfono el resultado del
      modo app sin el instalador).
- [x] Teléfono (2026-11-30, `TTTRecomp_app.apk`, `libmain.so` instalado comprobado por sha1): APK con el `libmain.so` del modo
      app (runtime de `libtttrt.a` + juego compilado con el sysroot de la app, 3 min 24 s en Termux con -j 2). Se ve igual que
      antes; ~2 min con combate: mediana 60 fps, p10 59,0, 0 errores GL, sin cierres.
- Nota para F2/F3: el runtime lee `game/game.iso` (lecturas crudas del disco). `copy_iso` copia 1,3 GB; en el móvil vale más
  un enlace simbólico a la ISO del usuario (o la ruta en un ajuste) si la app tiene acceso a ella.

### F2. Interfaz del instalador (Java sin Gradle, como `TTTActivity`)
- [ ] Aviso de fase temprana y aviso legal (tu propia copia; nada del juego viene en la app).
- [ ] Elegir la ISO y el EBOOT (selector del sistema; con `MANAGE_EXTERNAL_STORAGE`, que ya pedimos, se puede usar la ruta).
- [ ] Comprobaciones previas: espacio libre, ISO correcta (`iso_probe.py`), EBOOT descifrado y versión 1.00.
- [ ] Progreso por pasos (las líneas `@avance` del pipeline), registro visible, reintentar y reanudar (`--resume`).

### F3. Compilación larga y fiable
- [ ] Servicio en primer plano con notificación y wake lock (la compilación dura bastante; Android mata procesos en segundo plano).
- [ ] Hilos según RAM (hoy `-j 2`) y pausa si el móvil se calienta demasiado.
- [ ] Datos en `/sdcard/TTTRecomp` como ahora (o `Android/data/<paquete>`; decidir).

### F4. Descifrar el EBOOT sin PPSSPP (opcional, gran mejora de uso)
- [ ] Investigar el descifrado de PRX de PSP (KIRK) y su licencia: PPSSPP es GPLv2+, compatible con la GPLv3 del proyecto.
- [ ] Si encaja, el usuario solo necesita la ISO.

### F5. Release
- [ ] Script que arma la APK instaladora solo con fuentes del repo (comprobación automática de que no entra nada de
      `game/`, `assets/` ni `generated/`).
- [ ] Release en GitHub: APK + SHA-256 + notas con el estado y los avisos. Licencias de terceros (LLVM Apache 2.0 con
      excepción, Python PSF, SDL zlib) dentro de la app.

## Riesgos
- Las rutas fijas de los binarios de Termux (se resuelve con variables y opciones; si no, compilar LLVM para la app).
- Tiempo y calor de la compilación en móviles más modestos; RAM con 2 hilos.
- Avisos de Play Protect al instalar una APK de fuera de la tienda (normal; explicarlo en el README).
