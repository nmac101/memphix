# Original features

yesterdesk-nt basically reproduces the look and behavior of Windows XP exactly. It has one feature that Windows does not have.

## Running Linux commands from the "Run" dialog

If you type a command such as `firefox` or `gedit ~/memo.txt` into the Win+R "Run" dialog, the Linux program starts. The feature needs no configuration and works in every shell.

- **A Windows target wins when the name is the same.** The feature searches the Linux `PATH` only for a name that matches no Windows program, no registration (App Paths) and no file. If the name is found in neither place, the usual error appears.
- A Flatpak application that is not in `PATH` can also be started by the last part of its `.desktop` file name (`app` for `org.example.App`).
- **A command that shows no window opens in a terminal.** Examples are `ls` and `top`.
  - The terminal stays open after the command ends until you press Enter, so that you can read the result.
  - The terminal closes immediately for a shell such as `bash` with no arguments, and for a program registered as a terminal application, such as `htop`.
  - The `Terminal` key of the `.desktop` file decides whether to open a terminal. If there is no such key, the libraries that the program uses decide. A program that cannot be classified opens in a terminal.
- The feature passes arguments to the program unchanged. The only replacement is `~/`, which becomes the home folder.
- Shell syntax such as `|`, `>`, `*` and `$HOME` does not work. To use shell syntax, type `sh -c "..."`.

How it works: `linuxrun.dll` (`xp-explorer/helpers/linuxrun.c`) acts as a ShellExecute hook (`IShellExecuteHook`) and runs only inside the shell's process. See [architecture.md](architecture.md) for details.
