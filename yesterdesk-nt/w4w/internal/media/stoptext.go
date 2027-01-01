package media

import (
	"fmt"
	"os"
	"strings"

	"yesterdesk-nt/w4w/internal/pe"
	"yesterdesk-nt/w4w/internal/textenc"
)

// rtMessageTable is the resource type of the messages in ntoskrnl.exe.
const rtMessageTable = 11

// cp850 are the signs from 0x80 on of the code page that western versions have at boot.
var cp850 = []rune("ÇüéâäàåçêëèïîìÄÅÉæÆôöòûùÿÖÜø£Ø×ƒáíóúñÑªº¿®¬½¼¡«»░▒▓│┤ÁÂÀ©╣║╗╝¢¥┐└┴┬├─┼ãÃ╚╔╩╦╠═╬¤" +
	"ðÐÊËÈıÍÎÏ┘┌█▄¦Ì▀ÓßÔÒõÕµþÞÚÛÙýÝ¯´\u00ad±‗¾¶§÷¸°¨·¹³²■\u00a0")

// western are the primary languages whose boot code page is 850 or, with the same letters, 437.
var western = map[uint32]bool{0x03: true, 0x06: true, 0x07: true, 0x09: true, 0x0a: true, 0x0b: true, 0x0c: true,
	0x0f: true, 0x10: true, 0x13: true, 0x14: true, 0x16: true, 0x1d: true}

// stopMessages are the lines of the blue screen and the one stop code of
// yesterdesk-shared/screen/stop-screen.cpp with steps of its own.
// ReactOS gives the lines another severity than Microsoft.
var stopMessages = map[uint32]uint32{0x7b: 0x7b, 0x4000007f: 0x4000007f, 0x40000081: 0x40000081, 0x40000082: 0x40000082,
	0x40000083: 0x40000083, 0x8000007f: 0x4000007f, 0x80000081: 0x40000081, 0x80000082: 0x40000082, 0x80000083: 0x40000083}

// StopText writes the wording of the blue screen to OUT, from the message
// table of KERNEL, the medium's own ntoskrnl.exe. Without it, or where the
// boot font has not got the language's letters, there is no file and the
// screen has words of its own.
func StopText(kernel, out string) {
	if err := writeStopText(kernel, out); err != nil {
		fmt.Fprintf(os.Stderr, "The stop screen keeps its own words: %v\n", err)
	}
}

func writeStopText(kernel, out string) error {
	languages, err := ResourceLanguages(kernel, rtMessageTable)
	if err != nil || len(languages) == 0 {
		return err
	}
	tables, err := ResourcePayloads(kernel, rtMessageTable, languages[0])
	if err != nil || len(tables) == 0 {
		return err
	}
	text, err := stopText(tables[0].Data, western[languages[0]&0x3ff])
	if err != nil || text == "" {
		return err
	}
	return os.WriteFile(out, []byte(text), 0o666)
}

func stopText(table []byte, western bool) (string, error) {
	invalid := fmt.Errorf("invalid message table")
	if len(table) < 4 {
		return "", invalid
	}
	var out strings.Builder
	for i := 0; i < int(pe.U32(table, 0)); i++ {
		if 16+12*i > len(table) {
			return "", invalid
		}
		low, high, at := pe.U32(table, 4+12*i), pe.U32(table, 8+12*i), int(pe.U32(table, 12+12*i))
		for id := uint64(low); id <= uint64(high); id++ {
			if at < 0 || at+4 > len(table) {
				return "", invalid
			}
			length := int(pe.U16(table, at))
			if length < 4 || at+length > len(table) {
				return "", invalid
			}
			data, wide := table[at+4:at+length], pe.U16(table, at+2)&1 != 0
			at += length
			name, ok := stopMessages[uint32(id)]
			if !ok {
				continue
			}
			var line string
			if wide {
				line = textenc.UTF16LE(data)
			} else {
				var letters strings.Builder
				for _, c := range data {
					if c < 0x80 {
						letters.WriteByte(c)
					} else if western {
						letters.WriteRune(cp850[c-0x80])
					} else {
						return "", nil
					}
				}
				line = letters.String()
			}
			line = strings.TrimRight(strings.ReplaceAll(line, "\r\n", "\n"), "\n\x00 ")
			for _, c := range line {
				if c > 0xff {
					return "", nil
				}
			}
			fmt.Fprintf(&out, "@%x\n%s\n", name, line)
		}
	}
	return out.String(), nil
}
