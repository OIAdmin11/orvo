#!/usr/bin/env python3
"""Split one C translation unit into cohesive modules.

csplit.py plan.json
plan = {"src": "a.c", "dir": "out/", "header": "a_priv.h", "header_guard_comment": "...",
        "keep_includes_in_header": true,
        "files": {"a.c": {"comment": "...", "funcs": ["main", ...]}, "a_draw.c": {...}},
        "default": "a.c"}
Every top-level function goes to the file that lists it (else "default"). Types/macros/includes
go to the private header. Variables go to the only file that uses them, or stay in the default
file and get an extern declaration. Static functions/variables used across files lose `static`
and get a prototype in the header.
"""
import json, re, sys, os

def strip_cs(t):
    """remove comments and string/char literals (keep length roughly irrelevant)"""
    out = []; i = 0; n = len(t)
    while i < n:
        c = t[i]
        if t.startswith('//', i):
            j = t.find('\n', i); i = n if j < 0 else j; continue
        if t.startswith('/*', i):
            j = t.find('*/', i + 2); i = n if j < 0 else j + 2; out.append(' '); continue
        if c in '"\'':
            q = c; i += 1
            while i < n and t[i] != q:
                i += 2 if t[i] == '\\' else 1
            i += 1; out.append(' 0 '); continue
        out.append(c); i += 1
    return ''.join(out)

def items_of(text):
    """top-level items: list of dict(kind, text, ctx)"""
    items = []; ctx = []
    i = 0; n = len(text); start = 0
    depth = 0; paren = 0
    def push(kind, s, e):
        items.append({'kind': kind, 'text': text[s:e], 'ctx': list(ctx)})
    while i < n:
        # at line start with depth 0: preprocessor?
        line_start = (i == 0 or text[i - 1] == '\n')
        if depth == 0 and paren == 0 and line_start:
            j = i
            while j < n and text[j] in ' \t': j += 1
            if j < n and text[j] == '#':
                # flush pending whitespace/comments into the directive item? keep as leading text
                e = j
                while True:
                    k = text.find('\n', e)
                    if k < 0: k = n
                    if text[k - 1] == '\\' and k < n: e = k + 1; continue
                    e = k + 1 if k < n else n; break
                d = text[j:e].strip()
                word = re.match(r'#\s*(\w+)', d).group(1)
                lead = text[start:j]
                if word in ('if', 'ifdef', 'ifndef'):
                    if lead.strip(): items.append({'kind': 'loose', 'text': lead, 'ctx': list(ctx)})
                    ctx.append(d); start = e; i = e; continue
                if word in ('else', 'elif'):
                    if lead.strip(): items.append({'kind': 'loose', 'text': lead, 'ctx': list(ctx)})
                    ctx.append(d); start = e; i = e; continue
                if word == 'endif':
                    if lead.strip(): items.append({'kind': 'loose', 'text': lead, 'ctx': list(ctx)})
                    while ctx and re.match(r'#\s*(else|elif)', ctx[-1]): ctx.pop()
                    if ctx: ctx.pop()
                    start = e; i = e; continue
                push('pp', start, e); start = e; i = e; continue
        c = text[i]
        if text.startswith('//', i):
            k = text.find('\n', i); i = n if k < 0 else k; continue
        if text.startswith('/*', i):
            k = text.find('*/', i + 2); i = n if k < 0 else k + 2; continue
        if c in '"\'':
            q = c; i += 1
            while i < n and text[i] != q: i += 2 if text[i] == '\\' else 1
            i += 1; continue
        if c == '(': paren += 1
        elif c == ')': paren -= 1
        elif c == '{':
            if depth == 0 and paren == 0:
                head = strip_cs(text[start:i]).strip()
                is_func = bool(re.search(r'\)\s*(__attribute__\s*\(\(.*\)\)\s*)?$', head)) and not re.search(r'=\s*$', head)
                if is_func:
                    # find matching brace
                    d = 0; k = i
                    while k < n:
                        ch = text[k]
                        if text.startswith('//', k): k = text.find('\n', k); continue
                        if text.startswith('/*', k): k = text.find('*/', k + 2) + 2; continue
                        if ch in '"\'':
                            q = ch; k += 1
                            while text[k] != q: k += 2 if text[k] == '\\' else 1
                            k += 1; continue
                        if ch == '{': d += 1
                        elif ch == '}':
                            d -= 1
                            if d == 0: break
                        k += 1
                    e = k + 1
                    if e < n and text[e] == '\n': e += 1
                    push('func', start, e); start = e; i = e; continue
            depth += 1
        elif c == '}': depth -= 1
        elif c == ';' and depth == 0 and paren == 0:
            e = i + 1
            if e < n and text[e] == '\n': e += 1
            push('decl', start, e); start = e; i = e; continue
        i += 1
    if text[start:].strip(): items.append({'kind': 'loose', 'text': text[start:], 'ctx': list(ctx)})
    return items

IDENT = re.compile(r'[A-Za-z_]\w*')
KEYW = set('if else for while do switch case return break continue sizeof static const volatile struct union enum typedef extern inline unsigned signed int char float double void long short bool default goto register auto restrict __attribute__'.split())

def func_name(t):
    s = strip_cs(t)
    head = s[:s.index('{')]
    m = re.findall(r'(\w+)\s*\(', head)
    names = [x for x in m if x not in KEYW and x != '__attribute__']
    return names[0] if names else None

def classify(it):
    t = strip_cs(it['text']).strip()
    if it['kind'] == 'pp':
        if re.match(r'#\s*include', t): return 'include'
        return 'macro'
    if it['kind'] == 'func':
        it['name'] = func_name(it['text']); return 'func'
    if it['kind'] == 'loose': return 'loose'
    if t.startswith('typedef'): return 'type'
    if re.match(r'^(struct|enum|union)\b[^=]*\}\s*;$', t, re.S): return 'type'
    if re.match(r'^enum\b[^{]*\{.*\}\s*;$', t, re.S): return 'type'
    if re.match(r'^(static\s+)?(inline\s+)?[\w\s\*]+\([^{]*\)\s*(__attribute__.*)?;$', t, re.S) and '=' not in t.split('(')[0]:
        m = re.findall(r'(\w+)\s*\(', t)
        it['name'] = [x for x in m if x not in KEYW][0]
        return 'proto'
    # variable
    head = re.split(r'[=\[;]', t, maxsplit=1)[0]
    if '{' in head:  # static struct {...} S;
        head = t[t.rindex('}') + 1:]
        head = re.split(r'[=\[;]', head, maxsplit=1)[0]
    ids = [x for x in IDENT.findall(head) if x not in KEYW]
    it['name'] = ids[-1] if ids else None
    return 'var'

def refs(it):
    return set(IDENT.findall(strip_cs(it['text'])))

def proto_of(it):
    t = it['text']; s = strip_cs(t)
    # take from the start of the actual code
    body = t[:t.index('{', len(t) - len(t.lstrip()))] if False else None
    raw = t
    # drop leading comments: find first non-comment code char in stripped
    code = raw
    idx = code.index('{')
    # careful: find the '{' that opens the body = first '{' not inside comment
    st = strip_cs(raw)
    # strip_cs changes lengths; recompute on raw by scanning
    i = 0; n = len(raw)
    while i < n:
        if raw.startswith('//', i): i = raw.find('\n', i); continue
        if raw.startswith('/*', i): i = raw.find('*/', i) + 2; continue
        if raw[i] == '{': break
        i += 1
    head = raw[:i]
    # remove leading comments/blank lines
    lines = head.split('\n')
    while lines and (not lines[0].strip() or lines[0].strip().startswith('//') or lines[0].strip().startswith('/*') or lines[0].strip().startswith('*')):
        lines.pop(0)
    head = '\n'.join(lines).strip()
    head = re.sub(r'^static\s+', '', head)
    return head + ';'

def extern_of(it):
    t = it['text']
    lines = t.split('\n')
    while lines and (not lines[0].strip() or lines[0].strip().startswith('//') or lines[0].strip().startswith('/*') or lines[0].strip().startswith('*')):
        lines.pop(0)
    t = '\n'.join(lines)
    t = re.sub(r'^static\s+', '', t.strip())
    # cut initializer / body
    s = t
    if '=' in s:
        s = s[:s.index('=')].rstrip()
    else:
        s = s.rstrip().rstrip(';').rstrip()
    s = re.sub(r'\s*//.*$', '', s)
    if '{' in s and not s.startswith('struct') :
        pass
    return 'extern ' + s + ';'

def unstatic(text):
    # remove the first 'static ' that begins the declaration (after leading comments)
    out = []; done = False
    for line in text.split('\n'):
        if not done and re.match(r'^static\s', line):
            line = re.sub(r'^static\s+', '', line); done = True
        out.append(line)
    return '\n'.join(out)

def emit(items, out_lines):
    cur = []
    for it in items:
        ctx = it['ctx']
        k = 0
        while k < len(cur) and k < len(ctx) and cur[k] == ctx[k]: k += 1
        # close down to k
        while len(cur) > k:
            top = cur.pop()
            if re.match(r'#\s*(else|elif)', top):
                continue  # the matching #if pop emits #endif
            out_lines.append('#endif\n')
            # popping an #if whose branches were already popped
        # if we popped an else/elif but not its if, that's ok only if next pushes another else
        for d in ctx[k:]:
            out_lines.append(d + '\n'); cur.append(d)
        out_lines.append(it['text'])
    while cur:
        top = cur.pop()
        if re.match(r'#\s*(else|elif)', top): continue
        out_lines.append('#endif\n')

def main():
    plan = json.load(open(sys.argv[1]))
    src = open(plan['src']).read()
    items = items_of(src)
    for it in items: it['cls'] = classify(it)
    funcs = {it['name']: it for it in items if it['cls'] == 'func'}
    owner = {}
    for f, spec in plan['files'].items():
        for fn in spec.get('funcs', []):
            if fn not in funcs: sys.exit('no function %s' % fn)
            owner[fn] = f
    default = plan['default']
    for it in items:
        if it['cls'] == 'func': it['file'] = owner.get(it['name'], default)
    # variables: who uses them
    for it in items:
        if it['cls'] == 'var':
            users = {f['file'] for f in items if f['cls'] == 'func' and it['name'] in refs(f)}
            users |= {v.get('file') for v in items if v['cls'] == 'var' and v is not it and it['name'] in refs(v) and v.get('file')}
            if it['name'] in plan.get('dup_vars', []):
                it['dup_files'] = users; it['file'] = '__dup__'; continue
            pin = plan.get('vars', {}).get(it['name'])
            it['file'] = pin or (users.pop() if len(users) == 1 else default)
            it['users'] = users
    # protos: go with their function, or dropped if function becomes shared
    defined_in = {it['name']: it['file'] for it in items if it['cls'] in ('func', 'var')}
    shared = set()
    for it in items:
        if it['cls'] not in ('func', 'var'): continue
        for r in refs(it):
            if r in defined_in and defined_in[r] not in (it['file'], '__dup__'): shared.add(r)
    # also variables referenced by other variables' initializers in other files
    hdr = []
    hdr.append('// %s -- %s\n' % (plan['header'], plan.get('header_comment', 'internals shared by the modules below')))
    for f, spec in plan['files'].items(): hdr.append('//   %-18s %s\n' % (f, spec.get('comment', '')))
    hdr.append('#pragma once\n')
    # the original file banner (leading // block) moves to the top of the default file
    banner = ''
    if items:
        t0 = items[0]['text']; m0 = re.match(r'^(//[^\n]*\n)+', t0)
        if m0 and re.match(r'^//\s*\S+\.(c|cpp|inc)\s+--', t0):
            banner = re.sub(r'^//\s*\S+\.(c|cpp|inc)\s+--\s*', '', m0.group(0)); items[0]['text'] = t0[m0.end():]
    def tiny0(it):
        if it['cls'] != 'func': return False
        code = [l for l in strip_cs(it['text']).split('\n') if l.strip()]
        return re.search(r'\binline\b', code[0]) is not None or len(code) <= 3
    while True:  # whatever a header inline uses must be visible from the header too
        extra = set()
        for it in items:
            if it['cls'] == 'func' and it['name'] in shared and tiny0(it):
                extra |= {r for r in refs(it) if r in defined_in and r != it['name']}
        if extra <= shared: break
        shared |= extra
    # macros/types used by exactly one file move into that file
    def names_of(it):
        st = strip_cs(it['text'])
        if it['cls'] == 'macro':
            m = re.search(r'#\s*define\s+(\w+)', st); return {m.group(1)} if m else set()
        if it['cls'] == 'type':
            ids = [x for x in IDENT.findall(st.split('}')[-1]) if x not in KEYW]
            tag = re.match(r'\s*(?:typedef\s+)?(?:struct|enum|union)\s+(\w+)', st)
            out = set(ids[-1:]);
            if tag: out.add(tag.group(1))
            if '{' in st and re.search(r'\benum\b', st):  # enumerators
                body = st[st.index('{') + 1:st.rindex('}')]
                out |= {re.match(r'\s*(\w+)', p).group(1) for p in body.split(',') if re.match(r'\s*\w', p)}
            return out
        return set()
    hdr_items = [it for it in items if it['cls'] in ('macro', 'type')]
    for it in hdr_items: it['names'] = names_of(it); it['home'] = None
    changed = True
    while changed:
        changed = False
        for it in hdr_items:
            if it['home'] is not None or not it['names']: continue
            users = set()
            for f in items:
                if f['cls'] not in ('func', 'var'): continue
                if f['name'] in shared:
                    decl = f['text'] if tiny0(f) else (f['text'].split('{')[0] if f['cls'] == 'func' else f['text'].split('=')[0])
                    if it['names'] & set(IDENT.findall(strip_cs(decl))): users.add('__hdr__'); continue
                if it['names'] & refs(f): users.add(f['file'])
            hdr_users = [h for h in hdr_items if h is not it and it['names'] & refs(h)]
            hfiles = {h['home'] for h in hdr_users}
            if any(h['home'] is None for h in hdr_users): continue
            allf = users | hfiles
            if not allf:
                print('UNUSED:', ' '.join(sorted(it['names']))); it['home'] = plan['default']; changed = True
            elif len(allf) == 1 and '__hdr__' not in allf:
                it['home'] = allf.pop(); changed = True
    local_pp = {}
    for it in hdr_items:
        if it['home']: local_pp.setdefault(it['home'], []).append(it)
    hitems = []
    for it in items:
        if it['cls'] in ('macro', 'type') and it.get('home'): continue
        if it['cls'] in ('include', 'macro', 'type'): hitems.append(it)
        elif it['cls'] == 'loose' and it['text'].strip(): hitems.append(it)
    lines = []
    emit(hitems, lines)
    hdr += lines
    hdr.append('\n// shared between the modules (were file-static before the split)\n')
    shared_items = [it for it in items if it['cls'] in ('func', 'var') and it['name'] in shared]
    decl_items = []
    def tiny(it):
        if it['cls'] != 'func': return False
        code = [l for l in strip_cs(it['text']).split('\n') if l.strip()]
        return re.search(r'\binline\b', code[0]) is not None or len(code) <= 3
    pub = ''.join(open(p).read() for p in plan.get('public', []))
    pub_names = set(IDENT.findall(strip_cs(pub)))
    for it in shared_items:
        was_static = re.match(r'^\s*static\b', strip_cs(it['text']).lstrip()) is not None
        if not was_static and it['name'] in pub_names: continue  # already in the public header
        if tiny(it):
            t = it['text']
            if not re.search(r'\binline\b', strip_cs(t).split('{')[0]):
                t = re.sub(r'^static\s+', 'static inline ', t, count=1, flags=re.M)
            it['in_header'] = True
            decl_items.append({'text': t if t.endswith('\n') else t + '\n', 'ctx': it['ctx']}); continue
        d = extern_of(it) if it['cls'] == 'var' else proto_of(it)
        if it['cls'] == 'func' and re.match(r'^inline\b', d): pass
        decl_items.append({'text': d + '\n', 'ctx': it['ctx']})
    lines = []; emit(decl_items, lines); hdr += lines
    os.makedirs(plan['dir'], exist_ok=True)
    # give module-shared (formerly static, non-inline) functions a prefix so they can't clash at link time
    pfx = plan.get('prefix', '')
    ren = sorted({it['name'] for it in shared_items if pfx and it['cls'] == 'func' and not it.get('in_header')
                  and re.match(r'^\s*static\b', strip_cs(it['text']).lstrip())}, key=len, reverse=True)
    seg_re = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', re.S)
    def rename(t):
        if not ren: return t
        pat = re.compile(r'(?<![\w.>])(%s)\b' % '|'.join(map(re.escape, ren)))
        out = []; last = 0
        for m in seg_re.finditer(t):   # leave comments and string literals alone
            out.append(pat.sub(lambda k: pfx + k.group(1), t[last:m.start()])); out.append(m.group(0)); last = m.end()
        out.append(pat.sub(lambda k: pfx + k.group(1), t[last:]))
        return ''.join(out)
    os.makedirs(plan['dir'], exist_ok=True)
    open(os.path.join(plan['dir'], plan['header']), 'w').write(rename(re.sub(r'\n{3,}', '\n\n', ''.join(hdr))))
    for f, spec in plan['files'].items():
        mine = [{'text': it['text'], 'ctx': it['ctx']} for it in local_pp.get(f, [])]
        mine += [{'text': it['text'], 'ctx': it['ctx']} for it in items if it.get('file') == '__dup__' and f in it.get('dup_files', ())]
        for it in items:
            if it['cls'] in ('func', 'var') and it['file'] == f and not it.get('in_header'):
                t = it['text']
                if it['name'] in shared: t = unstatic(t)
                mine.append({'text': t, 'ctx': it['ctx']})
            elif it['cls'] == 'proto' and defined_in.get(it['name']) == f and it['name'] not in shared:
                mine.append({'text': it['text'], 'ctx': it['ctx']})
            elif it['cls'] == 'proto' and it['name'] not in defined_in and f == default:
                mine.append({'text': it['text'], 'ctx': it['ctx']})
        if f == plan['default'] and banner:
            out = ['// %s -- %s' % (f, banner)]
            if spec.get('comment'): out.append('// (split: %s)\n' % spec['comment'])
            out.append('#include "%s"\n' % plan['header'])
        else:
            out = ['// %s -- %s\n' % (f, spec.get('comment', '')), '#include "%s"\n' % plan['header']]
        body = []; emit(mine, body)
        txt = re.sub(r'\n{3,}', '\n\n', ''.join(out + ['\n'] + body))
        open(os.path.join(plan['dir'], f), 'w').write(rename(txt))
    # report
    for f in plan['files']:
        p = os.path.join(plan['dir'], f)
        print('%5d %s' % (sum(1 for _ in open(p)), p))
    print('%5d %s' % (sum(1 for _ in open(os.path.join(plan['dir'], plan['header']))), plan['header']))
    print('shared:', ' '.join(sorted(shared)))

if __name__ == '__main__':
    main()
