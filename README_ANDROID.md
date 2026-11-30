# TTTRecomp for Android

An Android port of [TTTRecomp](https://github.com/MarquitoK/TTTRecomp), the native port of **Dragon Ball Z: Tenkaichi Tag Team** (PSP, ULUS10537) made by statically recompiling the original game code into C++.

Like the PC version, this is not an emulator. The game code is translated ahead of time into C++ and compiled for ARM64, with an SDL2 + OpenGL ES 3.2 runtime instead of the Windows one.

> [!WARNING]
> **This port is in a very early stage.** It has been tested on a single phone so far. Expect bugs, crashes, overheating and missing features. Please report what you find in [Issues](../../issues) with your phone model, Android version and the log file (see [Reporting bugs](#reporting-bugs)).

> **This repository contains no game files, and neither will any release.** You need your own legally obtained copy of the game as an ISO. The game is built on your own phone from your ISO, and nothing from the game is ever distributed here.

## Status

**Works (tested on a Galaxy S25 Ultra, Snapdragon 8 Elite / Adreno 830, Android 15):**
- Story, menus, saves and battles, at a steady 60 fps in battle (resolution x4, 60 fps mode, effects on).
- Touch controls with an on-screen layout editor, Android keyboard for name entry, vibration.
- Touch settings menu (the PC's F1 menu): open it with the Android back button, or Select + Start on a controller.
- Pausing when the app goes to the background, and resuming afterwards.
- Everything from the PC version that is not Windows-specific: 60 fps mode, higher resolutions, BT3-style select screen, mods.

**Not working yet / untested:**
- Online play (sockets and HTTP are not ported yet).
- Bluetooth controllers: mapping support is there but has not been tested with a real controller.
- Remapping buttons from the touch menu (for now, edit `controls.cfg`).
- Other phones and GPUs (Mali, older Adreno): unknown. A phone with a recent Snapdragon is recommended.

## Requirements

- An ARM64 phone with Android 11 or newer and OpenGL ES 3.2.
- Your own ISO of **Dragon Ball Z: Tenkaichi Tag Team (USA, ULUS10537)**. Other regions are not supported.
- A **decrypted EBOOT** of the game. The EBOOT inside a retail ISO is encrypted; [PPSSPP](https://www.ppsspp.org/) can dump the decrypted one:
  in PPSSPP, enable *Settings → Tools → Developer tools → Dump decrypted EBOOT.BIN on game boot*, start the game once, and take the file from the `PSP/SYSTEM/DUMP` folder of PPSSPP's memory stick.
- About 10 GB of free space for the Termux build (build tree ~4.5 GB, a copy of the data in `/sdcard/TTTRecomp` ~4.2 GB, plus the tools), and time: the first build takes a long while on a phone.

## Installing

An installer app (pick your ISO, press Build, play) is in development. Until it is ready, the game can be built by hand on the phone with [Termux](https://termux.dev/) (use the F-Droid or GitHub build of Termux, not the Play Store one). This is for advanced users.

```sh
termux-setup-storage
pkg install x11-repo
pkg install git clang python make pkg-config sdl2 openjdk-17 aapt d8 apksigner patchelf ndk-multilib rsync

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

Everything lives in `/sdcard/TTTRecomp`:

| Path | What it is |
|------|------------|
| `game/`, `assets/`, `games/` | Game data built from your ISO, plus the port's own fonts and icons |
| `generated/src/graphics.cfg` | Graphics settings (also changed from the touch menu) |
| `generated/src/android.cfg` | Touch controls layout and Android options |
| `generated/src/controls.cfg` | Button mapping |
| `run_android.log` | Log of the last session |

## Reporting bugs

Open an [issue](../../issues) with:
- Phone model and Android version.
- What you were doing and what went wrong (a screenshot helps a lot for visual problems).
- `/sdcard/TTTRecomp/run_android.log` from that session. It is overwritten on every launch, so copy it before opening the game again.

## Documentation for developers

- [`ROADMAP_ANDROID.md`](ROADMAP_ANDROID.md): phases of the port and what is left.
- `android/`: build scripts, notes (in Spanish) and patches meant for upstream (`android/upstream/`).

## Legal

TTTRecomp is a fan project. It is not affiliated with, endorsed by, or sponsored by Bandai Namco Entertainment, Spike, Bird Studio, Shueisha, Toei Animation, or Sony. *Dragon Ball* and all related names and characters are trademarks of their respective owners. This project does not include any copyrighted game code or assets, and does not support piracy: please use a copy of the game you own.

Licensed under the GPL-3.0, like the original project. All credit for the recompiler and the PC port goes to [MarquitoK](https://github.com/MarquitoK) and the TTTRecomp contributors.
