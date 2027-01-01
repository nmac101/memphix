package pins

import (
	"os"
	"path/filepath"
	"testing"
)

// A prefix without the key: regedit, which would wait for an answer, is not run.
func TestRecentPinsWithoutKey(t *testing.T) {
	dir := t.TempDir()
	wine, ran := filepath.Join(dir, "wine"), filepath.Join(dir, "regedit-ran")
	script := "#!/bin/sh\n[ \"$1\" = reg ] && exit 1\ntouch '" + ran + "'\n"
	if err := os.WriteFile(wine, []byte(script), 0o755); err != nil {
		t.Fatal(err)
	}
	if pins, stood := recentPins(os.Environ(), wine); pins != nil || stood {
		t.Errorf("recentPins = %q, %v", pins, stood)
	}
	if _, err := os.Stat(ran); err == nil {
		t.Error("regedit ran")
	}
}
