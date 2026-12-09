#!/bin/sh
# Rebuilds the Termux binary (generated/src/tttrecomp); its objects are also what build_apk.py links into libmain.so.
# The Makefile does not track the .inc files: pass the objects to rebuild (default window.o), e.g. sh mk_termux.sh window.o gpu.o
cd "$(dirname "$0")/../generated/src" || exit 1
if [ "$1" = all ]; then rm -f *.o; else rm -f ${@:-window.o}; fi
# PGO: with a recorded profile every object uses it (rebuild with "all" after adding or removing it)
P=""; [ -f ../pgo.profdata ] && P="-fprofile-use=$(cd .. && pwd)/pgo.profdata -mllvm -pgso=false"
F="-O2 -std=c++17 -fno-strict-aliasing -w -fno-emulated-tls -I../../runtime -I. -DTTT_SDL=1 -DTTT_CURL=1 $(pkg-config --cflags sdl2) $P"
L="$(pkg-config --libs sdl2) -lcurl -lpthread -landroid-execinfo"
make tttrecomp CXXFLAGS="$F" RTFLAGS="$F" LIBS="$L" -j2 2>&1 | grep -E "error|Error" ; ls -la tttrecomp | awk '{print $6, $7, $8}'
