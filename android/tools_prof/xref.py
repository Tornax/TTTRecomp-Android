# xref.py: approximate call graph + global-variable use of gpu.cpp (with gpu_gl.h and its other includes inlined)
import re, sys, json, collections, os
R = os.path.expanduser('~/CLAUDE-PROYECTOS/game2/TTTRecomp/runtime/')
def load(p, seen=set()):
    out = []
    for line in open(p, encoding='utf-8', errors='replace'):
        m = re.match(r'\s*#\s*include\s+"([^"]+)"', line)
        if m:
            for base in (os.path.dirname(p), R, R + 'gpu/'):
                q = os.path.normpath(os.path.join(base, m.group(1)))
                if os.path.exists(q) and q.startswith(R + 'gpu') and q not in seen:
                    seen.add(q); out.append(load(q, seen)); break
            else: out.append('\n')
            continue
        out.append(line)
    return ''.join(out)
src = load(R + 'gpu/gpu.cpp')
# strip comments / strings / chars
def strip(s):
    o = []; i = 0; n = len(s)
    while i < n:
        c = s[i]
        if s.startswith('//', i): j = s.find('\n', i); i = n if j < 0 else j; continue
        if s.startswith('/*', i): j = s.find('*/', i + 2); o.append(' ' * 0); i = n if j < 0 else j + 2; continue
        if c == '"' or c == "'":
            j = i + 1
            while j < n and s[j] != c:
                j += 2 if s[j] == '\\' else 1
            o.append(c + c); i = j + 1; continue
        if s.startswith('R"(', i): j = s.find(')"', i); o.append('""'); i = j + 2; continue
        o.append(c); i += 1
    return ''.join(o)
s = strip(src)
# drop the #else stubs of gpu_gl.h? keep all; preprocessor lines removed
s = '\n'.join('' if l.lstrip().startswith('#') else l for l in s.split('\n'))
# top-level scan: split into top-level chunks by brace depth
funcs = {}   # name -> body text (merged across overloads)
top = []
i = 0; n = len(s); depth = 0; start = 0
KW = set('if for while switch return sizeof catch decltype alignof static_cast reinterpret_cast const_cast new delete'.split())
while i < n:
    c = s[i]
    if c == '{':
        # header = text since last top-level ; or }
        hdr = s[start:i]
        m = re.search(r'(\w+)\s*\(([^()]|\([^()]*\))*\)\s*(const)?\s*(noexcept)?\s*(->\s*[\w:<>]+)?\s*$', hdr)
        is_struct = re.search(r'\b(struct|class|union|enum|namespace)\b[^;]*$', hdr) and not m
        # find matching brace
        d = 0; j = i
        while j < n:
            if s[j] == '{': d += 1
            elif s[j] == '}':
                d -= 1
                if d == 0: break
            j += 1
        body = s[i:j + 1]
        if m and m.group(1) not in KW and '=' not in hdr.split('(')[0]:
            funcs.setdefault(m.group(1), []).append(body)
        elif is_struct and re.search(r'\bnamespace\b', hdr):
            pass
        else:
            top.append(hdr + body)
        i = j + 1; start = i; continue
    if c == ';':
        top.append(s[start:i]); start = i + 1
    i += 1
# globals: declared names in top-level statements that are not prototypes
glob = set()
for t in top:
    t2 = ' '.join(t.split())
    if not t2 or re.match(r'^(typedef|using|template\s*<[^>]*>\s*struct|struct\s+\w+\s*;|enum\b|extern\s+"C")', t2): continue
    if re.match(r'^(struct|class|union)\b', t2) and '}' in t2:
        m = re.search(r'}\s*(\w+)\s*$', t2)   # struct {...} name
        if m: glob.add(m.group(1))
        continue
    # remove initializers in braces
    t3 = re.sub(r'\{[^{}]*\}', '{}', t2)
    t3 = re.sub(r'\{[^{}]*\}', '{}', t3)
    head = t3.split('=')[0]
    if '(' in head and not re.search(r'\w+\s*\[', head):
        # function prototype or variable with ctor; prototypes have types inside parens
        if re.search(r'\w+\s*\(\s*\)\s*$', head) or re.search(r'\(\s*[\w:]+[\s\*&]+\w*', head): continue
    for part in re.split(r',(?![^<>()\[\]]*[>)\]])', t3):
        m = re.search(r'(\w+)\s*(\[[^\]]*\]\s*)*(=.*|\{\}.*|\(.*\))?$', part.strip())
        if m and m.group(1) not in KW and not m.group(1)[0].isdigit(): glob.add(m.group(1))
types = set(re.findall(r'\b(?:struct|class|enum|union)\s+(\w+)', s))
glob -= types; glob -= set(funcs)
glob = {g for g in glob if len(g) > 1}
ident = re.compile(r'\b[A-Za-z_]\w*\b')
use = {}; calls = {}; writes = {}
for f, bodies in funcs.items():
    b = '\n'.join(bodies)
    ids = set(ident.findall(b))
    # locals shadowing: crude: declared as "Type name =" or "Type name;" inside body
    loc = set(re.findall(r'\b(?:int|float|double|bool|auto|uint\d+_t|int\d+_t|size_t|unsigned|char|GLuint|GLint|GLenum|const\s+\w+[&\*]*|\w+[&\*])\s+(\w+)\s*(?:=|;|\[|:)', b))
    use[f] = (ids & glob) - loc
    calls[f] = ids & set(funcs)
    w = set()
    for g in use[f]:
        if re.search(r'\b' + g + r'\b\s*(\[[^\]]*\]\s*|\.\w+\s*|->\w+\s*)*(=(?!=)|\+=|-=|\|=|&=|\^=|\*=|/=|<<=|>>=|\+\+|--)', b) or re.search(r'(\+\+|--)\s*\b' + g + r'\b', b) or re.search(r'\b' + g + r'\b\s*(\[[^\]]*\]\s*)*\.\s*(push_back|emplace_back|clear|resize|insert|erase|swap|assign|pop_back|reserve|emplace)\b', b) or re.search(r'\b(memset|memcpy|std::swap|swap)\s*\(\s*&?\s*' + g + r'\b', b):
            w.add(g)
    writes[f] = w
json.dump({'use': {k: sorted(v) for k, v in use.items()}, 'calls': {k: sorted(v) for k, v in calls.items()}, 'writes': {k: sorted(v) for k, v in writes.items()}, 'glob': sorted(glob)}, open(sys.argv[1], 'w'))
print(len(funcs), 'funciones', len(glob), 'globales')
glcall = {}
for f, bodies in funcs.items():
    glcall[f] = bool(re.search(r'\bgl[A-Z]\w*\s*\(', '\n'.join(bodies)))
d = json.load(open(sys.argv[1])); d['glcall'] = glcall; json.dump(d, open(sys.argv[1], 'w'))
