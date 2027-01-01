package xpprefix

import (
	"os"
	"path/filepath"
	"testing"
)

// The folder is named in the media's language, and the English one goes.
func TestAccessoryLinkInTheLanguageOfTheMedia(t *testing.T) {
	assets, prefix := t.TempDir(), t.TempDir()
	inf := "[Hypertrm]\nProfileItems = Gone, Link\n[Gone]\nName = %NAME%,2\nSubDir = Old\n" +
		"[Link]\nName = %NAME%\nCmdLine = 16422, NT, hypertrm.exe\nSubDir = %DIR%\n" +
		"[Strings]\nNAME = \"HyperTerminal\"\nDIR = \"Zubeh\xf6r\\Kommunikation\"\n"
	old := filepath.Join(prefix, "drive_c/ProgramData/Microsoft/Windows/Start Menu/Programs/Accessories/Communications/Network Connections.lnk")
	for path, text := range map[string]string{filepath.Join(assets, "accessories/communic.inf"): inf, old: ""} {
		if err := os.MkdirAll(filepath.Dir(path), 0o755); err != nil {
			t.Fatal(err)
		}
		if err := os.WriteFile(path, []byte(text), 0o644); err != nil {
			t.Fatal(err)
		}
	}
	want := programs + `\Zubehör\Kommunikation\Network Connections.lnk`
	if got := accessoryLink(assets, prefix, communications, "Network Connections.lnk"); got != want {
		t.Errorf("accessoryLink = %s, want %s", got, want)
	}
	if _, err := os.Stat(filepath.Dir(filepath.Dir(old))); err == nil {
		t.Error("the English folder is still there")
	}
}
