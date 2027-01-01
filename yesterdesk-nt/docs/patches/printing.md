# printing: printing

These patches make winspool match CUPS queues, jobs and settings.

## `winspool-follow-cups`

Scope: every program (no opt-in)

winspool: winspool implements FindFirstPrinterChangeNotification and related functions, and keeps up with CUPS printers being added, changed and removed.

- "Printers and Faxes" shows the CUPS printers.
- winspool gives up fetching a PPD (PostScript Printer Description) after 2 seconds.

Source: LunaticOS 0193.

## `winspool-property-sheets`

Scope: every program (no opt-in)

winspool: winspool adds DevicePropertySheets and DocumentPropertySheets. The printer "Properties" and "Printing Preferences" dialogs open.

Source: LunaticOS 0194.

## `wineps-report-ok`

Scope: every program (no opt-in)

wineps: wineps keeps the choices made when the user presses OK on the property page.

Source: LunaticOS 0195.

## `winspool-cups-jobs`

Scope: every program (no opt-in)

winspool: EnumJobs returns the CUPS print jobs. The jobs appear in the XP queue window.

Source: LunaticOS 0196.

## `winspool-cups-changes`

Scope: every program (no opt-in)

winspool: winspool passes printer pause and job cancel from XP on to CUPS.

Source: LunaticOS 0197.

## `winspool-cups-default`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

winspool: "Set as Default Printer" sets the CUPS default printer.

Source: LunaticOS 0198.

## `winspool-cups-delete`

Scope: requests to CUPS: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

winspool: deleting a printer in XP also deletes the CUPS queue.

Source: LunaticOS 0199.

## `localspl-cups-job-title-length`

Scope: every program (no opt-in)

localspl: localspl passes the whole title to a CUPS print job, including a non-ASCII title.

Before: localspl passed the size of the conversion destination as len + 3 + 1, and the title of the XP test page "テスト ページ" (Test Page) became "テスト " (Test).

By default, the file name of cups-pdf comes from %%Title in the PostScript, which wineps writes in the ANSI code page. So `scripts/setup.sh` sets TitlePref of the PDF printer to 1, and the file name comes from the job title ("テスト_ページ-job_23.pdf" (Test_Page-job_23.pdf)).

This was fixed while checking the imported patches.

## `winspool-no-network-look-at-start`

Scope: every program that loads winspool.drv

winspool: a program that loads the printing component (Notepad, WordPad and so on) no longer spends 1 second searching for network printers at every start.

How it works:

- winspool asks CUPS only for the queues that CUPS holds and the default printer.
- If the answer is the same as at the last import, winspool does not import.
- winspool searches the network in the background, at most once every 5 minutes, without making the program wait.
- Added, changed and removed queues still take effect at the next start, as before.

Evidence: `tests/print-list.c`. Notepad startup went from 1.28 to 0.29 seconds (Fedora 45).

## `winspool-load-printers-outside-dllmain`

Scope: every program (no opt-in)

winspool: winspool does not load printers while the DLL (dynamic-link library) is being loaded (DllMain). It loads them only once, in a separate thread or at the first printer call.

Before: while holding the loader lock, winspool waited indefinitely for a mutex held by another process, and also waited for the CUPS response. During that time, other threads could not load DLLs.

- The result of EnumPrinters right after loading is the same as before.
- This patch continues `winspool-no-network-look-at-start`.

Evidence: `tests/print-list.c`.

## `winspool-cups-without-varargs`

Scope: every program (no opt-in)

winspool: winspool does not use `httpAssembleURIf`, and treats `httpSetTimeout` as optional.

Before: Box64 0.4.4 could not pass these 2 functions to the ARM64 libcups, and CUPS could not be used at all (printing did not work on ARM64).

## `wineps-cff-outlines`

Scope: every program (no opt-in)

wineps: wineps prints the characters of OpenType fonts that have CFF (Compact Font Format) outlines (Noto Sans CJK and so on).

Before: wineps read only the `glyf` table, and characters became blanks that had only their width. When such a font substituted for the default font of XP Notepad, a blank page came out.

## `winspool-changed-queues-at-start`

Scope: every program (no opt-in)

winspool: a starting program reloads the printers if the CUPS queues have changed, even after another program has already loaded the printers.

- winspool gives up after 0.5 seconds when CUPS does not answer.

Before: while a program that can print was running, added printers did not appear and removed printers remained.

Source: LunaticOS L0058.
