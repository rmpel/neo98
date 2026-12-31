#!/usr/bin/env python3
"""Writes simple.inc for neont4.c: the functions of table.txt, forward.txt and absent.txt."""
import sys
from pathlib import Path
out = []
for line in open(sys.argv[1]):
    line = line.split('#')[0].split()
    if not line: continue
    _, name, args, *rest = line
    mode = rest[0] if rest else 'i'
    assert name.endswith('W'), name
    pars = ', '.join(f'U a{i}' for i in range(len(args)))
    body, call, after, free = [], [], [], []
    for i, k in enumerate(args):
        if k in 'so':
            body.append(f'char *t{i} = Narrow{"Object" if k == "o" else ""}((const W *)a{i});'); call.append(f't{i}'); free.append(f'Drop(t{i});')
        elif k in 'bp':
            size = '260' if k == 'p' else f'a{i-1}' if args[i-1:i] == 'N' else f'a{i+1}'
            body.append(f'char *t{i} = a{i} ? Take({size} + 1) : 0;'); call.append(f't{i}')
            how = f'WideList((W *)a{i}, t{i}, {size}, r)' if mode == 'm' else f'WideCopy((W *)a{i}, t{i}, {size})'
            good = {'c': f'r && r < {size} + 1', 'E': '!r', 'm': '1'}.get(mode, 'r')
            after.append(f'if (t{i} && {size} && ({good})) {how};'); free.append(f'Drop(t{i});')
        else: call.append(f'a{i}')
    ansi = name[:-1] + 'A'
    cast = 'U (WINAPI *)(' + ', '.join('U' for _ in args) + ')'
    call = ', '.join(f'(U){c}' for c in call)
    out.append(f'U WINAPI N_{name}({pars})\n{{\n    ' + '\n    '.join(body + [f'const U r = (({cast})Plain({ansi}))({call});'] + after +
               (['const U e = GetLastError();'] + free + ['SetLastError(e);'] if free else []) + ['return r;']) + '\n}\n')
here = Path(sys.argv[1]).parent
def lines(name):
    for line in open(here / name):
        if line.split('#')[0].split(): yield line.split('#')[0].split()
written = ''.join((here / name).read_text() for name in ('neont4.c', 'nt4.h', 'nt5.h'))
for name, target, count, mode in lines('forward.txt'):
    pars = ', '.join(f'U a{i}' for i in range(int(count))); args = ', '.join(f'a{i}' for i in range(int(count)))
    types = ', '.join('U' for _ in range(int(count)))
    call = f'(({"void" if mode == "t" else "U"} (WINAPI *)({types}))Plain({target}))({args})'
    out.append(f'U WINAPI {target}({types});\nU WINAPI N_{name}({pars})\n{{\n    ' +
               {'r': f'return {call};', 'b': f'return Passed({call});', 't': f'{call};\n    return TRUE;'}[mode] + '\n}\n')
for dll, name, count in lines('absent.txt'):
    if f'N_{name}(' in written: continue
    pars = ', '.join(f'U a{i}' for i in range(int(count))) or 'void'
    used = ' '.join(f'(void)a{i};' for i in range(int(count)))
    out.append(f'U WINAPI N_{name}({pars}) {{ {used} SetLastError(ERROR_CALL_NOT_IMPLEMENTED); return {dict(ADVAPI32="0xc0000002", ERROR="ERROR_CALL_NOT_IMPLEMENTED").get(dll, 0)}; }}\n')
open(sys.argv[2], 'w').write('\n'.join(out))
