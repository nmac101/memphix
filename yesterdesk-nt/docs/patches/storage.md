# storage: drives and removable media

These patches make mountmgr.sys create drives that follow UDisks2 and make the drives ejectable. The patches also make drive information queries answer fast.

## `mountmgr-udisks2-signals-only`

Scope: every program (no opt-in)

mountmgr: mountmgr receives D-Bus PropertiesChanged signals only from UDisks2.

Before: mountmgr used CPU time on every signal from other services.

Source: LunaticOS 0162.

## `mountmgr-drive-change-notifications`

Scope: every program (no opt-in)

mountmgr: mountmgr reports the arrival of a volume once, when the volume is mounted. mountmgr also reports removal.

Before: mountmgr sent DBT_DEVICEARRIVAL on every UDisks2 change, and the disk window opened again and again.

Source: LunaticOS 0163.

## `mountmgr-eject-disc-images`

Scope: every program (no opt-in)

mountmgr: "Eject" unmounts a mounted disc image (a CD or DVD on a loop device).

Source: LunaticOS 0164.

## `mountmgr-removable-disks`

Scope: every program (no opt-in)

mountmgr: a USB (Universal Serial Bus) stick or memory card becomes a "Removable Disk" with one drive letter.

- mountmgr does not create a drive for the whole disk of a hybrid USB stick that has no partitions.
- mountmgr does not create a drive for the outer layer of an encrypted USB stick.

Source: LunaticOS 0168.

## `mountmgr-eject-sticks`

Scope: every program (no opt-in)

mountmgr: "Eject" and "Safely Remove Hardware" on a USB stick unmount the stick and power it off. mountmgr locks an encrypted stick first.

Source: LunaticOS 0169.

## `mountmgr-free-removed-letters`

Scope: every program (no opt-in)

mountmgr: mountmgr frees the drive letter of a removed drive. At startup, mountmgr also removes leftovers of drives that the user unplugged while Wine was stopped.

Source: LunaticOS 0170.

## `ntdll-network-drives-no-stat`

Scope: every program (no opt-in)

ntdll: an unreachable network drive does not delay operations on other drives.

Before: ntdll ran stat on all drives every time it converted a Unix path to a Windows path.

Source: LunaticOS 0174.

## `ntdll-mountmgr-drive-device-eject`

Scope: every program (no opt-in)

ntdll, mountmgr: "Eject" in the ReactOS shell ejects a mounted disc image (and a USB stick).

How it works:

- For a drive whose Unix device the user cannot open, ntdll opens the mountmgr device that the DOS name links to.
- mountmgr answers dismount and eject-permission requests for disc images and USB sticks.

Before: ReactOS opens `\\.\E:` and sends lock, `FSCTL_DISMOUNT_VOLUME`, removal permission and `IOCTL_STORAGE_EJECT_MEDIA`. Wine opened the Unix device of the drive and got access denied. Only root and the disk group can open such devices (loop devices and so on).

XP already worked before, because XP opens the mountmgr volume.

This was fixed while checking the imported patches.

## `mountmgr-disc-image-bus-type`

Scope: every program (no opt-in)

mountmgr: the BusType in `STORAGE_DEVICE_DESCRIPTOR` of a disc image (a CD drive on a loop device) is `BusTypeFileBackedVirtual`.

- This is the same as an ISO mounted on Windows.
- The patch adds `BusTypeVirtual` and `BusTypeFileBackedVirtual` to `ntddstor.h`.

Before: XP "Safely Remove Hardware" listed the computer's own CD drive as a "disk image".

This was fixed while checking the imported patches.

## `kernelbase-drivetype-volume-guid`

Scope: all programs

kernelbase: `GetDriveTypeW` accepts a volume GUID (globally unique identifier) path (`\\?\Volume{...}\`) and returns the type of that volume. kernelbase replaces the GUID path with the first mount point of the volume.

Before: the Windows 2000 shell32 asks for the drive type with this path. With DRIVE_UNKNOWN, the drive names in My Computer were garbled.

Windows: on the Windows 7 reference machine, the result is 3, the same as for `C:\`.

Evidence: `tests/expand-paths.c`.

## `kernelbase-external-drive-types`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

kernelbase, mountmgr.sys: kernelbase and mountmgr.sys cache the drive type for at most 1 second, while the drive configuration does not change.

Before: opening one window opened and examined the drive roots 100 times or more (slow on a CD-ROM).

## `kernelbase-external-optical-drive-asked-once`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

kernelbase: kernelbase caches the `GetVolumeInformationW` answer for an optical drive for 0.5 seconds (or until the drives change, if that comes first).

- While the device is being opened (30 to 55 ms), wineserver cannot answer any program.
- A folder window asks twice each time.

## `kernelbase-drives-in-one-go`

Scope: every program (no opt-in)

kernelbase: `GetLogicalDrives` receives the objects in one batch instead of one at a time. This removes about 260 requests from the startup of XP Explorer.

## `kernelbase-ntdll-external-shown-file-system`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

kernelbase, ntdll: the "File system" field in drive properties shows the real Linux file system name (ext4, btrfs and so on).

- kernelbase and ntdll change the name only when `shell32.dll` asks.
- Other programs still get NTFS as before, because some programs use this name to decide whether access rights and large files are available.

Before: every drive showed NTFS.

Evidence: `tests/shown-file-system.c`.

## `mountmgr-disc-image-audio`

Scope: every program (no opt-in) (without `disc-audio`, behavior is the same as before; physical drives do not change)

mountmgr, mcicda: mountmgr and mcicda pass CD-ROM requests to a disc image drive to the session's `disc-audio` over a socket.

- The requests are TOC (table of contents), play, seek, pause, Q channel, volume and raw sectors.
- CHECK_VERIFY succeeds.
- Only for an image, mcicda uses `IOCTL_CDROM_PLAY_AUDIO_MSF` instead of reading sectors and playing them through dsound.

Before: all these requests returned STATUS_NOT_SUPPORTED, and game CD music did not play.

## `mountmgr-ports-come-and-go`

Scope: every program (no opt-in)

mountmgr: Serial and parallel ports appear as COMn and LPTn when they are plugged in, and disappear when they are removed. mountmgr waits for kernel uevents and does not poll. A port keeps its number while other ports come and go. `HKLM\HARDWARE\DEVICEMAP\SERIALCOMM` and `WM_DEVICECHANGE` follow. A ttyS without hardware is not a COM port.

Before: The list was made once at the start and ended at the first missing number. ttyS0 to ttyS3 were always COM1 to COM4.

Evidence: kernel uevents injected in a container with ttyS0, ttyUSB0, ttyUSB1, ttyACM0 and lp0. Not tested with a real adapter. On kernels before about 5.13 only root can read `/sys/class/tty/ttyS*/type`, so all ttyS stay. Ports set in `HKLM\Software\Wine\Ports` are read only at the start.
