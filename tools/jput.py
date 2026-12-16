#!/usr/bin/env python3
"""Upload a file to the Jornada over the serial console (base64 + md5 check).

Usage: jput.py LOCAL_FILE REMOTE_PATH [-b BAUD]
"""
import argparse, base64, hashlib, os, subprocess, sys, termios, time, select

ap = argparse.ArgumentParser()
ap.add_argument('src')
ap.add_argument('dst')
ap.add_argument('-b', '--baud', type=int, default=115200)
ap.add_argument('-d', '--dev', default='/dev/ttyUSB0')
a = ap.parse_args()

data = open(a.src, 'rb').read()
md5 = hashlib.md5(data).hexdigest()
B = {19200: termios.B19200, 115200: termios.B115200}[a.baud]
fd = os.open(a.dev, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
t = termios.tcgetattr(fd)
t[0] = t[1] = t[3] = 0
t[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
t[4] = t[5] = B
termios.tcsetattr(fd, termios.TCSANOW, t)

def drain(wait=0.05):
    end = time.time() + wait
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], 0.02)
        if r:
            try:
                os.read(fd, 65536)
            except BlockingIOError:
                pass

def send(s):
    os.write(fd, s.encode())

send('\x15stty -echo; cat > %s.b64tmp\n' % a.dst)
drain(0.5)
b64 = base64.b64encode(data).decode()
lines = [b64[i:i + 76] for i in range(0, len(b64), 76)]
t0 = time.time()
for n, line in enumerate(lines):
    send(line + '\n')
    drain(0.012)
    if n % 200 == 0:
        print('\r%d/%d lines' % (n, len(lines)), end='', file=sys.stderr)
send('\x04')
drain(0.5)
print('\rsent %d bytes in %.1fs' % (len(data), time.time() - t0), file=sys.stderr)
os.close(fd)

here = os.path.dirname(os.path.abspath(__file__))
cmd = 'stty echo; base64 -d %s.b64tmp > %s && rm %s.b64tmp && chmod +x %s; md5sum %s' % (a.dst, a.dst, a.dst, a.dst, a.dst)
out = subprocess.run([sys.executable, os.path.join(here, 'jcmd.py'), '-t', '30', cmd],
                     capture_output=True, text=True).stdout
ok = md5 in out
print(out.strip())
print('md5 %s: %s' % ('OK' if ok else 'MISMATCH', md5))
sys.exit(0 if ok else 1)
