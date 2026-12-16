#!/usr/bin/env python3
"""Run a shell command on the Jornada over the serial console and print its output.

Usage: jcmd.py [-b BAUD] [-t TIMEOUT] 'command'
Everything received is also appended to console.log next to this script.
"""
import argparse, os, re, sys, termios, time, select

ap = argparse.ArgumentParser()
ap.add_argument('-b', '--baud', type=int, default=115200)
ap.add_argument('-t', '--timeout', type=float, default=60)
ap.add_argument('-d', '--dev', default='/dev/ttyUSB0')
ap.add_argument('-r', '--raw', action='store_true', help='print everything received')
ap.add_argument('cmd')
a = ap.parse_args()

B = {9600: termios.B9600, 19200: termios.B19200, 38400: termios.B38400,
     57600: termios.B57600, 115200: termios.B115200}[a.baud]
fd = os.open(a.dev, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
t = termios.tcgetattr(fd)
t[0] = 0                                   # iflag
t[1] = 0                                   # oflag
t[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
t[3] = 0                                   # lflag: raw
t[4] = t[5] = B
termios.tcsetattr(fd, termios.TCSANOW, t)
termios.tcflush(fd, termios.TCIFLUSH)

log = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'console.log'), 'ab')
marker = 'JEND%d' % int(time.time())
# echo of the marker is split by quotes so only the real output matches
os.write(fd, b'\x15'); time.sleep(0.05)       # Ctrl-U: drop any half-typed input
line = a.cmd + "; echo '" + marker[:2] + "''" + marker[2:] + "'\n"
for ch in line.encode():
    os.write(fd, bytes([ch]))
    time.sleep(0.002)

buf = b''
end = time.time() + a.timeout
while time.time() < end:
    r, _, _ = select.select([fd], [], [], 0.5)
    if r:
        d = os.read(fd, 4096)
        buf += d
        log.write(d); log.flush()
        if marker.encode() in buf or re.search(rb'J?E?N?D?\d{6,}\r?\n[^\n]*# $', buf):
            # wait a moment for the prompt
            time.sleep(0.3)
            try:
                d = os.read(fd, 4096); buf += d; log.write(d)
            except BlockingIOError:
                pass
            break
else:
    print('[timeout]', file=sys.stderr)

out = buf.replace(b'\r', b'').decode('latin-1')
if not a.raw:
    # keep only the command's output: after the echoed command line, before the marker
    echo_end = out.find("ND%s'\n" % marker[4:])
    if echo_end >= 0:
        out = out[echo_end + len(marker):]
    m = out.rfind(marker)
    if m >= 0:
        out = out[:m]
sys.stdout.write(out)
