#!/bin/bash
export LC_ALL=C.UTF-8  # file names outside ASCII
# in the run container, WINE and WINEPREFIX set: run.sh EXEDIR [test ...]
# N: is a connected network drive (a dosdevices link, no server), Y: only a remembered one.
dir=$1; shift
mkdir -p "$WINEPREFIX/dosdevices/unc/server/share"; ln -sfn unc/server/share "$WINEPREFIX/dosdevices/n:"
long=unc/server/$(printf 'a%.0s' {1..200})/$(printf 'b%.0s' {1..200})
mkdir -p "$WINEPREFIX/dosdevices/$long"; ln -sfn $long "$WINEPREFIX/dosdevices/o:"  # a long name
$WINE reg add 'HKLM\Software\Wine\Drives' /v O: /d network /f >/dev/null 2>&1
$WINE reg add 'HKLM\Software\Wine\Drives' /v N: /d network /f >/dev/null 2>&1
$WINE reg add 'HKCU\Network\Y' /v RemotePath /d '\\server\other' /f >/dev/null 2>&1
${WINE%wine}server/wineserver -k; ${WINE%wine}server/wineserver -w
# XP's session: its server keeps access lists.
export YESTERDESK_NT_EXTERNAL_SHELL=1
$WINE cmd /c exit 2>/dev/null
for t in ${@:-mpr advapi namespace system}; do for b in 32 64; do timeout 60 $WINE $dir/$t$b.exe 2>/dev/null | tr -d '\r'; done; done
