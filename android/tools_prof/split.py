import json, sys, collections
x = json.load(open(sys.argv[1])); use = {k: set(v) for k, v in x['use'].items()}; calls = {k: set(v) for k, v in x['calls'].items()}; wr = {k: set(v) for k, v in x['writes'].items()}
def reach(roots, stop):
    seen = set(); st = list(roots)
    while st:
        f = st.pop()
        if f in seen or f not in calls: continue
        seen.add(f)
        for g in calls[f]:
            if g not in stop: st.append(g)
    return seen
GL_ROOTS = ['glr_flush_queue', 'glr_present']
F = reach(GL_ROOTS, set())
D = reach(['psp_gpu_cmd_', 'psp_gpu_cmd', 'psp_gpu_flush_by'], set(GL_ROOTS))
both = F & D
print('F', len(F), 'D', len(D), 'funciones en los dos', len(both))
print('  ', ' '.join(sorted(both)))
uF = set().union(*(use[f] for f in F)); wF = set().union(*(wr[f] for f in F))
uD = set().union(*(use[f] for f in D - both)); wD = set().union(*(wr[f] for f in D - both))
sh = uF & uD
cat = collections.defaultdict(list)
for g in sorted(sh):
    k = ('D escribe' if g in wD else '') + (' | F escribe' if g in wF else '')
    cat[k or 'solo lectura'].append(g)
for k, v in cat.items(): print(f'\n== {k} ({len(v)})\n', ' '.join(v))
