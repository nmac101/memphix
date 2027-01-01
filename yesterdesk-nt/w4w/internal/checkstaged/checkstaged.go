// Package checkstaged is `w4w check-staged`: reject executable, font,
// media and hive material from the Git index, in and under the current folder
// (run it in yesterdesk-nt/).
//
// The only binaries allowed are our own icons, .ico files under resources/.
package checkstaged

import (
	"bytes"
	"fmt"
	"os"
	"strings"
	"unicode/utf8"

	"yesterdesk-nt/w4w/internal/pypath"
	"yesterdesk-nt/w4w/internal/pystr"
	"yesterdesk-nt/w4w/internal/textenc"
	"yesterdesk-nt/w4w/internal/winerun"
)

func output(cmd ...string) []byte {
	out, _, err := winerun.Output(winerun.Opts{Check: true}, cmd...)
	if err != nil {
		panic(err)
	}
	return out
}

// Main runs `w4w check-staged`.
func Main(args []string) int {
	paths := bytes.Split(output("git", "diff", "--cached", "--name-only", "--relative", "-z", "--diff-filter=ACMR"), []byte{0})
	for _, raw := range paths {
		if len(raw) == 0 {
			continue
		}
		// raw.decode(): a name that is not UTF-8 stops the script.
		if !utf8.Valid(raw) {
			panic(fmt.Errorf("'utf-8' codec can't decode %s", pystr.Repr(textenc.Latin1(raw))))
		}
		name := string(raw)
		content := output("git", "show", ":./"+name)
		parent := pypath.Parent(name)
		image := parent == "resources" && pypath.Suffix(name) == ".ico" && bytes.HasPrefix(content, []byte{0, 0, 1, 0})
		first := ""
		if parts := pypath.Parts(name); len(parts) > 0 {
			first = parts[0]
		}
		suffix := strings.ToLower(pypath.Suffix(name))
		refused := false
		switch first {
		case "localres", ".local", "runtime", "build", "vendor":
			refused = true
		}
		switch suffix {
		case ".exe", ".dll", ".msstyles", ".ttf", ".ttc", ".fon", ".iso", ".cab", ".hiv":
			refused = true
		}
		if bytes.HasPrefix(content, []byte("MZ")) || bytes.HasPrefix(content, []byte("regf")) ||
			(bytes.IndexByte(content, 0) >= 0 && !image) {
			refused = true
		}
		if refused {
			fmt.Fprintf(os.Stderr, "Refusing local or binary artifact in index: %s\n", name)
			return 1
		}
	}
	return 0
}
