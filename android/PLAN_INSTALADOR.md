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
- [ ] clang/lld ejecutados desde una APK: binarios como `lib*.so` en `nativeLibraryDir` (exec permitido con
      `extractNativeLibs=true`), `LD_LIBRARY_PATH` para libLLVM y sus dependencias, `-resource-dir` y `--sysroot` explícitos
      (Termux tiene rutas fijas a `/data/data/com.termux/files/usr`). Compilar un hola mundo y un `f_*.cpp` de `generated/`.
- [ ] `System.load` de un `libmain.so` enlazado por la propia app en `files/` (Android 14+: el archivo cargado debe ser de
      solo lectura). Si falla con targetSdk 34, probar targetSdk 28 (permite exec y carga desde el directorio de datos).
- [ ] Python embebido (`libpython` + biblioteca estándar recortada, `PYTHONHOME`) ejecutando `build_from_iso.py --until iso`.

### F1. Separar el runtime del juego
- [ ] Comprobar que el runtime no incluye nada derivado del EBOOT: hoy se compila con `-I generated/src`, así que hay que
      revisar qué cabeceras generadas usa y, si hace falta, moverlas detrás de una interfaz.
- [ ] Runtime en una biblioteca estática (`.a`) que la APK lleva dentro; `libmain.so` = runtime + objetos traducidos, enlazado
      en el móvil.
- [ ] Sin `make` en el móvil: el paso de compilar de `build_from_iso.py` llama al compilador directamente (o se lleva `make`).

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
