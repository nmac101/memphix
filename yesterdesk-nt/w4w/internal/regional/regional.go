// Package regional puts Windows's own regional data (date, time, number and
// currency formats, day and month names) into the locale.nls that Wine reads.
// Wine's comes from the CLDR, which differs from Windows in most locales.
package regional

import (
	"encoding/binary"
	"fmt"
	"os"
	"path/filepath"
	"regexp"
	"strconv"
	"strings"
	"unicode/utf16"

	"yesterdesk-nt/w4w/internal/shellprefix"
)

var le = binary.LittleEndian

// Fields of a locale's record (NLS_LOCALE_DATA in Wine's winternl.h).
const (
	language   = 0x08
	firstDay   = 0x1a
	timeFormat = 0x58
	shortDate  = 0x5c
	longDate   = 0x60
	yearMonth  = 0x64
	monthDay7  = 0x104 // Windows 7: one string
	monthDay   = 0x140 // Wine (Windows 10): a list
)

var (
	// numbers are 16-bit fields.
	numbers = []int{0x0c, 0x0e, 0x10, 0x12, 0x14, 0x16, 0x1a, 0x1c, 0x20, 0x22, 0x78, 0xdc, 0xde}
	// texts are offsets of one string.
	texts = []int{0x24, 0x28, 0x2c, 0x30, 0x34, 0x38, 0x3c, 0x40, 0x44, 0x48, 0x4c, 0x50, 0x7c, 0x80, 0x88, 0x8c, 0x90,
		0x94, 0x98, 0xa0, 0xa4, 0xa8, 0xec, 0xf0, 0xf4, 0xf8, 0xfc, 0x100}
	// lists are offsets of an array of strings.
	lists = []int{0x54, timeFormat, shortDate, longDate, yearMonth, 0x68, 0xbc, 0xc0, 0xc4, 0xc8, 0xcc, 0xd0, 0x118, 0x11c}
)

// table is a locale.nls of Windows 7's or Wine's layout.
type table struct {
	data             []byte
	start            int // of the locale section
	count, size, rec int
	strings          int
}

func open(data []byte) (*table, error) {
	t := &table{data: data}
	if len(data) < 0x20 {
		return nil, fmt.Errorf("not a locale.nls")
	}
	t.start = int(le.Uint32(data[0x10:]))
	if t.start+0x44 > len(data) || string(data[t.start+0x0c:t.start+0x10]) != "NSDS" {
		return nil, fmt.Errorf("not a locale.nls")
	}
	h := data[t.start:]
	t.count, t.size = int(le.Uint16(h[0x20:])), int(le.Uint16(h[0x22:]))
	t.rec, t.strings = t.start+int(le.Uint32(h[0x24:])), t.start+int(le.Uint32(h[0x40:]))
	if t.size < 0x120 || t.rec+t.count*t.size > len(data) || t.strings > len(data) {
		return nil, fmt.Errorf("unknown locale.nls layout")
	}
	return t, nil
}

func (t *table) record(i int) []byte { return t.data[t.rec+i*t.size:][:t.size] }

// text is the string at OFFSET (in characters): its length, then the characters.
func (t *table) text(offset uint32) []uint16 {
	p := t.strings + 2*int(offset)
	return words(t.data[p+2:][:2*int(le.Uint16(t.data[p:]))])
}

func (t *table) list(offset uint32) [][]uint16 {
	p := t.strings + 2*int(offset)
	out := make([][]uint16, le.Uint16(t.data[p:]))
	for i := range out {
		out[i] = t.text(le.Uint32(t.data[p+2+4*i:]))
	}
	return out
}

func words(b []byte) []uint16 {
	out := make([]uint16, len(b)/2)
	for i := range out {
		out[i] = le.Uint16(b[2*i:])
	}
	return out
}

// pool is the strings to add, each once.
type pool struct {
	base  uint32 // characters before it
	data  []uint16
	known map[string]uint32
}

func (p *pool) add(w []uint16) uint32 {
	key := fmt.Sprint(w)
	if at, ok := p.known[key]; ok {
		return at
	}
	at := p.base + uint32(len(p.data))
	p.data, p.known[key] = append(p.data, w...), at
	return at
}

func (p *pool) text(s []uint16) uint32 {
	return p.add(append(append([]uint16{uint16(len(s))}, s...), 0))
}

func (p *pool) list(l [][]uint16) uint32 {
	w := []uint16{uint16(len(l))}
	for _, s := range l {
		at := p.text(s)
		w = append(w, uint16(at), uint16(at>>16))
	}
	return p.add(w)
}

// Merge is WINE's locale.nls with the values of WINDOWS's (Windows 7's or
// XP's) in every locale that both have.
func Merge(wine, windows []byte) (merged []byte, err error) {
	defer func() { // an offset outside the file
		if r := recover(); r != nil {
			merged, err = nil, fmt.Errorf("damaged locale.nls: %v", r)
		}
	}()
	t, err := open(append([]byte{}, wine...))
	if err != nil {
		return nil, err
	}
	end := int(le.Uint32(t.data[0x14:])) // the next section
	if t.size < monthDay+4 || end < t.strings || end > len(t.data) {
		return nil, fmt.Errorf("unknown layout of Wine's locale.nls")
	}
	p := &pool{base: uint32(end-t.strings) / 2, known: map[string]uint32{}}
	if w, e := open(windows); e == nil {
		byName := map[string][]byte{}
		for i := 0; i < w.count; i++ {
			r := w.record(i)
			byName[string(utf16.Decode(w.text(le.Uint32(r))))] = r
		}
		for i := 0; i < t.count; i++ {
			to := t.record(i)
			if from, ok := byName[string(utf16.Decode(t.text(le.Uint32(to))))]; ok {
				w.copy(to, from, p)
			}
		}
	} else if err := mergeXP(t, windows, p); err != nil {
		return nil, err
	}
	for len(p.data)%8 != 0 {
		p.data = append(p.data, 0)
	}
	added := make([]byte, 2*len(p.data))
	for i, c := range p.data {
		le.PutUint16(added[2*i:], c)
	}
	out := append(append(append([]byte{}, t.data[:end]...), added...), t.data[end:]...)
	for at := 0x14; at < 0x20; at += 4 {
		le.PutUint32(out[at:], le.Uint32(out[at:])+uint32(len(added)))
	}
	return out, nil
}

func (t *table) copy(to, from []byte, p *pool) {
	for _, f := range numbers {
		copy(to[f:f+2], from[f:f+2])
	}
	for _, f := range texts {
		at := le.Uint32(from[f:])
		if at != 0 {
			at = p.text(t.text(at))
		}
		le.PutUint32(to[f:], at)
	}
	for _, f := range lists {
		at := le.Uint32(from[f:])
		if at != 0 {
			at = p.list(t.list(at))
		}
		le.PutUint32(to[f:], at)
	}
	if t.size < monthDay {
		le.PutUint32(to[monthDay:], p.list([][]uint16{t.text(le.Uint32(from[monthDay7:]))}))
	}
}

// mergeXP reads XP's layout: pairs of a language and its record's offset in
// characters. A record starts with the offsets of its strings in a fixed
// order; single digits follow at fixed places. (Found by comparing its 171
// locales with the same locales of Windows 7.)
func mergeXP(t *table, windows []byte, p *pool) error {
	w := words(windows)
	if len(w) < 8 || w[2] != 12 {
		return fmt.Errorf("unknown locale.nls layout")
	}
	records := map[uint16][]uint16{}
	for i := 0; i < int(w[0])-1; i++ {
		e := w[6+4*i:]
		records[e[0]] = w[uint32(e[2])|uint32(e[3])<<16:]
	}
	for i := 0; i < t.count; i++ {
		to := t.record(i)
		r, ok := records[le.Uint16(to[language:])]
		if !ok || le.Uint16(to[0x18:]) == 0 { // not for neutral languages
			continue
		}
		// field is the strings between two offsets, the last one's end left out.
		field := func(n int) (out [][]uint16) {
			s := r[r[n]:r[n+1]]
			for from, at := 0, 0; at < len(s); at++ {
				if s[at] == 0 {
					out, from = append(out, s[from:at]), at+1
				}
			}
			for len(out) > 1 && len(out[len(out)-1]) == 0 {
				out = out[:len(out)-1]
			}
			return out
		}
		for f, n := range map[int]int{0x2c: 8, 0x30: 9, 0x34: 10, 0x38: 13, 0x3c: 17, 0x40: 18, 0x4c: 24, 0x50: 25} {
			le.PutUint32(to[f:], p.text(field(n)[0]))
		}
		for f, n := range map[int]int{timeFormat: 22, shortDate: 26, yearMonth: 28, longDate: 29} {
			le.PutUint32(to[f:], p.list(field(n)))
		}
		names := func(first, count, rotate int) (own, genitive [][]uint16, both bool) {
			for k := 0; k < count; k++ {
				f := field(first + (k+rotate)%count)
				own, genitive = append(own, f[0]), append(genitive, f[len(f)-1])
				both = both || len(f) > 1
			}
			return
		}
		days, _, _ := names(31, 7, 6) // XP's start with Monday
		short, _, _ := names(38, 7, 6)
		le.PutUint32(to[0xbc:], p.list(days))
		le.PutUint32(to[0xc0:], p.list(short))
		for k, first := range []int{45, 58} {
			own, genitive, both := names(first, 13, 0)
			le.PutUint32(to[0xc4+4*k:], p.list(own))
			at := uint32(0)
			if both {
				at = p.list(genitive)
			}
			le.PutUint32(to[0xcc+4*k:], at)
		}
		for f, n := range map[int]int{0x0c: 131, 0x0e: 136, 0x10: 140, 0x12: 146, 0x14: 148, 0x16: 134, 0x1a: 182, 0x1c: 184, 0x20: 127, 0x22: 138} {
			v := uint16(0)
			for _, c := range r[n : n+2] {
				if c < '0' || c > '9' {
					break
				}
				v = 10*v + c - '0'
			}
			if f == firstDay { // XP counts from Monday
				v = (v + 1) % 7
			}
			le.PutUint16(to[f:], v)
		}
	}
	return nil
}

// Defaults are the registry's formats (Control Panel\International) that Wine
// writes for the language LCID from DATA.
func Defaults(data []byte, lcid uint16) map[string]string {
	t, err := open(data)
	if err != nil {
		return nil
	}
	for i := 0; i < t.count; i++ {
		r := t.record(i)
		if le.Uint16(r[language:]) != lcid {
			continue
		}
		out := map[string]string{}
		for name, f := range map[string]int{"s1159": 0x4c, "s2359": 0x50, "sCurrency": 0x38, "sDecimal": 0x30, "sThousand": 0x34,
			"sList": 0x2c, "sMonDecimalSep": 0x3c, "sMonThousandSep": 0x40} {
			out[name] = string(utf16.Decode(t.text(le.Uint32(r[f:]))))
		}
		for name, f := range map[string]int{"sLongDate": longDate, "sShortDate": shortDate, "sTimeFormat": timeFormat,
			"sYearMonth": yearMonth, "sShortTime": 0x118} {
			if l := t.list(le.Uint32(r[f:])); len(l) > 0 {
				out[name] = string(utf16.Decode(l[0]))
			}
		}
		for name, f := range map[string]int{"iFirstWeekOfYear": 0x1c, "iMeasure": 0x20, "iDigits": 0x0c,
			"iLZero": 0x16, "NumShape": 0x22, "iNegNumber": 0x0e, "iCurrDigits": 0x10, "iCurrency": 0x12, "iNegCurr": 0x14} {
			out[name] = fmt.Sprint(le.Uint16(r[f:]))
		}
		out["iFirstDayOfWeek"] = fmt.Sprint((le.Uint16(r[firstDay:]) + 6) % 7)
		return out
	}
	return nil
}

// Name is the merged file in a Wine prefix (Wine's ntdll-external-locale-data).
const Name = "yesterdesk-locale.nls"

// Key is where the user's formats are.
const Key = `Control Panel\International`

// escaped is a character in Wine's user.reg.
var escaped = regexp.MustCompile(`\\(x[0-9a-f]{1,4}|.)`)

func registryText(raw string) string {
	return escaped.ReplaceAllStringFunc(strings.TrimSuffix(strings.TrimPrefix(raw, `"`), `"`), func(s string) string {
		if n, err := strconv.ParseUint(strings.TrimPrefix(s[1:], "x"), 16, 16); err == nil && s[1] == 'x' {
			return string(rune(n))
		}
		return s[1:]
	})
}

// Install writes PREFIX's locale.nls from Wine's and WINDOWS's file. Changed
// are the values to write in Key: those that still hold the old file's
// default, not the user's own choices. Without Windows's file (a setup from
// before it was copied) nothing changes.
func Install(wineRoot, prefix, windows string) (changed map[string]string, err error) {
	theirs, err := os.ReadFile(windows)
	if os.IsNotExist(err) {
		return nil, nil
	} else if err != nil {
		return nil, err
	}
	ours, err := os.ReadFile(filepath.Join(wineRoot, "share/wine/nls/locale.nls"))
	if err != nil {
		return nil, err
	}
	merged, err := Merge(ours, theirs)
	if err != nil {
		return nil, fmt.Errorf("%s: %w", windows, err)
	}
	path := filepath.Join(prefix, Name)
	old, err := os.ReadFile(path)
	if err != nil {
		old = ours
	}
	if string(old) == string(merged) {
		return nil, nil
	}
	current := shellprefix.RegistryValues(filepath.Join(prefix, "user.reg"), strings.ReplaceAll(Key, `\`, `\\`))
	id, _ := strconv.ParseUint(registryText(current["Locale"]), 16, 32)
	lcid := uint16(id)
	before, after := Defaults(old, lcid), Defaults(merged, lcid)
	changed = map[string]string{}
	for name, raw := range current {
		value := registryText(raw)
		if b, ok := before[name]; ok && b == value && after[name] != value {
			changed[name] = after[name]
		}
	}
	return changed, os.WriteFile(path, merged, 0o666)
}
