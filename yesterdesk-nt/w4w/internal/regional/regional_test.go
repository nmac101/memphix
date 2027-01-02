package regional

import (
	"encoding/binary"
	"os"
	"path/filepath"
	"testing"
	"unicode/utf16"
)

// file is a locale.nls with one locale: its long date, and one section after it.
func file(size int, name, long string) []byte {
	w := binary.LittleEndian
	p := &pool{known: map[string]uint32{}}
	p.text(nil)
	r := make([]byte, size)
	w.PutUint32(r, p.text(utf16.Encode([]rune(name))))
	w.PutUint16(r[language:], 0x0816)
	w.PutUint16(r[0x18:], 1)
	w.PutUint32(r[longDate:], p.list([][]uint16{utf16.Encode([]rune(long))}))
	h := make([]byte, 0x44)
	copy(h[0x0c:], "NSDS")
	w.PutUint16(h[0x20:], 1)
	w.PutUint16(h[0x22:], uint16(size))
	w.PutUint32(h[0x24:], 0x44)
	w.PutUint32(h[0x40:], uint32(0x44+size))
	out := make([]byte, 0x20)
	w.PutUint32(out[0x10:], 0x20)
	out = append(append(out, h...), r...)
	for _, c := range p.data {
		out = w.AppendUint16(out, c)
	}
	for at := 0x14; at < 0x20; at += 4 {
		w.PutUint32(out[at:], uint32(len(out)))
	}
	return append(out, "next"...)
}

func TestInstall(t *testing.T) {
	root, prefix, windows := t.TempDir(), t.TempDir(), filepath.Join(t.TempDir(), "locale.nls")
	write := func(path string, data []byte) {
		if err := os.MkdirAll(filepath.Dir(path), 0o777); err != nil {
			t.Fatal(err)
		}
		if err := os.WriteFile(path, data, 0o666); err != nil {
			t.Fatal(err)
		}
	}
	write(filepath.Join(root, "share/wine/nls/locale.nls"), file(0x148, "pt-PT", "d 'de' MMMM, €"))
	write(filepath.Join(prefix, "user.reg"), []byte("WINE REGISTRY Version 2\n\n[Control Panel\\\\International] 1\n"+
		"\"Locale\"=\"00000816\"\n\"sLongDate\"=\"d 'de' MMMM, \\x20ac\"\n\"sList\"=\"mine\"\n"))
	if changed, err := Install(root, prefix, windows); err != nil || changed != nil {
		t.Errorf("without Windows's file: %v %v", changed, err)
	}
	write(windows, file(0x130, "pt-PT", "d' de 'MMMM"))
	changed, err := Install(root, prefix, windows)
	if err != nil || len(changed) != 1 || changed["sLongDate"] != "d' de 'MMMM" {
		t.Errorf("changed %v %v", changed, err)
	}
	merged, err := os.ReadFile(filepath.Join(prefix, Name))
	if err != nil {
		t.Fatal(err)
	}
	if got := Defaults(merged, 0x0816)["sLongDate"]; got != "d' de 'MMMM" {
		t.Errorf("merged %q", got)
	}
	if at := binary.LittleEndian.Uint32(merged[0x14:]); string(merged[at:]) != "next" {
		t.Errorf("the next section moved: %q", merged[at:])
	}
	if again, err := Install(root, prefix, windows); err != nil || len(again) != 0 {
		t.Errorf("again: %v %v", again, err)
	}
	if _, err := Merge(merged, []byte("junk")); err == nil {
		t.Error("junk was read")
	}
}
