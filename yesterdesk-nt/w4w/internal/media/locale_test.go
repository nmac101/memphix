package media

import (
	"os"
	"path/filepath"
	"testing"
)

func TestLocale(t *testing.T) {
	for langid, want := range map[uint32]string{0x816: "pt_PT.UTF-8", 0x411: "ja_JP.UTF-8", 0x1: "en_US.UTF-8"} {
		if got := Locale(assets(t, langid)); got != want {
			t.Errorf("%#x: %s", langid, got)
		}
	}
	dir := assets(t, 0x409) // Windows 7's own files are neutral or English
	if err := os.WriteFile(filepath.Join(dir, "media.json"), []byte(`{"lang": "en", "ui_language": "pt-BR"}`), 0o666); err != nil {
		t.Fatal(err)
	}
	if got := Locale(dir); got != "pt_BR.UTF-8" {
		t.Error(got)
	}
}
