#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Make jornada.bkeymap for loadkmap: the AltGr table of the kernel with the pound and
the euro sign on 3 and 4, where the keyboard driver sends Fn + 3 and Fn + 4.

  mkkeymap.py .../drivers/tty/vt/defkeymap.c_shipped jornada.bkeymap
"""
import re, struct, sys
src, out = sys.argv[1:3]
ALTGR, KEY_3, KEY_4 = 2, 4, 5
body = re.search(r'altgr_map\[NR_KEYS\] = \{(.*?)\};', open(src).read(), re.S).group(1)
keys = [int(x, 16) ^ 0xf000 for x in re.findall(r'0x[0-9a-f]+', body)]
assert len(keys) >= 128
keys = keys[:128]
keys[KEY_3] = 0x00a3 ^ 0xf000        # a Unicode character, as the kernel wants it
keys[KEY_4] = 0x20ac ^ 0xf000
flags = bytes(i == ALTGR for i in range(256))
open(out, 'wb').write(b'bkeymap' + flags + struct.pack('<128H', *keys))
