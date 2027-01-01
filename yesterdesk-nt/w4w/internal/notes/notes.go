// Package notes writes what an installation does to the file that
// YESTERDESK_NT_PROGRESS names, a line for each thing done: the name of a
// file that was copied, or an empty line for a program that has run.
// session/yesterdesk-nt makes the percentage and the file shown from them.
package notes

import (
	"bytes"
	"os"
	"path"
	"strings"
)

var log = open()

func open() *os.File {
	name := os.Getenv("YESTERDESK_NT_PROGRESS")
	if name == "" {
		return nil
	}
	f, _ := os.OpenFile(name, os.O_WRONLY|os.O_APPEND|os.O_CREATE, 0o666)
	return f
}

// Wanted reports whether anybody reads the notes.
func Wanted() bool { return log != nil }

// File notes the file NAME (a path), and Ran a program.
func File(name string) {
	if log != nil {
		log.WriteString(strings.ReplaceAll(path.Base(name), "\n", " ") + "\n")
	}
}
func Ran() {
	if log != nil {
		log.WriteString("\n")
	}
}

// Archive reads the output of 7z -bb1, which names each file as "- PATH".
type Archive struct{ rest []byte }

func (a *Archive) Write(data []byte) (int, error) {
	a.rest = append(a.rest, data...)
	for {
		end := bytes.IndexByte(a.rest, '\n')
		if end < 0 {
			return len(data), nil
		}
		if line := string(a.rest[:end]); strings.HasPrefix(line, "- ") {
			File(line[2:])
		}
		a.rest = a.rest[end+1:]
	}
}

// Download notes NAME for each MB that arrives.
type Download struct {
	Name string
	left int
}

func (d *Download) Write(data []byte) (int, error) {
	for d.left += len(data); d.left >= 1<<20; d.left -= 1 << 20 {
		File(d.Name)
	}
	return len(data), nil
}
