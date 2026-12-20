#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Make jornada.psf: the Pearl 8x8 font of the kernel with Cyrillic, eighths of a
block and a few signs in place of rare CP437 characters.

  mkfont.py .../lib/fonts/font_pearl_8x8.c jornada.psf [tall]
"""
import re,sys
pearl,out=sys.argv[1:3]
g=[int(x,16) for x in re.findall(r'^\s*(0x[0-9a-f]{2}),',open(pearl).read(),re.M|re.I)]
assert len(g)==2048,len(g)
F=[bytes(g[i*8:i*8+8]) for i in range(256)]
low='\0☺☻♥♦♣♠•◘○◙♂♀♪♫☼►◄↕‼¶§▬↨↑↓→←∟↔▲▼'
U=[[low[i]] if i<32 else [bytes([i]).decode('cp437')] for i in range(256)]; U[0]=[]; U[127]=['⌂']
# Cyrillic from UniCyr_8x8 of the kbd project (GPL-2.0-or-later), a byte per row
C={l[0]:bytes.fromhex(l[2:]) for l in """\
Б fe66607c6666fc00
Г fe6660606060f000
Д 1e3666666666ffc3
Ж d6d67c387cd6d600
З 7cc6063c06c67c00
И c6c6cedef6e6c600
Й 38c6cedef6e6c600
Л 1e3666666666c600
П fec6c6c6c6c6c600
У c6c6c67e06c67c00
Ф 7cd6d6d67c103800
Ц ccccccccccccfe06
Ч c6c6c67e06060600
Ш d6d6d6d6d6d6fe00
Щ d6d6d6d6d6d6ff03
Ь f060607c66667c00
Ю dcd6d6f6d6d6dc00
Я 7ec6c6c67e66c600
Є 3c66c0f8c0663c00
Ї 4878303030307800
Ґ 02fe60606060f000
Ъ f0f0b03c36363c00
Ы c6c6c6f6dedef600
Э 788c063e068c7800
Ё 6cfe62786062fe00
б 067cc07cc6c67c00
в 0000fc667c66fc00
г 0000fe666060f000
д 00003c6c6c6cfec6
ж 0000d67c387cd600
з 00007cc61cc67c00
и 0000c6cedef6e600
й 0038c6cedef6e600
к 0000e66c786ce600
л 00003e666666e600
м 0000c6fefed6c600
н 0000c6c6fec6c600
п 0000fec6c6c6c600
т 00007e5a18183c00
ф 00007cd6d67c1038
ц 0000ccccccccfe06
ч 0000c6c67e060600
ш 0000d6d6d6d6fe00
щ 0000d6d6d6d6ff03
ь 0000f0607c66fc00
ю 0000dcd6f6d6dc00
я 00007ec67e66c600
є 00003e6378633e00
ї cc00703030307800
ґ 0002fe606060f000
ъ 0000f0b03c363c00
ы 0000c6c6f6def600
э 00007cc61ec67c00
ё 6c007cc6fec07c00""".split("\n")}
same=dict(zip('АВСЕНІЈКМОРЅТХасеіјорѕху','ABCEHIJKMOPSTXaceijopsxy'))
new={}
for ch in 'БГДЖЗИЙЛПУФЦЧШЩЬЮЯЄЇҐЪЫЭЁбвгджзийклмнптфцчшщьюяєїґъыэё':
    new[ch]=C[ch]
def rows(*r): return bytes(int(x.replace('.','0').replace('#','1'),2) for x in r)
for k,ch in enumerate('▁▂▃',1): new[ch]=bytes(8-k)+b'\xff'*k
for k,ch in enumerate('▅▆▇',5): new[ch]=bytes(8-k)+b'\xff'*k
new['▸']=rows('........','.#......','.###....','.#####..','.###....','.#......','........','........')
new['▶']=rows('.#......','.###....','.#####..','.#######','.#####..','.###....','.#......','........')
new['●']=rows('........','..####..','.######.','.######.','.######.','.######.','..####..','........')
new['━']=rows('........','........','........','########','########','........','........','........')
new['€']=rows('..#####.','.##...#.','#####...','.##.....','####....','.##...#.','..#####.','........')
new['—']=rows('........','........','........','.######.','........','........','........','........')
keep=set('äöüÄÖÜßéñÉ£°±≤≥π·²µ■»«¿')
free=[i for i in range(255) if i>=128 and U[i][0] not in keep and not 0xb0<=i<=0xdf]+[1,2,5,6,8,10,11,12,13,15]
print(len(new),'new glyphs,',len(free),'free places'); assert len(new)<=len(free)
for ch,i in zip(new,free): F[i]=new[ch]; U[i]=[ch]
where={c:i for i,u in enumerate(U) for c in u}
for c,l in same.items(): U[ord(l)].append(c)
for c,l in {'’':"'",'‘':"'",'ʼ':"'",'“':'"','”':'"','„':'"','–':'-','…':'.','−':'-','\u00a0':' ','№':'#'}.items(): U[ord(l)].append(c)
U[where['─']]+=['—'] if '—' not in where else []
if len(sys.argv)>3:             # a row more above and below: 24 lines instead of 30
    for i,u in enumerate(U):
        c=ord(u[0]) if u else 0
        if 0x2581<=c<=0x2588: h=((c-0x2580)*10+4)//8; F[i]=bytes(10-h)+b'\xff'*h
        elif 0x2591<=c<=0x2593: F[i]=F[i][1:2]+F[i]+F[i][:1]
        elif 0x2500<=c<=0x259f: F[i]=F[i][:1]+F[i]+F[i][7:]
        else: F[i]=b'\0'+F[i]+b'\0'
b=bytes((0x36,4,2,len(F[0])))+b''.join(F)+b''.join(''.join(u).encode('utf-16le')+b'\xff\xff' for u in U)
open(out,'wb').write(b)
