// Command w4w runs yesterdesk-nt's tools, one subcommand each.
package main

import (
	"fmt"
	"os"

	"yesterdesk-nt/w4w/internal/checkstaged"
	"yesterdesk-nt/w4w/internal/create"
	"yesterdesk-nt/w4w/internal/daclbackup"
	"yesterdesk-nt/w4w/internal/display"
	"yesterdesk-nt/w4w/internal/exit"
	"yesterdesk-nt/w4w/internal/extract"
	"yesterdesk-nt/w4w/internal/extractreactos"
	"yesterdesk-nt/w4w/internal/extractwin2k"
	"yesterdesk-nt/w4w/internal/extractwin7"
	"yesterdesk-nt/w4w/internal/extras"
	"yesterdesk-nt/w4w/internal/hivetoreg"
	"yesterdesk-nt/w4w/internal/manifests"
	"yesterdesk-nt/w4w/internal/media"
	"yesterdesk-nt/w4w/internal/migrate"
	"yesterdesk-nt/w4w/internal/patchstate"
	"yesterdesk-nt/w4w/internal/pins"
	"yesterdesk-nt/w4w/internal/progress"
	"yesterdesk-nt/w4w/internal/reactos"
	"yesterdesk-nt/w4w/internal/scripttools"
	"yesterdesk-nt/w4w/internal/setuptool"
	"yesterdesk-nt/w4w/internal/shared"
	"yesterdesk-nt/w4w/internal/sharerights"
	"yesterdesk-nt/w4w/internal/showrights"
	"yesterdesk-nt/w4w/internal/stage"
	"yesterdesk-nt/w4w/internal/win2k"
	"yesterdesk-nt/w4w/internal/win7"
	"yesterdesk-nt/w4w/internal/winehold"
	"yesterdesk-nt/w4w/internal/wineinstall"
	"yesterdesk-nt/w4w/internal/xpcomponents"
	"yesterdesk-nt/w4w/internal/xpnetwork"
	"yesterdesk-nt/w4w/internal/xpreg"
	"yesterdesk-nt/w4w/internal/xpschemes"
)

type command struct {
	name  string
	about string
	main  func([]string) int
}

var commands = []command{
	{"extract", "extract XP's files from your own ISO", extract.Main},
	{"extract-win7", "extract Windows 7's files from your own ISO", extractwin7.Main},
	{"extract-win2k", "extract Windows 2000's files from your own ISO", extractwin2k.Main},
	{"extract-reactos", "download ReactOS and extract its shell's files", extractreactos.Main},
	{"media", "the language of extracted XP files", media.Main},
	{"manifests", "Windows 7 component manifests as a .reg file", manifests.Main},
	{"create", "create an XP shell prefix", create.Main},
	{"stage", "restore an XP shell prefix after a Wine update", stage.Main},
	{"extras", "XP Explorer's additions in an XP shell prefix", extras.Main},
	{"display", "theme, Start menu, DPI and font smoothing", display.Main},
	{"migrate", "move a 32-bit XP prefix to a WoW64 one", migrate.Main},
	{"hive-to-reg", "export shell keys of local XP hives", hivetoreg.Main},
	{"win7", "create or stage a Windows 7 shell prefix", win7.Main},
	{"reactos", "create or stage a ReactOS shell prefix", reactos.Main},
	{"win2k", "create or stage a Windows 2000 shell prefix", win2k.Main},
	{"xp-components", "XP's accessories and games", xpcomponents.Main},
	{"xp-network", "XP's network components", xpnetwork.Main},
	{"xp-schemes", "XP's color schemes for Display Properties", xpschemes.Main},
	{"pins", "the left column of XP's Start menu", pins.Main},
	{"xpreg", "registry entries of XP's self-registration", xpreg.Main},
	{"patch-state", "find and apply the missing patches of a series", patchstate.Main},
	{"progress", "run a build and show only how far it is", progress.Main},
	{"check-staged", "the pre-commit check of the Git index", checkstaged.Main},
	{"dacl-backup", "save and restore Wine's stored access lists", daclbackup.Main},
	{"share-rights", "let visitors read what was shared before", sharerights.Main},
	{"show-rights", "what Linux and XP say about paths' rights", showrights.Main},
	{"json-get", "a value of a JSON file, for the shell scripts", scripttools.JSONGet},
	{"session-config", "scripts/setup.sh's session settings", scripttools.SessionConfig},
	{"setup-tool", "the settings window's updates and shells", setuptool.Main},
	{"greeter-dpi", "scripts/setup.sh's greeter DPI", scripttools.GreeterDPI},
	{"xattr-probe", "scripts/setup.sh's ea_inode check", scripttools.XattrProbe},
	{"shared", "one prefix for the programs of all shells", shared.Main},
	{"wine-install", "replace .local/wine-install once nothing runs from it", wineinstall.Main},
	{"wine-hold", "keep Wine from updating an outdated prefix by itself", winehold.Main},
	{"extract-version", "EXTRACT_VERSION of extract-win7 and extract-win2k", scripttools.ExtractVersion},
}

func usage() {
	fmt.Fprintln(os.Stderr, "usage: w4w COMMAND [ARG...]")
	fmt.Fprintln(os.Stderr, "")
	fmt.Fprintln(os.Stderr, "Commands:")
	for _, c := range commands {
		fmt.Fprintf(os.Stderr, "  %-16s %s\n", c.name, c.about)
	}
}

func main() {
	if len(os.Args) < 2 {
		usage()
		os.Exit(2)
	}
	for _, c := range commands {
		if c.name == os.Args[1] {
			os.Exit(exit.Run("w4w "+c.name, func() int { return c.main(os.Args[2:]) }))
		}
	}
	fmt.Fprintf(os.Stderr, "w4w: unknown command %q\n\n", os.Args[1])
	usage()
	os.Exit(2)
}
