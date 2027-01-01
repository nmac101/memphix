# settings: shell settings to Linux

This file lists the patches that apply changes made in the shell's settings dialogs to Linux through the `YESTERDESK_NT_SETTINGS` helper (session/settings.c), and the patches that stand in for Windows services.

## `dlls-date-time-to-linux`

Scope: `YESTERDESK_NT_SETTINGS` (the values that are the same as on a real XP apply to the XP, ReactOS and Windows 2000 shells)

ntdll, kernelbase, wineserver: let XP's "日付と時刻" (Date and Time) change the Linux clock and time zone.

- The patch passes time changes such as `SetLocalTime` (of 2 seconds or more) and time zone changes to the session's settings helper (`session/settings.c`; systemd-timedated and polkit).
- The patch also implements `SetDynamicTimeZoneInformation`.
- A running Wine also notices changes to `/etc/localtime`.
- In XP and ReactOS shells, for a zone without daylight saving time, the patch sets the daylight bias to 0 and the daylight name to the standard time name (the same as a real XP machine).

Before: the dialog showed "東京 (夏時間)" (Tokyo (Daylight Time)).

## `ntdll-time-set-turns-sync-off`

Scope: `YESTERDESK_NT_SETTINGS`

ntdll: when the user sets the time by hand while Linux is synchronizing by NTP (Network Time Protocol), turns synchronization off first and then sets the time.

- The settings helper (`settings time`) turns synchronization off before it sets the time (exit code 2).
- NtSetSystemTime then sets W32Time's `Parameters\Type` to NoSync.
- "インターネット時刻" (Internet Time) shows synchronization as off the next time it is opened.

Before: systemd-timedated refused the change, and the dialog reported "変更を保存できませんでした" (Could not save the changes).

## `dlls-mouse-keyboard-to-linux`

Scope: `YESTERDESK_NT_SETTINGS` (the pvParam speed: every program)

user32, win32u: let XP's "マウス" (Mouse) and "キーボード" (Keyboard) change the Linux pointer speed, acceleration, left/right button swap and key repeat.

- When these values of `SystemParametersInfo` change, the patch passes 5 values and a sequence number to the session's settings helper (`session/settings.c`), which uses xinput and xset.
- X performs the left/right swap, so the patch does not swap in Wine's key state.
- `SPI_SETMOUSESPEED` uses the pvParam speed when uiParam is 0, as Windows does.

Before: the speed became 0 from the XP dialog.

## `dlls-power-options-to-linux`

Scope: `YESTERDESK_NT_SETTINGS` (registry reads and writes: every program, when power schemes exist)

powrprof, ntdll: let XP's "電源オプション" (Power Options) list, change, save and delete power schemes, and turn off the monitor and stand by according to the selected scheme.

- The patch reads and writes power schemes in the registry, as XP does (`HKCU\Control Panel\PowerCfg` and `HKLM\...\Controls Folder\PowerCfg`).
- The patch adds `ValidatePowerPolicies`.
- `IsPwrSuspendAllowed` allows suspend if any of S1 through S3 is available.
- `SystemPowerCapabilities` returns what Linux can do (mem and disk in `/sys/power/state`, swap, lid, battery).
- `SetSuspendState` (Standby in XP's "コンピュータの電源を切る" (Turn off computer)) asks logind for standby or hibernation through the session's settings helper.
- The session (`session/screen.c`) reads the monitor and standby times.

Before: Wine's functions were stubs, and the dialog was empty.

## `dlls-sound-volume-to-linux`

Scope: `YESTERDESK_NT_SETTINGS` (the mixer: XP, ReactOS and Windows 2000 shells)

winepulse, mmdevapi, winmm: let XP's "サウンドとオーディオ デバイス" (Sounds and Audio Devices) and "ボリューム コントロール" (Volume Control) change the Linux volume and mute, and follow volume changes made elsewhere (keys, panel, pavucontrol).

- The patch adds 2 calls to the audio driver: `endpoint_volume` (reads and writes volume and mute) and `wait_endpoint_change` (waits for a change).
- winepulse implements the 2 calls on the device's PulseAudio or PipeWire sink or source (the default device uses the default one). Other drivers leave the calls unimplemented.
- `IAudioEndpointVolume` uses the 2 calls and reports changes to callbacks.
- In XP and ReactOS shells, the master of the winmm mixer becomes that volume, as in XP. The master has 1 channel, has no source lines, and sends `MM_MIXM_CONTROL_CHANGE`.
- `MIXER_GETLINECONTROLSF_ONEBYID` determines the line from the control.

Before: Wine's `IAudioEndpointVolume` held only its own values and changed nothing. Wine's mixer master was the process volume. Volume Control could not find the control, and the slider stayed stuck at the top.

## `dlls-screen-resolution-to-linux`

Scope: `YESTERDESK_NT_SETTINGS` (the work area: `YESTERDESK_NT_EXTERNAL_SHELL`)

user32, win32u: keep the resolution selected and kept in XP's "画面のプロパティ" (Display Properties, Settings tab) for the next logon.

- When a mode kept with `CDS_UPDATEREGISTRY` is applied (also when it is stored with `CDS_NORESET` and then applied with NULL), the session's settings helper (`display`) records the mode of the X server's output and applies it again at the next logon.
- The patch does not record a mode that a program changed for its own use.
- In external shells, the patch discards the work area set by `SPI_SETWORKAREA` when the primary monitor rectangle changes, as Windows does.

Before: Wine put the registry mode in a volatile key, and the mode was lost when the session ended. After the user made the screen smaller and then restored it, the XP desktop stayed at the size of the small work area, and the right and bottom of the wallpaper were not redrawn.

## `dlls-computer-name-to-linux`

Scope: `YESTERDESK_NT_SETTINGS` (only the changes to Linux)

netapi32, dnsapi, kernelbase, advapi32, services, srvsvc, wineboot and others: let XP's "システムのプロパティ" (System Properties: sysdm.cpl, and netid.dll on the "コンピュータ名" (Computer Name) tab) change the Linux hostname and description.

- Computer name changes (`SetComputerNameExW`):
  - The patch passes the change to the session's settings helper (`hostname`; systemd-hostnamed and polkit).
  - A name that Linux does not accept gives `ERROR_INVALID_COMPUTERNAME`.
  - A refused change gives `ERROR_ACCESS_DENIED`.
- "コンピュータの説明" (Computer description), which is the level 101 comment of `NetServerGetInfo` and `NetServerSetInfo`, is the Linux pretty host name (`/etc/machine-info`, the helper's `description`).
- Name checks: the patch adds `I_NetNameValidate`, `NetValidateName`, `DnsNameCompareEx_W` and `DnsStatusString`, which answer as measured on XP. `DnsValidateName` also treats control characters as invalid characters.
- Workgroup:
  - `NetJoinDomain` stores the workgroup in the registry.
  - `LsaQueryInformationPolicy`, `NetGetJoinInformation` and `DsRoleGetPrimaryDomainInformation` return the stored workgroup.
  - The default is WORKGROUP, as in XP.
  - The patch does not pass the workgroup to Samba.
- So that "変更" (Change) can be used, srvsvc also runs the Workstation service (LanmanWorkstation), and wineboot writes `Tcpip\Linkage` per adapter.
- services.exe starts a shared-process service in a running process of the same binary (svchost.exe). Wine started a new svchost.exe for each service.
- For "起動と回復" (Startup and Recovery) and "ユーザー プロファイル" (User Profiles) under "詳細設定" (Advanced), the patch adds `Rtl*BootStatusData` (the answer when there is no bootstat.dat), `pSetupDoesUserHavePrivilege` and `DeleteProfile` (which refuses).
- For netid.dll, the patch adds msvcp60's `char_traits::assign`.

## `dlls-reactos-computer-name-to-linux`

Scope: NV values: every program; the rest: `YESTERDESK_NT_SETTINGS`

kernelbase, srvsvc, services: let ReactOS's "システムのプロパティ" (System Properties) show and change the Linux hostname and description.

- `SetComputerNameExW` also writes the next-boot names (`NV Hostname`, `NV Domain`), as Windows does.
- In the session, services.exe passes `YESTERDESK_NT_SETTINGS` to services.
- The processes of the Server and Workstation services watch the description in the registry (`srvcomment`). ReactOS writes the description there and does not use `NetServerSetInfo`.
- The service processes first set `srvcomment` to the Linux description. When `srvcomment` changes, they pass it to Linux with `NetServerSetInfo` (patch `dlls-computer-name-to-linux`). If Linux refuses, they restore the Linux description.

Before: ReactOS's netid.dll reads the NV names, and the full computer name was ".".

## `audiosrv-windows-audio-service`

Scope: every program (wine.inf)

audiosrv: adds the "Windows Audio" service (AudioSrv).

- The service only reports that it is running (Wine's audio works inside each process).
- The Windows 7 notification area volume icon shows an × when this service is stopped.

## `w32time-linux-ntp-service`

Scope: every prefix (Wine configuration directory); changes are applied to Linux only in sessions

w32time: adds the Windows Time service (W32Time) and w32time.dll as a stand-in for the Linux NTP (Network Time Protocol) client.

- In a session, at every start, the service copies the Linux settings (whether to synchronize, the server, the last synchronization) into the registry.
- The service passes on/off changes made in "インターネット時刻" (Internet Time) of "日付と時刻" (Date and Time) (XP, ReactOS, Windows 7) to Linux (`session/settings.c ntp`, polkit).
- When no password is entered and Linux is not changed, the service keeps running even if it is stopped, and goes back to the automatic start setting. The reason is that Windows 7's "日付と時刻" turns synchronization off by disabling and stopping the service, and shows synchronization according to whether the service is running.
- "今すぐ更新" (Update Now) restarts systemd-timesyncd.
- The status functions (`W32TimeQueryStatus` of MS-W32T and others) and the configuration functions return the values measured on Windows 7.
- The service does not pass a different server to Linux (the setting reverts to the Linux server).

## `dlls-accessibility-to-linux`

Scope: every program (no opt-in). The helper runs only where `YESTERDESK_NT_SETTINGS` is set.

win32u, user32: Programs can set and read StickyKeys, FilterKeys, MouseKeys and ToggleKeys. The values go to `Control Panel\Accessibility` with SPIF_UPDATEINIFILE. user32 then runs `HELPER accessibility`, and `session/settings.c` sets the X server's own StickyKeys, SlowKeys, BounceKeys and MouseKeys.

Before: The SET actions failed, and the GET actions gave zeros.

Evidence: set and read back from 32-bit and 64-bit programs, in the registry, and by a helper script that recorded its arguments.

## `winex11-sticky-keys`

Scope: every program, when StickyKeys are on in the X server

winex11.drv: A modifier that the X server's StickyKeys hold also counts for Windows programs.

Before: Shift and then A gave "a" in Windows programs and "A" in Linux programs.

Evidence: xdotool on Xvfb, with StickyKeys on and off. Mouse clicks with a held modifier are not covered.

## `dlls-system-power-state-to-linux`

Scope: `YESTERDESK_NT_SETTINGS`

ntdll, kernel32, powrprof: `SetSystemPowerState` and `NtInitiatePowerAction` (sleep and hibernate) put Linux to standby or hibernate it through the session's settings helper, as `SetSuspendState` does (`dlls-power-options-to-linux`).

- The call to the helper is now in `NtInitiatePowerAction`, and the two functions use it.
- A failure is `ERROR_ACCESS_DENIED`. Shutdown actions are not implemented, as before.

Before: `SetSystemPowerState` did nothing and reported success.

Evidence: `tests/sleep-request.c` (only with a script in place of the helper).
