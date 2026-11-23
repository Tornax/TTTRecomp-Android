# report.py SAMPLES BINARY [N]: flat profile per thread (functions by self samples) from sampler.so output
import sys, struct, subprocess, bisect, collections
smp, binary = sys.argv[1], sys.argv[2]
N = int(sys.argv[3]) if len(sys.argv) > 3 else 40
maps = []
for l in open(smp + '.maps'):
    p = l.split()
    if len(p) >= 6:
        a, b = (int(x, 16) for x in p[0].split('-'))
        maps.append((a, b, int(p[2], 16), p[5]))
base = min(a - off for a, b, off, path in maps if path.endswith('/tttrecomp'))
syms = []
for l in subprocess.run(['nm', '-C', '--defined-only', binary], capture_output=True, text=True).stdout.splitlines():
    p = l.split(' ', 2)
    if len(p) == 3 and p[1] in 'tTwW':
        syms.append((int(p[0], 16), p[2]))
syms.sort()
addrs = [s[0] for s in syms]
libs = {}
def libsym(path, off):
    if path not in libs:
        out = subprocess.run(['nm', '-D', '--defined-only', path], capture_output=True, text=True).stdout
        out += subprocess.run(['nm', '--defined-only', path], capture_output=True, text=True).stdout
        t = sorted((int(p[0], 16), p[2]) for p in (l.split(' ', 2) for l in out.splitlines()) if len(p) == 3 and p[1] in 'tTwWiI')
        libs[path] = ([x[0] for x in t], t)
    ad, t = libs[path]
    i = bisect.bisect_right(ad, off) - 1
    return path.split('/')[-1] + ':' + (t[i][1] if i >= 0 and off - ad[i] < 65536 else '?')
def name(pc):
    pc &= (1 << 39) - 1
    for a, b, off, path in maps:
        if a <= pc < b:
            if path.endswith('/tttrecomp'):
                i = bisect.bisect_right(addrs, pc - base) - 1
                return syms[i][1] if i >= 0 else '?'
            return libsym(path, pc - a + off)
    return '?'
data = open(smp, 'rb').read()
per = collections.defaultdict(collections.Counter)
for i in range(0, len(data) - 71, 72):
    tid, _, pc, lr, *st = struct.unpack_from('<IIQQ6Q', data, i)
    per[tid][name(pc)] += 1
IDLE = ('[vdso]',)
idle = lambda f: f.startswith('[vdso]') or any(k in f for k in ('syscall', 'futex', 'nanosleep', 'epoll', 'poll', 'read', 'ioctl', 'clock_nanosleep', 'pthread_cond'))
busy = lambda c: sum(n for f, n in c.items() if not idle(f))
for tid, c in sorted(per.items(), key=lambda kv: -busy(kv[1]))[:3]:
    tot = sum(c.values())
    print(f'   ocupado {100*busy(c)/tot:.1f}%')
    print(f'== hilo {tid}: {tot} muestras')
    for f, n in c.most_common(N):
        print(f'{100*n/tot:6.2f}%  {f[:150]}')
if len(sys.argv) > 4:
    pat = sys.argv[4].split(',')
    main = max(per.items(), key=lambda kv: busy(kv[1]))[0]
    cal = collections.Counter()
    for i in range(0, len(data) - 71, 72):
        tid, _, pc, lr, *st = struct.unpack_from('<IIQQ6Q', data, i)
        if tid == main and any(p in name(pc) for p in pat): cal[name(pc).split('(')[0][:40] + ' <- ' + ' <- '.join(name(x).split('(')[0][:45] for x in [lr] + st[:4] if x)] += 1
    print('== llamadores')
    for f, n in cal.most_common(25): print(n, f)
if len(sys.argv) > 5:
    main = max(per.items(), key=lambda kv: busy(kv[1]))[0]
    inc = collections.Counter(); nb = 0
    for i in range(0, len(data) - 71, 72):
        tid, _, pc, lr, *st = struct.unpack_from('<IIQQ6Q', data, i)
        if tid != main or idle(name(pc)): continue
        nb += 1
        fr = {name(x).split('(')[0] for x in [pc, lr] + st if x}
        for f in fr: inc[f] += 1
    print(f'== inclusivo (sin espera), {nb} muestras ocupadas')
    for f, n in inc.most_common(int(sys.argv[5])): print(f'{100*n/nb:6.1f}%  {f[:90]}')
