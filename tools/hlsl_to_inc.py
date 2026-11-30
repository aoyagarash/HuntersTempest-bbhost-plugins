# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Aoyagarash
"""Regenerates src/ground/ht_gw_leaf_fn.inc and src/ground/geometry_text.inc from their .hlsl sources.
The .inc files hold the HLSL text as C string literals (one literal per line); the two SPDX comment lines
at the top of each .hlsl are not part of the text. geometry_text.inc starts with one #define line.
usage: python tools/hlsl_to_inc.py   (run from the repository root)"""
import os, re

GEN = {'ht_gw_leaf_fn': ('ht_gw_leaf_fn.hlsl', ''), 'geometry_text': ('geometry.hlsl', '#define HT_UPPER_CATHEDRAL 1\n')}
HDR = ('// SPDX-License-Identifier: GPL-3.0-or-later\n', '// Copyright (C) 2026 Aoyagarash\n')
G = os.path.join('src', 'ground')

for name, (hlsl, prefix) in GEN.items():
    lines = open(os.path.join(G, hlsl), encoding='ascii').read().splitlines(True)
    while lines and lines[0] in HDR:
        lines.pop(0)
    lines = prefix.splitlines(True) + lines
    inc = os.path.join(G, name + '.inc')
    cur = open(inc, encoding='ascii').read()
    head = cur[:cur.index('*/') + 3] if cur.startswith('/*') else ''
    rest = cur[len(head):]
    m = re.search(r'^[ \t]*"', rest, re.M)
    pre = rest[:m.start()] if m else ''
    t = re.search(r'"[^"\n]*\n?([^"]*)$', rest)
    post = t.group(1) if t else ''
    ind = re.match(r'[ \t]*', rest[m.start():]).group(0) if m else '    '
    body = ''.join(ind + '"' + l.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n') + '"\n' for l in lines)
    open(inc, 'w', encoding='ascii', newline='\n').write(head + pre + body + post)
    print('wrote', inc)
