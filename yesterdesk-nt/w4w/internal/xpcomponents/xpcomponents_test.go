package xpcomponents

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// Windows 7's shell writes C:\Users into the registry, while Wine's folder is
// "users": the templates must not go to a second folder.
func TestTemplatesInTheFolderOnDisk(t *testing.T) {
	prefix := t.TempDir()
	profile := filepath.Join(prefix, "drive_c/users/me/AppData/Roaming")
	if err := os.MkdirAll(profile, 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.Mkdir(filepath.Join(prefix, "dosdevices"), 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.Symlink("../drive_c", filepath.Join(prefix, "dosdevices/c:")); err != nil {
		t.Fatal(err)
	}
	value := `"Templates"="C:\\Users\\Me\\AppData\\Roaming\\Microsoft\\Windows\\Templates"` + "\n"
	if err := os.WriteFile(filepath.Join(prefix, "user.reg"), []byte(value), 0o644); err != nil {
		t.Fatal(err)
	}
	want := filepath.Join(prefix, "dosdevices/c:/users/me/AppData/Roaming/Microsoft/Windows/Templates")
	if got := Templates(prefix, "me"); got != want {
		t.Errorf("Templates = %s, want %s", got, want)
	}
}

// A Portuguese WORDPAD.INF: .rtf files open in the folder that is there.
func TestRegistryFolders(t *testing.T) {
	c := Components[0]
	text := "[" + c.Names[0] + "]\nAddReg=reg\n[reg]\n" +
		`HKCR,rtffile\shell\open\command,,,"""%24%\%PROGRAMF%\%ACCESSOR%\WORDPAD.EXE"" ""%%1"""` +
		"\n" + `HKLM,Soft,Stub,,"%17%\unregmp2.exe %25%"` +
		"\n[Strings]\nPROGRAMF=\"Programas\"\nACCESSOR=\"Windows NT\"\n"
	out := strings.Join(Registry(map[string]*Inf{c.INF: NewInf(text)}, "u"), "")
	for _, want := range []string{`C:\\Program Files\\Windows NT\\WORDPAD.EXE`, `C:\\windows\\inf\\unregmp2.exe C:\\windows`} {
		if !strings.Contains(out, want) {
			t.Errorf("no %s in %s", want, out)
		}
	}
}
