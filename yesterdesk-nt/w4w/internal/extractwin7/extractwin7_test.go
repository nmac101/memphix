package extractwin7

import (
	"strings"
	"testing"

	"yesterdesk-nt/w4w/internal/omap"
)

// Notepad is in two components, and the setup needs both with their strings.
func TestNotepadComponents(t *testing.T) {
	all := apps
	defer func() { apps = all }()
	apps = []appGroup{{toolsGroup, archApps("amd64", "notepad.exe")}}
	paths := omap.New[string, string]()
	add := func(stem, file string) {
		for _, p := range []string{"windows/winsxs/" + stem + "/" + file, "windows/winsxs/manifests/" + stem + ".manifest"} {
			paths.Set(p, p)
		}
	}
	for _, name := range []string{"notepad", "notepadwin"} {
		add("amd64_microsoft-windows-"+name+"_31bf3856ad364e35_6.1.7600.16385_none_0123456789abcdef", "notepad.exe")
		add("amd64_microsoft-windows-"+name+".resources_31bf3856ad364e35_6.1.7600.16385_en-us_0123456789abcdef", "notepad.exe.mui")
	}
	var got []string
	for _, key := range appComponents(paths, "en-US").Keys() {
		got = append(got, key.stem[:strings.Index(key.stem, "_31bf")])
	}
	if len(got) != 4 {
		t.Errorf("components: %v", got)
	}
}
