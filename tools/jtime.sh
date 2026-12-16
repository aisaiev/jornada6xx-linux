#!/bin/bash
# Set the Jornada's system clock and RTC from this PC over the serial console.
# Usage: ./jtime.sh [-b BAUD]   (default 115200)
cd "$(dirname "$0")"
now=$(date -u +'%Y-%m-%d %H:%M:%S')
python3 jcmd.py "$@" -t 15 "date -u -s '$now' >/dev/null && hwclock -w -u && hwclock -r -u" 
