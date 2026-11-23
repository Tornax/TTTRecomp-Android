#!/usr/bin/env python3
# Builds libSDL2.so with SDL's Android backend (video/audio/input through SDLActivity) using Termux's clang,
# from the sources listed in SDL's own Android.mk, linked against the NDK stubs (not Termux's Mesa libEGL/libGLESv2).
#   build_sdl.py SDL_SOURCE_DIR OUT_DIR [-j N]
import glob, os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

src, out = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
jobs = int(sys.argv[sys.argv.index('-j') + 1]) if '-j' in sys.argv else 2
prefix = os.environ.get('PREFIX', '/data/data/com.termux/files/usr')
NDK = os.path.join(prefix, 'opt', 'ndk-multilib', 'aarch64-linux-android', 'lib')
DIRS = ['', 'audio', 'audio/android', 'audio/dummy', 'audio/aaudio', 'audio/openslES', 'core/android', 'cpuinfo', 'dynapi',
        'events', 'file', 'haptic', 'haptic/android', 'hidapi', 'joystick', 'joystick/android', 'joystick/dummy',
        'joystick/hidapi', 'joystick/virtual', 'loadso/dlopen', 'locale', 'locale/android', 'misc', 'misc/android', 'power',
        'power/android', 'filesystem/android', 'sensor', 'sensor/android', 'render', 'render/*', 'stdlib', 'thread',
        'thread/pthread', 'timer', 'timer/unix', 'video', 'video/android', 'video/yuv2rgb', 'atomic']
files = sorted(set(f for d in DIRS for f in glob.glob(os.path.join(src, 'src', d, '*.c'))))
files += glob.glob(os.path.join(src, 'src', 'hidapi', 'android', '*.cpp'))
os.makedirs(os.path.join(out, 'obj'), exist_ok=True)
# SDL's include dir first: its SDL_config.h picks SDL_config_android.h (Termux's own SDL headers are the X11 build)
CF = ['-O2', '-fPIC', '-DGL_GLEXT_PROTOTYPES', '-I' + os.path.join(src, 'include'), '-w']

def build(f):
    o = os.path.join(out, 'obj', os.path.relpath(f, os.path.join(src, 'src')).replace('/', '_') + '.o')
    if os.path.exists(o) and os.path.getmtime(o) > os.path.getmtime(f):
        return o, None
    cc = ['clang++', '-std=gnu++11'] if f.endswith('.cpp') else ['clang']
    r = subprocess.run(cc + CF + ['-c', f, '-o', o], capture_output=True, text=True)
    return o, (r.stderr if r.returncode else None)

with ThreadPoolExecutor(jobs) as ex:
    res = list(ex.map(build, files))
bad = [(o, e) for o, e in res if e]
for o, e in bad:
    print(e)
if bad:
    sys.exit('%d archivos de SDL no compilaron' % len(bad))
lib = os.path.join(out, 'libSDL2.so')
r = subprocess.run(['clang++', '-shared', '-Wl,-soname,libSDL2.so', '-Wl,--no-undefined', '-o', lib] + [o for o, _ in res] +
                   ['-L' + NDK, '-ldl', '-lGLESv1_CM', '-lGLESv2', '-lOpenSLES', '-llog', '-landroid', '-static-libstdc++'])
if r.returncode:
    sys.exit('no se pudo enlazar libSDL2.so')
print('%s: %d fuentes' % (lib, len(files)))
