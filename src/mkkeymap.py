#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Make jornada.bkeymap for loadkmap out of the default keymap of the kernel.

  mkkeymap.py .../drivers/tty/vt/defkeymap.c_shipped jornada.bkeymap

- Fn + 3 and 4 (the keyboard driver sends AltGr) are the pound and the euro sign.
- Alt + Shift switches to a Ukrainian layout and back. It is the ShiftL lock of the
  console: with it on, the tables from 16 up are used. There are no keys for [ and ],
  so х is on the backslash key, next to з, and ї and ґ are on Fn + і and г.
"""
import re, struct, sys

SHIFT, ALTGR, CTRL, ALT, UKR = 1, 2, 4, 8, 16
K_SHIFTL_LOCK = 0x0a04
LSHIFT, RSHIFT, LALT = 42, 54, 56
ROWS = ((2, '1234567890-='), (16, 'qwertyuiop[]'), (30, "asdfghjkl;'`"), (43, '\\zxcvbnm,./'))
CODE = {c: first + i for first, keys in ROWS for i, c in enumerate(keys)}
LETTERS = [CODE[c] for c in 'qwertyuiopasdfghjklzxcvbnm']

def uni(c):
    return ord(c) ^ 0xf000          # a Unicode character, as KDSKBENT wants it

src = open(sys.argv[1]).read()
def table(name):
    body = re.search(r'\b%s\[NR_KEYS\] = \{(.*?)\};' % name, src, re.S).group(1)
    return [int(x, 16) ^ 0xf000 for x in re.findall(r'0x[0-9a-f]+', body)][:128]

maps = {0: table('plain_map'), SHIFT: table('shift_map'), ALTGR: table('altgr_map'),
        CTRL: table('ctrl_map'), SHIFT | CTRL: table('shift_ctrl_map'),
        ALT: table('alt_map'), CTRL | ALT: table('ctrl_alt_map')}
maps[ALTGR | SHIFT] = list(maps[ALTGR])

# Fn + a letter is the letter, unless it has something of its own
for k in LETTERS:
    maps[ALTGR][k], maps[ALTGR | SHIFT][k] = maps[0][k], maps[SHIFT][k]
for m in ALTGR, ALTGR | SHIFT:
    maps[m][CODE['3']], maps[m][CODE['4']] = uni('£'), uni('€')

# either of Alt and Shift may come first
maps[SHIFT][LALT] = K_SHIFTL_LOCK
maps[ALT][LSHIFT] = maps[ALT][RSHIFT] = K_SHIFTL_LOCK

for m in list(maps):
    maps[m | UKR] = list(maps[m])
LAYOUT = (("qwertyuiop[]asdfghjkl;'`\\zxcvbnm,./",
           "йцукенгшщзхїфівапролджє'хячсмитьбю.",
           "ЙЦУКЕНГШЩЗХЇФІВАПРОЛДЖЄ~ХЯЧСМИТЬБЮ,"),
          ('1234567890-=', '1234567890-=', '!"№;%:?*()_+'))
for keys, plain, shift in LAYOUT:
    for c, p, s in zip(keys, plain, shift, strict=True):
        for m in 0, ALTGR:
            if m and CODE[c] not in LETTERS:
                continue
            maps[UKR | m][CODE[c]], maps[UKR | m | SHIFT][CODE[c]] = uni(p), uni(s)
for c, p, s in (('s', 'ї', 'Ї'), ('u', 'ґ', 'Ґ')):
    maps[UKR | ALTGR][CODE[c]], maps[UKR | ALTGR | SHIFT][CODE[c]] = uni(p), uni(s)

with open(sys.argv[2], 'wb') as out:
    out.write(b'bkeymap' + bytes(i in maps for i in range(256)))
    for m in sorted(maps):
        out.write(struct.pack('<128H', *maps[m]))
