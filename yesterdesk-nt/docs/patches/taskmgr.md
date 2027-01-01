# taskmgr: Task Manager

These patches make the Windows Task Manager show Linux processes, applications and users.

## `win32u-external-maximized-popup-menu`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: when a WS_POPUP window that has a menu is maximized, win32u does not shift the window up by the menu height.

Before: the Task Manager title bar was hidden above the top of the screen. On restore, a small window appeared at the top left for a moment.

Evidence: measured on XP and Windows 7. `tests/task-manager.c`.

## `ntdll-external-linux-processes`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

ntdll, wow64: ntdll and wow64 list and terminate Linux processes.

- A private information class, `SystemWineUnixProcessInformation`, returns what is in `/proc`, except the Wine processes of this session and kernel threads.
- Termination uses SIGKILL.
- The target is identified by process number and start time. If the number has been reused, nothing happens.
- ntdll refuses to terminate processes that the session needs (wineserver, the window manager (WM), the X server and so on).

## `taskmgr-linux-processes-and-layout`

Scope: always (Linux processes and the Windows 7 white background apply to the external shell)

taskmgr (used with the ReactOS shell; other shells use the Windows one): taskmgr lists Linux processes.

- Clicking a column sorts the list.
- The selected process stays selected after an update.
- "Show processes from all users", user names, "End Process Tree" and "Go To Process" work.
- Pages fill the whole inside of the tab, which removes the white border. Under the Windows 7 shell, the background is white, the same as the real one.
- Graphs are redrawn to fit the window size.

## `ntdll-external-windows-task-manager`

Scope: external shell (the list applies to `taskmgr.exe` only)

ntdll: when the Windows Task Manager (a `taskmgr.exe` that is not Wine's) asks for processes, ntdll also lists the Linux processes of `ntdll-external-linux-processes`.

- The process number is the Linux number. When it collides with a Windows process, ntdll adds 0x40000000.
- Processes of other users are in session 0, and appear with "Show processes from all users".
- A handle opened with that number supports query and termination (under the rules of `ntdll-external-linux-processes`).
- ntdll returns the following from `/proc`: private working set, kernel memory, system cache, cached and free memory (`SystemSuperfetchInformation`), and the computer boot time.

Evidence: `tests/task-manager-windows.c`.

## `pcwum-processor-counters`

Scope: always

pcwum: pcwum provides the per-CPU (central processing unit) usage counters ("Processor Information") that the Windows 7 Task Manager reads.

- The data layout was matched by recording the calls on Windows 7 SP1 (Service Pack 1).

Before: the DLL (dynamic-link library) was missing, and Task Manager did not start.

## `winsta-utildll-wtsapi32-users`

Scope: always (disconnect and log off apply to the external shell)

winsta, utildll, wtsapi32: these DLLs provide the user names of processes and sessions.

- For a Linux process, the name is the current user's own for their processes, SYSTEM for root, and otherwise that account or LOCAL SERVICE.
- "Disconnect" on the "Users" tab of Windows 7 locks the screen. "Log off" logs off.

Before: the functions were stubs, and the names were empty.

## `iphlpapi-nsiproxy-connection-names`

Scope: always

iphlpapi, nsiproxy: iphlpapi and nsiproxy provide network connection names (`NhGetInterfaceNameFromDeviceGuid`) and wireless link speed.

Before: the XP Task Manager crashed on the "Networking" tab.

## `user32-external-win7-button-base-class`

Scope: Windows 7 shell

user32: when a Windows 7 program creates a class derived from Button, `GetClassInfo` also returns the same button that windows get (`comctl32-external-themed-shell-controls`).

Before: `GetClassInfo` returned the button of the Windows 7 Common Controls, and the program crashed while creating the window (the Task Manager frame).

Evidence: `tests/button-base-class.c`.

## `taskmgr-linux-window-process`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u, ntdll, taskmgr: when the Windows Task Manager asks for the process of a Linux window (a proxy.exe frame), it gets the Linux process number in the frame property `YesterDeskNtUnixPid`, not proxy.exe.

- "Go To Process" selects that application.
- "End Process" does not terminate proxy.exe.
- The Wine taskmgr selects the process with the same property.

## `ntdll-external-linux-process-priority`

Scope: external shell (`taskmgr.exe` that is not Wine's only)

ntdll: the Windows Task Manager shows the priority of the Linux processes of `ntdll-external-windows-task-manager`, and "Set Affinity" works on them. "Set Priority" answers "Access is denied".

- The priority class is the nice value: low 19, below normal 10, normal 0, above normal -5, high -15, realtime -20.
- The priority cannot be changed, because Linux lets a user lower it but not set it back to normal (`RLIMIT_NICE`).
- The affinity is applied to every thread of the process. For processes of other users, Linux refuses it: "Access is denied".

Before: every Linux process showed as normal, and a change failed.

Evidence: `tests/task-manager-priority.c`, `tests/linux-threads.c`.

## `dlls-io-counters`

Scope: always (Linux processes: external shell)

wineserver, ntdll, taskmgr: the I/O counters of processes come from `/proc/PID/io` (`GetProcessIoCounters`, the list of processes, Linux processes in both Task Managers), and the disks' bytes of `SystemPerformanceInformation` from `/proc/vmstat`.

- The files are read only when a program asks for these values.
- Linux does not tell the counters of other users' processes: they are 0. So are the "other" operations and the disks' numbers of operations, which Linux does not count in these files.

Before: all counters were 0.

Evidence: `tests/io-counters.c`, `tests/task-manager.c`.

## `ntdll-external-idle-process`

Scope: external shell (`taskmgr.exe` that is not Wine's only)

ntdll: the list of processes has the System Idle Process (id 0) with the idle time of all processors, as in Windows.

Windows: Task Manager takes the times of all listed processes together as 100 %.

Before: the CPU column showed shares of the busy time only. Task Manager showed itself with 99 while the computer was at 4 %.

Evidence: one of 32 processors kept busy shows as 03, the idle process as 97.
