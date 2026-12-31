#!/bin/sh
# The door's key and answers in the Wine that Calypso for Linux brings along (tools/linux/licenses/Wine.txt says which): no Wine of the PC, no window, a Windows folder of its own that goes away again.
#   sh wine.sh <folder of that Wine, with bin/wine> <door_test.exe, as door_test.py builds it>
set -e; W=$1; T=$(mktemp -d); cp "$2" "$T/door_test.exe"; cd "$T"; export WINEPREFIX="$T/pre" WINEDEBUG=-all DISPLAY= WINEDLLOVERRIDES="mscoree,mshtml="; "$W/bin/wine" --version; r=0; "$W/bin/wine" door_test.exe || r=$?; "$W/bin/wineserver" -w; cd /; rm -r "$T"; exit $r
