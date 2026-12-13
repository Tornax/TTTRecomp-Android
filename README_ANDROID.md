# TTTRecomp for Android

An Android port of [TTTRecomp](https://github.com/MarquitoK/TTTRecomp), the native port of **Dragon Ball Z: Tenkaichi Tag Team** (PSP, ULUS10537) made by statically recompiling the original game code into C++.

Like the PC version, this is not an emulator. The game code is translated ahead of time into C++ and compiled for ARM64, with an SDL2 + OpenGL ES 3.2 runtime instead of the Windows one.

> [!TIP]
> **Reusing this work in your own port?** Start with [android/GUIA_TRASPASO.md](android/GUIA_TRASPASO.md) (in Spanish): what is done, what is tested and what also applies to the PC version.

> [!WARNING]
> **This port is in a very early stage.** It has been tested on a single phone so far. Expect bugs, crashes, overheating and missing features. Please report what you find in [Issues](../../issues) with your phone model, Android version and the log file (see [Reporting bugs](#reporting-bugs)).

> **This repository contains no game files, and neither will any release.** You need your own legally obtained copy of the game as an ISO. The game is built on your own phone from your ISO, and nothing from the game is ever distributed here.

## Status

**Works (tested on a Galaxy S25 Ultra, Snapdragon 8 Elite / Adreno 830, Android 17):**
- Story, menus, saves and battles, at a steady 60 fps in battle (resolution x4, 60 fps mode, effects on).
- Touch controls with an on-screen layout editor, Android keyboard for name entry, vibration.
- Touch settings menu (the PC's F1 menu): open it with the Android back button, or Select + Start on a controller.
- Pausing when the app goes to the background, and resuming afterwards.
- Everything from the PC version that is not Windows-specific: 60 fps mode, higher resolutions, BT3-style select screen, mods.
- Up to date with TTTRecomp as of 2026-12-08: 1.1.0 (Kaio-ken levels, Master CPU level, BT3 camera, animation effects, new songs from mods...) plus the later PD team battles and Sparking Zero mechanics (Revenge Counter, Super Perception, Smash reflect, Power Impact).
- Online play over the same server as the PC version, LAN play and the mod library (download, update and publish mods), using libcurl. Steam sign-in and installing mods from the library were tested on the phone; full online and LAN matches have not been tested yet.
- Controller and keyboard bindings can be changed in the touch menu (Controls tab), like in the PC F1 menu.

**Not working yet / untested:**
- Online and LAN matches: ported, not yet tested in a real match. Discord is not available on Android.
- Bluetooth controllers: mapping support is there but has not been tested with a real controller.
- PD team battles: a **SWAP** button appears on screen during the fight (not in release 0.3.0-alpha yet). Tap it to switch; slide up or down from it to pick the team mate (with the SZ HUD mod: hold it and slide towards the one you want). It can be removed or added back in Settings > Controls > Move controls.
- Other phones and GPUs (Mali, older Adreno): unknown. A phone with a recent Snapdragon is recommended.

## Requirements

- An ARM64 phone with Android 11 or newer and OpenGL ES 3.2.
- Your own ISO of **Dragon Ball Z: Tenkaichi Tag Team (USA, ULUS10537)**. Other regions are not supported.
- A **decrypted EBOOT** of the game. The EBOOT inside a retail ISO is encrypted; [PPSSPP](https://www.ppsspp.org/) can dump the decrypted one:
  in PPSSPP, enable *Settings → Tools → Developer tools → Dump decrypted EBOOT.BIN on game boot*, start the game once, and take the file from the `PSP/SYSTEM/DUMP` folder of PPSSPP's memory stick.
- About 7 GB of free space and some patience: the first build takes about 35 minutes on a Snapdragon 8 Elite (longer on slower phones). Keep the phone charging.

## Installing

### With the installer app (recommended)

1. Download `TTTRecomp-installer.apk` from [Releases](../../releases) and install it (allow installing apps from your browser or file manager when Android asks).
2. Open **TTTRecomp** and follow the steps on screen:
   1. Grant *All files access* (needed to read your ISO and to write the game data).
   2. Pick your ISO (*Choose…* or *Search the phone*).
   3. Pick your decrypted EBOOT (see [Requirements](#requirements)).
   4. Choose the data folder (default `/storage/emulated/0/TTTRecomp`).
   5. Press **Build the game**. Allow notifications: the build keeps going in the background with a progress notification.
3. When it says *Game ready*, press **Play**. From then on, the **TTTRecomp** icon opens the game directly; the second icon, **TTTRecomp: instalar**, always opens the installer (to rebuild or check the progress).

The installer contains nothing from the game. It ships a compiler (clang/lld from Termux), Python and the port's runtime, and builds the game on your phone from your own files: it translates the game code to C++, compiles it, and extracts the graphics and sound into the data folder. If the build is interrupted, press *Build* again: it resumes and keeps what was already done. After an app update, building again only redoes what changed.

**The game built on your phone contains code translated from your copy of the game. It is for you only.**

### By hand with Termux (advanced)

The game can also be built by hand on the phone with [Termux](https://termux.dev/) (use the F-Droid or GitHub build of Termux, not the Play Store one). This needs about 10 GB (build tree ~4.5 GB, a copy of the data in `/sdcard/TTTRecomp` ~4.2 GB, plus the tools) and makes a separate APK.

```sh
termux-setup-storage
pkg install x11-repo
pkg install git clang python make pkg-config sdl2 libcurl openjdk-17 aapt d8 apksigner patchelf ndk-multilib rsync

git clone -b android-port https://github.com/Tornax/TTTRecomp-Android
cd TTTRecomp-Android

# 1. Translate and compile the game from your ISO and decrypted EBOOT (long; -j 2 keeps RAM use low)
python tools/build_from_iso.py --iso /sdcard/path/to/game.iso --eboot /sdcard/path/to/EBOOT.BIN --root . --jobs 2

# 2. Copy the game data to /sdcard/TTTRecomp (game/, assets/, games/)
sh android/install_data.sh

# 3. Build the APK (it ends up in ../apk-tools/TTTRecomp.apk)
python android/build_apk.py -j 2
```

Install the APK and grant the *All files access* permission when asked: the game reads its data from `/sdcard/TTTRecomp`.

**The APK you build contains code translated from your copy of the game. It is for you only: do not share it.**

## Settings and files

Everything lives in the data folder (`/sdcard/TTTRecomp` by default):

| Path | What it is |
|------|------------|
| `game/`, `assets/`, `games/` | Game data built from your ISO, plus the port's own fonts and icons |
| `generated/src/graphics.cfg` | Graphics settings (also changed from the touch menu) |
| `generated/src/android.cfg` | Touch controls layout and Android options |
| `generated/src/controls.cfg` | Button mapping |
| `run_android.log` | Log of the last session |
| `install.log` | Log of the last build (installer app) |

## Reporting bugs

Open an [issue](../../issues) with:
- Phone model and Android version.
- What you were doing and what went wrong (a screenshot helps a lot for visual problems).
- `run_android.log` from the data folder for problems in the game. It is overwritten on every launch, so copy it before opening the game again.
- For installer problems: `install.log` from the data folder and `/sdcard/TTTRecomp-instalador.log` (what the installer did, and why it closed if it crashed).

## Documentation for developers

- [`ROADMAP_ANDROID.md`](ROADMAP_ANDROID.md): phases of the port and what is left.
- `android/`: build scripts, notes (in Spanish) and patches meant for upstream (`android/upstream/`).

## Legal

TTTRecomp is a fan project. It is not affiliated with, endorsed by, or sponsored by Bandai Namco Entertainment, Spike, Bird Studio, Shueisha, Toei Animation, or Sony. *Dragon Ball* and all related names and characters are trademarks of their respective owners. This project does not include any copyrighted game code or assets, and does not support piracy: please use a copy of the game you own.

Licensed under the GPL-3.0, like the original project. The installer app also bundles third-party software under its own licences: LLVM/clang and lld (Apache-2.0 with LLVM exception), Python (PSF), SDL2 (zlib), and libraries packaged by [Termux](https://github.com/termux/termux-packages) (zlib, zstd, xz, bzip2, expat, libffi, libxml2, libiconv), curl (curl licence), OpenSSL (Apache-2.0), nghttp2, nghttp3 and ngtcp2 (MIT) and libssh2 (BSD-3-Clause), whose sources are available from their projects and from termux-packages. All credit for the recompiler and the PC port goes to [MarquitoK](https://github.com/MarquitoK) and the TTTRecomp contributors.
