#!/bin/sh
# What Wine tells session/idle-watch.c of SetThreadExecutionState and PowerSetRequest, on an X
# display of its own (Xvfb):
# tests/awake-state.sh WINE EXECUTION_STATE_OR_POWER_REQUEST_EXE IDLE_WATCH X_IDLE
# In the session the property says what is held and X's idle time goes on; elsewhere, and in a
# session without idle-watch, the idle time starts again.
wine=$1 program=$2 watch=$3 idle=$4 failures=0
check() { if eval "$2"; then echo "ok: $1"; else echo "FAIL: $1"; failures=$((failures + 1)); fi; }
awake() { xprop -root _YESTERDESK_NT_AWAKE | sed 's/.*= [0-9]*, //'; }
seconds() { "$idle" 1 1 | sed 's/0://; s/\..*//'; }
export YESTERDESK_NT_EXTERNAL_SHELL=1
"$wine" explorer /desktop=root,640x480 cmd /c exit 2>/dev/null
mkfifo /tmp/awake.$$; "$watch" < /tmp/awake.$$ > /dev/null & exec 3> /tmp/awake.$$; rm /tmp/awake.$$
sleep 1
"$wine" "$program" hold 4 > /dev/null & sleep 7
check "the thread ended: nothing is held" '[ "$(awake | cut -d, -f1)" = 0 ]'
wait $!
"$wine" "$program" hold 20 > /dev/null & program_pid=$!; sleep 7
check "the display is held" '[ "$(awake)" = "2, 2" ]'
check "X's idle time goes on ($(seconds) s)" '[ $(seconds) -ge 6 ]'
kill -9 $program_pid; pkill -9 -f "hold 20"; sleep 1
check "a killed program holds nothing" '[ "$(awake | cut -d, -f1)" = 0 ]'
"$wine" "$program" once > /dev/null; sleep .5
check "once: the system" '[ "$(awake)" = "0, 1" ]'
exec 3>&-; sleep 5
"$wine" "$program" once > /dev/null; sleep .5
check "without idle-watch X's idle time starts again ($(seconds) s)" '[ $(seconds) -le 3 ]'
echo "$failures failures"
[ $failures = 0 ]
