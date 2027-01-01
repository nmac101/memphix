package patchstate

import (
	"os"
	"path/filepath"
	"regexp"
	"runtime"
	"strings"
	"testing"
)

// TestPatchLayout checks wine/patches of this checkout against its series
// file and docs/patches: every patch is FOLDER/NAME.patch, is in the
// series once and has one heading in docs/patches/FOLDER.md, and no two
// patches share a name (the name is how a patch is referred to).
func TestPatchLayout(t *testing.T) {
	_, file, _, _ := runtime.Caller(0)
	root := filepath.Join(filepath.Dir(file), "..", "..", "..")
	patches := filepath.Join(root, "wine", "patches")
	seriesText, err := os.ReadFile(filepath.Join(patches, "series"))
	if err != nil {
		t.Skip("no wine/patches beside this source")
	}

	folderOf := map[string]string{} // name -> folder, from the files
	folders, err := os.ReadDir(patches)
	if err != nil {
		t.Fatal(err)
	}
	for _, folder := range folders {
		if !folder.IsDir() {
			if strings.HasSuffix(folder.Name(), ".patch") {
				t.Errorf("%s is not in a folder", folder.Name())
			}
			continue
		}
		files, err := os.ReadDir(filepath.Join(patches, folder.Name()))
		if err != nil {
			t.Fatal(err)
		}
		for _, f := range files {
			name, isPatch := strings.CutSuffix(f.Name(), ".patch")
			if f.IsDir() || !isPatch {
				t.Errorf("%s/%s is not a patch", folder.Name(), f.Name())
				continue
			}
			if name[0] >= '0' && name[0] <= '9' {
				t.Errorf("%s/%s: a patch's name does not start with a number", folder.Name(), f.Name())
			}
			if other, dup := folderOf[name]; dup {
				t.Errorf("%s is in %s and in %s", name, other, folder.Name())
			}
			folderOf[name] = folder.Name()
		}
	}

	inSeries := map[string]bool{}
	for _, line := range strings.Split(string(seriesText), "\n") {
		line = strings.TrimSpace(line)
		if line == "" || strings.HasPrefix(line, "#") {
			continue
		}
		folder, rest, _ := strings.Cut(line, "/")
		name, isPatch := strings.CutSuffix(rest, ".patch")
		switch {
		case !isPatch || strings.Contains(rest, "/"):
			t.Errorf("series: %q is not FOLDER/NAME.patch", line)
		case folderOf[name] != folder:
			t.Errorf("series: %s has no file", line)
		case inSeries[name]:
			t.Errorf("series: %s is there twice", line)
		}
		inSeries[name] = true
	}
	for name, folder := range folderOf {
		if !inSeries[name] {
			t.Errorf("%s/%s.patch is not in the series", folder, name)
		}
	}

	docs, err := filepath.Glob(filepath.Join(root, "docs", "patches", "*.md"))
	if err != nil || len(docs) == 0 {
		t.Fatal("no docs/patches/*.md beside this source")
	}
	heading := regexp.MustCompile("(?m)^## `([^`]+)`$")
	inDoc := map[string]bool{}
	for _, path := range docs {
		doc, err := os.ReadFile(path)
		if err != nil {
			t.Fatal(err)
		}
		section := strings.TrimSuffix(filepath.Base(path), ".md")
		for _, m := range heading.FindAllStringSubmatch(string(doc), -1) {
			name := m[1]
			switch folder, known := folderOf[name]; {
			case !known:
				t.Errorf("docs/patches/%s.md lists %s, which is not a patch", section, name)
			case folder != section:
				t.Errorf("docs/patches/%s.md lists %s; the file is in %s", section, name, folder)
			case inDoc[name]:
				t.Errorf("docs/patches lists %s twice", name)
			}
			inDoc[name] = true
		}
	}
	for name, folder := range folderOf {
		if !inDoc[name] {
			t.Errorf("docs/patches/%s.md does not list %s", folder, name)
		}
	}
}
