# Setup details

The main setup program is `scripts/setup.sh`. `scripts/setup.sh --help` lists its options.

Abbreviations used in this file: prefix = Wine prefix (the term "Wine prefix" is used below).

- [The YesterDesk package](#the-yesterdesk-package)
- [Changes made to the machine](#changes-made-to-the-machine)
- [How `setup.sh` works](#how-setupsh-works)
- [Other options](#other-options)
- [Configuration files](#configuration-files)
- [File access rights (XP)](#file-access-rights-xp)
- [Japanese and English editions of XP](#japanese-and-english-editions-of-xp)
- [ntsync](#ntsync)
- [ARM64 machines](#arm64-machines)

## The YesterDesk package

With the package, run `yesterdesk-nt-setup` instead of `scripts/setup.sh`, as the user you normally log in as (do not use `sudo`).

```sh
yesterdesk-nt-setup --shell reactos
yesterdesk-nt-setup --shell xp --media /path/to/xp.iso
```

- `yesterdesk-nt-setup` does not change the system. It skips package installation and the settings that use `sudo`, and creates only that user's shell files and Wine prefix. The section "Changes made to the machine" below applies when you run `setup.sh` directly.
- `package/sync.sh` copies the programs and Wine into the user's copy (at `yesterdesk-nt-setup` and at every login, only when they have changed). `setup.sh` recognizes a package copy by its marker file `.yesterdesk-nt-packaged`.
- Not available with the package: `--greeter`, changes from "ユーザー アカウント" (User Accounts), folder sharing (Samba), and "修復" (Repair) of network connections.

| Location | Contents |
|---|---|
| `~/.local/share/yesterdesk-nt/checkout` | Copy of the programs. `.local/` holds the files extracted from the ISO, Wine, and the Wine prefix |
| `~/.config/yesterdesk-nt` | Configuration files ([below](#configuration-files)) |
| `~/.local/state/yesterdesk-nt` | Logs |

## Changes made to the machine

Besides adding packages, `setup.sh` makes the following changes.

| Target | Change |
|---|---|
| Login screen | With `--greeter`, switches to LightDM. If the system has no login screen, installs LightDM even without `--greeter` |
| Sessions | Registers a session for each shell in `/usr/share/xsessions` and similar places |
| Samba (XP) | Changes `/etc/samba/smb.conf` for sharing (see below) |
| User accounts (XP, 7) | Adds helper programs that change Linux accounts from Windows screens |
| Printers | Enables CUPS. If there is no printer, adds a printer named "PDF" that creates PDFs |
| Virtual machine display | On some virtual graphics cards, changes how X draws (see below) |
| Language | Generates the locale of the shell's language (`ja_JP.UTF-8` or `en_US.UTF-8`) |

### Samba

- `setup.sh` turns off automatic startup of `smbd` and `nmbd` (if Samba was newly installed). The session starts them only while there are shared folders.
- `setup.sh` disables `[homes]`, `[printers]` and `[print$]` in `smb.conf`. The file from before the change remains as `smb.conf.yesterdesk-nt-orig`.
- Access to shares uses a dedicated account, `yesterdesk-nt-net`, that cannot log in.
- `setup.sh` adds your user to the group that sharing needs (`sambashare` on Debian-based systems, `usershares` on Fedora).
- `setup.sh` lets your user start and stop `smbd` and `nmbd` (`/etc/polkit-1/rules.d/50-yesterdesk-nt-samba.rules`).
- On Fedora, `setup.sh` enables the SELinux boolean `samba_enable_home_dirs`.
- Arch Linux has no `smb.conf`, so sharing is not available there.

### Helper programs for the administrator

| File | Purpose |
|---|---|
| `/usr/local/libexec/yesterdesk-nt-account` | Changing user accounts |
| `/usr/share/polkit-1/actions/org.yesterdesk-nt.*.policy` | Authentication settings for running the helper program |

An administrator password is required.

Accounts created in "ユーザーアカウント" (User Accounts) are for shared folders. They do not appear on the login screen.

### Printers

`setup.sh` adds your user to the group that manages printers (`lpadmin` on Debian-based systems, `sys` on Arch Linux and Fedora).

To add a printer, use Linux's "プリンタの設定" (Printer Settings) tool (`system-config-printer`). Windows drivers cannot print, so XP's "プリンタの追加" (Add Printer) is not shown.

### Virtual machine display

This change applies to QEMU standard VGA, Hyper-V, and VirtualBox VBoxVGA and VBoxSVGA. To reduce the load of moving windows, `setup.sh` enables X's ShadowFB (`/etc/X11/xorg.conf.d/20-yesterdesk-nt-shadowfb.conf`).

The change affects every X session on this machine. If you do not want the change, pass `--no-shadowfb`.

## How `setup.sh` works

1. Installs the required packages.
2. Provides Wine (`.local/wine-install`).
3. Provides the bridge (the programs that connect to Linux, such as the window manager) (`.local/bridge`).
4. Extracts the needed files from the ISO (`.local/assets*`).
5. Creates the shell template (`.local/shells/<shell>`) and the Wine prefix shared by all shells (`.local/shared`).
6. Writes the configuration file and registers the session.
7. Adds the login screen, if requested.

All created files are stored in `.local` inside the yesterdesk-nt folder, except the files registered with the system.

`setup.sh` provides Wine and the bridge as follows.

| Environment | Wine | bridge |
|---|---|---|
| Release (x86_64) | Download | Download |
| Release (Debian 12) | Build | Build |
| Release (ARM64) | Download (the x86-64 one) | Download |
| master | Build (about 1.5 hours on 4 cores) | Build |

- Downloaded files are verified against the release's SHA256SUMS.
- When building, `setup.sh` also adds about 1.7 GB of packages, such as a compiler.
- The build log is `.local/wine-build.log`.

### Files and sessions that setup creates

| Shell | Template | Configuration file (`~/.config/yesterdesk-nt/`) | Session name |
|---|---|---|---|
| Windows XP | `.local/shells/xp` | `session.json` | XP Shell |
| Windows 2000 | `.local/shells/win2k` | `win2k-session.json` | Windows 2000 Shell |
| Windows 7 | `.local/shells/win7` | `win7-session.json` | Windows 7 Shell |
| ReactOS | `.local/shells/reactos` | `reactos-session.json` | ReactOS Shell |

Each session name is followed by "(Wine, X11)".

When `setup.sh` merges a version that had a separate environment for each shell, it does not copy files of 1 MB or more; it shares the identical file with the original environment (hard link; reflink on Btrfs and XFS). Deleting the original environment does not affect the merged environment. If the original environment is on a different disk from `.local`, `setup.sh` copies the files, so you need that much free space.

When you switch shells, the next login replaces only the shell-related parts inside the shared Wine prefix.

## Other options

| Option | Description |
|---|---|
| `--wine-install DIR` | Use a Wine built on another machine |
| `--build-wine` | Build Wine even for a release |
| `--jobs N` | Number of parallel build jobs (default: number of CPUs) |
| `--no-shadowfb` | Do not change the virtual machine display setting |
| `--box64-libs DIR` | On ARM64, location of x86-64 libraries to use instead of the downloaded ones |

## Configuration files

The XP configuration file is `~/.config/yesterdesk-nt/session.json`. The other shells use the files in [the table above](#files-and-sessions-that-setup-creates). Changes take effect at the next login.

### Display and input

| Key | Default | Description |
|---|---|---|
| `locale` | Shell's language | Locale (`ja_JP.UTF-8` and so on). See the note on Windows 7 below |
| `input_method` | `fcitx5` for Japanese | Japanese input. If you remove the entry, no input method starts |
| `linux_font` | `MS UI Gothic` for Japanese; otherwise the Windows message font (Tahoma on XP, Segoe UI on 7) | Font of Linux applications. `null` means do not change it |
| `cursor_theme` | `yesterdesk-nt-xp` | Cursor theme. `null` means do not change it |
| `welcome_screen` | `true` | Show screens such as "ようこそ" (Welcome) during login and logout |
| `composite` | `true` | Prevents black trails after windows move |
| `tear_free` | Automatic | Prevents tearing. Automatically off in virtual machines |
| `window_snap` (Windows 7) | `true` | Arrange windows by snapping them to the screen edges (see below) |

- `locale` on Windows 7: Windows 7 starts only with the language of the installation media, or, for English media, with any locale. If the locale does not match, the log and the blue screen show the usable locales.

### Monitor and power

| Key | Default | Description |
|---|---|---|
| `dpms` | `0` | Seconds until the monitor is powered off. `0` means never. A power setting on the Windows side takes priority if there is one |
| `screen_saver` | `true` | Use XP's screen saver |
| `lock_screen` | `true` | Use a lock screen with the XP design (needs `--greeter`) |
| `lock_on_suspend` | `true` | Lock before suspending |
| `shutdown_command`, `reboot_command` | Use `systemctl` | Commands run for shut down and restart |

### Linux integration

| Key | Default | Description |
|---|---|---|
| `linux_menu` | `true` | Show Linux applications in the Start menu |
| `removable` | `true` | Mount USB sticks and memory cards automatically (needs `udisks2`) |
| `network_places` | `true` | Show LAN computers that have shares in My Network Places (XP and Windows 2000; needs `avahi-daemon`) |
| `permission_prompt` | `true` | Show the administrator password prompt. With `false`, every operation that needs a password is refused |
| `huge_pages` | `true` | `false` reduces memory use slightly |

### Entries that `setup.sh` writes

| Key | Description |
|---|---|
| `shell` | Kind of shell: `xp`, `win2k`, `win7` or `reactos` |
| `wine`, `prefix`, `template` | Absolute paths of Wine, the shared Wine prefix, and the shell template. Without `template`, `prefix` is used as a prefix dedicated to that shell |

### Entries with detailed options

Instead of `true`, you can write the following.

```json
{
  "removable": {"forget_autoplay": true},
  "network_places": {"limit": 10, "grace": 60}
}
```

- `removable`: setting `forget_autoplay` to `true` resets AutoPlay's "常に選択した動作を実行する" (Always do the selected action) at every login.
- `network_places`: `limit` is the maximum number of entries (default 30). `grace` is the number of seconds to keep a computer that is no longer found (default 60).

### Window snapping (Windows 7)

The Windows 7 shell supports the same operations as Windows 7. The other shells do not have them, just as the original Windows versions do not.

| Operation | Action |
|---|---|
| Win+← / Win+→, or drag to the left or right screen edge | Show on the left or right half |
| Win+↑, or drag to the top screen edge | Maximize |
| Win+↓ | Restore to the original size, minimize |
| Win+Shift+↑ | Maximize vertically only |
| Win+Shift+← / Win+Shift+→ | Move to the adjacent monitor |
| Win+Home, or shake a window | Minimize the other windows |

## File access rights (XP)

When you change the access rights of a file or folder in XP, the Linux access rights (POSIX ACL (access control list) and mode) change too. This applies to, for example, the "共有" (Sharing) tab and "このフォルダをプライベートにする" (Make this folder private). In the other direction, changes made on Linux with `chmod` and similar commands also appear in XP.

You can save and restore the Windows-side access rights with the following commands.

```sh
.local/bin/w4w dacl-backup save ~/dacl-backup.json
.local/bin/w4w dacl-backup restore ~/dacl-backup.json
```

### `ea_inode`

`setup.sh` may show a warning about `ea_inode`. If ext4 has this feature disabled, long access rights information may not be stored completely. This affects only the fine-grained access rights of shared folders; all other functions work normally.

The steps to enable the feature are below. **Make a backup first, and run the steps with the file system unmounted** (for the root file system, from a live environment).

```sh
findmnt -T ~                                        # find the device of the home folder
sudo dumpe2fs -h /dev/DEVICE | grep ea_inode        # if a line is shown, the feature is enabled
sudo tune2fs -O ea_inode /dev/DEVICE
sudo e2fsck -f /dev/DEVICE
```

## Japanese and English editions of XP

The following items change with the language of the ISO.

| Item | Japanese edition | English edition |
|---|---|---|
| Locale | `ja_JP.UTF-8` | `en_US.UTF-8` |
| Japanese input | fcitx5 | None |
| Font of Linux applications | MS UI Gothic | Tahoma |

- XP in any other language gets the same settings as the English edition. This has not been tested.
- Using both languages on one machine is not a supported use.

To change the language, log out and run the following on a text console.

```sh
cd /path/to/yesterdesk-nt
mv .local/assets .local/assets-old
mv .local/shells/xp .local/shells/xp-old
scripts/setup.sh --shell xp --media /path/to/another-language-XP.iso --greeter
```

Once everything works, you can delete the folders with the `-old` suffix. For ReactOS, move `.local/shells/reactos` away and then run `setup.sh` with `--lang`.

## ntsync

ntsync is a Linux feature that speeds up Windows applications that do a lot of thread synchronization (such as games). It does not change the speed of everyday operations. It is available on Linux 6.14 and later.

```sh
sudo modprobe ntsync                                      # enable now
echo ntsync | sudo tee /etc/modules-load.d/ntsync.conf    # also enable from the next boot
```

After running the commands, log in again to make ntsync take effect. To stop using it, delete `/etc/modules-load.d/ntsync.conf` and reboot.

## ARM64 machines

> [!NOTE]
> This is an experimental feature.

The x86-64 Wine runs under [Box64](https://github.com/ptitSeb/box64). It has been tested in the following environment.

| Environment | Box64 | Shells |
|---|---|---|
| Debian 13 (virtual machine on an Apple M6 Mac), `setup.sh` | 0.4.4 | ReactOS (Japanese), Japanese XP, Japanese Windows 7 |

With FEX, the 32-bit shells did not run.

### From a release

1. Install Box64 0.3.6 or later. The Debian 13 package (0.3.4) is too old to run Wine. On Debian, build Box64 as follows ([other environments](https://github.com/ptitSeb/box64/blob/main/docs/COMPILE.md)).

   ```sh
   sudo apt install git build-essential cmake python3
   git clone --depth 1 --branch v0.4.4 https://github.com/ptitSeb/box64.git
   cd box64
   git apply /path/to/yesterdesk-nt/scripts/box64-xim.patch
   cmake -B build -D ARM_DYNAREC=ON -D CMAKE_BUILD_TYPE=RelWithDebInfo
   make -C build -j"$(nproc)"
   sudo make -C build install
   ```

   `box64-xim.patch` is a fix that shows text being composed with Japanese input in the input field. Without the patch, you can still enter committed text.

2. Run `setup.sh`. `setup.sh` downloads the x86-64 libraries that Wine needs (`libunwind8` and `libgcc-s1` of Debian 13) into `.local/box64-libs`.

### Using a Wine you built yourself

1. Run `./wine/build.sh` on x86-64 Debian 13.
2. Copy the resulting `.local/wine-install` to the ARM64 machine.
3. Download the libraries and create a folder for running Wine under Box64.

   ```sh
   scripts/box64-libs.sh .local/box64-libs
   scripts/box64-wine.sh /path/to/wine-install .local/wine-box64 --libs .local/box64-libs
   ```

4. Run `setup.sh` with `--wine-install .local/wine-box64`. If you set up manually, see "Manual installation" in [development.md](development.md).

- Do not replace `.local/wine-box64/bin/wine` with a link to Wine itself. That makes the system try to run the x86-64 Wine directly, which fails.
- Shell startup waits 30 seconds, and waits longer while the shell is using the CPU (up to 5 minutes in total). If that is still not enough, add the initial number of seconds to the configuration file, for example `"readiness_timeout": 90`.
