# sound: volume and sound

These patches cover the notification area volume control, the sound dialogs and the sounds of the sound scheme.

## `mmdevapi-win7-endpoint-masks`

Scope: all

mmdevapi: `EnumAudioEndpoints` checks the mask the same way as Windows 7.

- It returns `E_INVALIDARG` only when the mask has neither a state bit nor any of bits 28 to 30.
- It ignores the other bits.

The Windows 7 "Sound" dialog (mmsys.cpl) passes 0x1000000f.

The patch includes a test.

## `mmdevapi-win7-endpoint-icons`

Scope: all

mmdevapi: mmdevapi gives audio endpoints the same icon property as Windows 7 (the mmres.dll icon for each form factor).

Before: the Windows 7 Volume Mixer does not show a device that has no icon, and the notification area volume icon says "オーディオ出力デバイスがインストールされていません" (No audio output device is installed).

## `mmdevapi-winepulse-peak-meter`

Scope: all (the meter moves only with PulseAudio)

mmdevapi, winepulse.drv: mmdevapi and winepulse.drv provide `IAudioMeterInformation` (the peak meter) of a device.

- winepulse reads the peak from the monitor source of the output.
- Other drivers return not implemented, and their meter stays silent.

## `mmdevapi-win7-sound-device-interface`

Scope: Windows 7 shell (64-bit)

mmdevapi: for 64-bit programs in a Windows 7 session, a device returns the undocumented interface `{ed899cbb-…}` that the Windows 7 "Sound" dialog (mmsys.cpl) requires.

- The 5th and 9th methods pass the device state (in the form measured on Windows 7).
- The other methods succeed without changing the caller's data.
- With the patch, "Ready", "Default Device", the default device mark and the level meter appear, and absent devices do not appear.

Before: without the interface, the dialog said "オーディオ デバイスがインストールされていません" (No audio devices are installed).

## `message-beep-sound-scheme`

Scope: XP, Windows 7 and Windows 2000 shells (ReactOS has no sound scheme, so it keeps the bell)

win32u, user32: MessageBeep plays the sound of the sound scheme, the same as Windows.

Events:

- MB_OK and 0xffffffff play the "一般の警告音" (Default Beep) event `.Default`.
- MB_ICONHAND plays `SystemHand`.
- MB_ICONQUESTION plays `SystemQuestion`.
- MB_ICONEXCLAMATION plays `SystemExclamation`.
- MB_ICONASTERISK plays `SystemAsterisk`.
- An event that has no sound plays nothing.

How it works:

- A user32 callback (NtUserSoundEvent, with WoW64 (Windows 32-bit on Windows 64-bit) conversion) plays the sound with PlaySoundW of winmm.
- user32 rings the X bell only when PlaySoundW fails.
- A message box plays the sound of its icon when it appears.

Before: there was only the X bell, and message boxes made no sound.

## `winmm-drivers32-midi`

Scope: all (nothing changes if the values do not exist)

winmm: the same as Windows, winmm loads the MIDI (Musical Instrument Digital Interface) drivers in the `midi` and `midi1` to `midi9` values of Drivers32, and gives them their own device numbers before the mapper.

- An XP session puts the DirectMusic synthesizer driver (`swsynth.dll`, with the XP gm.dls) there, and MIDI plays through the software synthesizer.

Source: LunaticOS 0207.

## `winmm-preferred-device-init`

Scope: every program (no opt-in)

winmm: `DRVM_MAPPER_PREFERRED_GET` of `waveOutMessage` and `waveInMessage` enumerates the devices first, then answers with the default device.

Windows: Windows returns the default device even on the first call of a process.

Before: when this was the first winmm call in a process, winmm returned -1 (no device). The Windows 2000 stobject.dll then failed the following `mixerGetID` and did not show the volume icon in the notification area.

## `winmm-mmio-open-unicode-name`

Scope: every program (no opt-in)

winmm: mmioOpenW opens the file with its Unicode name.

Before: mmioOpenW converted the name to ANSI, so a sound file with characters outside the code page in its name did not open (for example, sounds with Chinese names).

- `MMIO_PARSE` and `MMIO_EXIST` write the full name into the buffer of `mmioOpenW`. They write at most 128 characters, the documented size of the buffer.
- `MMIO_PARSE` of a longer name fails with `MMIOERR_OUTOFMEMORY`, and `MMIO_EXIST` of a missing file gives `MMIOERR_FILENOTFOUND`. Wine's own tests record both as results of Windows.
- `MMIO_DELETE` deletes the file. Before, it opened the file.

## `winmm-playsound-current-first`

Scope: every program (no opt-in)

winmm: PlaySound reads `.Current` of the event first. `.Current` is the sound that the user selected. An empty value means "none".

Before: PlaySound read `.Default` first, so the original sound played even after the user changed the sound or set it to "none".
