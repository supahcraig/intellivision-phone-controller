#!/bin/bash
# intellivision-phone-controller: tell the phone server which Intellivision game RetroPie just started.
# RetroPie runs this as: runcommand-onstart.sh <system> <emulator> <rom path> <command>
if [ "$1" = "intellivision" ]; then printf '%s\n' "$3" > /dev/shm/intv-phone-game; fi
