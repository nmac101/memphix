#!/bin/bash
# in the build container: build.sh OUTDIR [test ...]; each test for 32 and 64 bits
cd "$(dirname "$0")"; out=$1; shift; mkdir -p $out
libs="-lmpr -ladvapi32 -lsetupapi -lcfgmgr32 -lnetapi32 -lwinmm -liphlpapi -lws2_32 -lwinspool -lole32 -lshell32 -lpowrprof -luserenv -lwtsapi32 -lgdi32"
for t in ${@:-$(ls *.c | sed 's/\.c//')}; do for a in i686:32 x86_64:64; do
  ${a%:*}-w64-mingw32-gcc -O1 -Wall -Wno-unused-parameter -Wno-format -o $out/$t${a#*:}.exe $t.c $libs || echo "BUILD FAILED $t"; done; done
