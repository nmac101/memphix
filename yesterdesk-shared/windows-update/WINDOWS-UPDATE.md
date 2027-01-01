# Windows Update

**Start > Windows Update** opens `http://windowsupdate.microsoft.com` in
Internet Explorer, as Windows 98 did. In the sessions of Windows 98 (yesterdesk-9x)
and XP (yesterdesk-nt) YesterDesk itself answers that address, and the updates are those of the Linux packages of the
computer: of Debian's `apt` and of Flatpak, whichever are there.

## How Windows 98 did it

`WUPDMGR.EXE` only opened the address. The site was plain HTML with script; the
work was done by an ActiveX control the pages called `Wuv3is`
(`{CEBC955E-58AF-11D2-A30A-00A0C903492B}`): it gave them the catalogue as a
table, took the choices, installed them and told how it went. YesterDesk keeps this
division:

| Part | What it does |
| --- | --- |
| `yesterdesk-9x/tools/host_net.h` | answers the name for Windows programs with an address of its own; no port is open on the computer |
| `yesterdesk-9x/tools/host_update_linux.h` | starts the site when it is first asked for, and registers the control |
| `yesterdesk-nt/session/update-site.c`, `wupdmgr.c` | the same for XP, and its item in the Start menu |
| `server` | serves the pages, and answers the control from `apt` and `flatpak` |
| `update.c` | `YDESKU.DLL` (`update.dll` for XP), a control with the methods of `Wuv3is`, and the progress window |
| `pages/` | what the site has, by its addresses: the original pages of version 3.1, which are Microsoft's (`README.txt` there) |
| `unbranded/` | pages of YesterDesk's own in their manner |

The addresses are those of Microsoft's site, as the Internet Archive has them. The
home page `http://windowsupdate.microsoft.com/` has a frame with
`scripts/redir.dll?`, which leads to the release of the site,
`R1150/V31site/default.htm`, and that to `R1150/V31site/x86/w98/en/Ie5/`.

Looking for updates needs no password: the lists are refreshed in
`~/.cache/yesterdesk/windows-update`. What has a fix from the archive of security
updates is a **Critical Update**, also when a later version brings it or it is
installed already; the kernel, firmware and graphics are **Device Drivers**, the
rest is **Recommended Updates**. Packages built from one source are one entry.
What was upgraded in the last 30 days is there under **Show Installed Updates**.

The installation shows the window of the original control, with the progress of the
download and of the installation. The password is asked for in Windows 98's own
**Enter Windows Password** (the user's with `sudo`, else the one of root), three
times at most. XP asks as it does for everything else that needs an administrator
(`pkexec` and the session's own question). **Cancel** stops it until the packages are all here; then `apt`
installs and is not interrupted. No other question is asked: a settings file that
was changed stays as it is, and an update that would remove a package fails. What
`apt` and Flatpak said is in `~/.cache/yesterdesk/windows-update/install.log`.

Programs of Flatpak, the user's own and those of all users, are **Recommended
Updates** and their graphics drivers **Device Drivers**; Flatpak does not tell which
updates are for security. The languages of a program are part of its entry. Flatpak
asks for a password only if the rules of the computer want one. Their servers are
asked again after 15 minutes.

## Other pages

The pages can be replaced. Put the files of a site in
`~/.config/yesterdesk/windows-update/`. They are used from the next page on,
unchanged, instead of the bundled ones; remove them to have those back. Nothing
is to be edited:

- The start page is `default.htm`, `index.htm` or `default.asp`, also in a folder
  below.
- Large and small letters are the same.
- `v3.windowsupdaterestored.com` in the text of a page is read as
  `windowsupdate.microsoft.com`, and its other versions as Microsoft's `v4.` and so on.
- Programs (`.cab`, `.exe`, `.dll`...) are not given out. The control is the one
  of YesterDesk, under the class of Microsoft's and under that of Windows Update
  Restored (`{93DBD055-B6A6-4E26-922C-B3B1D567ADA0}`).

To have YesterDesk's own pages, copy the files of `unbranded` there.

A change to a page shows with the next Refresh in Internet Explorer. With
`YESTERDESK_UPDATE_LOG=1` in the environment of the session, the log has every request
with the page it came from. `python3 yesterdesk-9x/tools/test_windows_update.py`
tests the server without Windows.

## The control

Methods return tables (`VBArray` in JScript). The columns of the catalogue are
number, title, description, state, size in KB, seconds, name of the section, and
address of a page to read first.

| Method | |
| --- | --- |
| `GetCatalog(0, ...)` | the catalogues: number and name |
| `GetCatalog(number, ...)` | the entries; with bit 2 of the filters those chosen |
| `GetCatalogItem(number)` | one entry |
| `ChangeItemState(number, state)` | 4 choose, 8 do not, 16 hide, 128 show again |
| `GetInstallMetrics()` | number, size and seconds of what is chosen |
| `InstallSelectedItems(server, flags, folder)` | installs; number, result (1 done, 2 failed, 3 done after a restart), error |
| `GetInstallHistory()` | catalogue, time, date, name, version, flags (4096 installed, 1 failed) |
| `FinalizeInstall(flags)` | asks for the restart if one is due |

State: 2 chosen, 128 section, 2048 update, 4096 installed, 65536 hidden. The
control answers only pages of `http://windowsupdate.microsoft.com`.

## In XP

`update.dll` is a helper object of Internet Explorer 6. Inside that browser it
answers `http://windowsupdate.microsoft.com` itself, so it also works without a
network, and no other program is affected. It starts the server, which listens on
this computer only and wants a word that only the user's own programs can read. The
server ends with the browser, but finishes an installation first.

The pages are those for Windows 98, as no others are kept, and some of their texts
speak of it. Windows 7 has a page in its Control Panel instead of a site, and Windows
2000 has no Internet Explorer in its session yet: neither is changed.

## Limits

- As on a real PC, in Windows 98 the address is not found without a network connection.
- An update cannot be removed again; there are no licence texts.
- **Show Installed Updates** has none of Flatpak; the installation history has them.
- Download times assume 1 MB a second.
- Windows 98's own files are not updated.

`yesterdesk-9x/tools/test_windows_update.py` tests the site with stand-ins for `apt` and Flatpak.
