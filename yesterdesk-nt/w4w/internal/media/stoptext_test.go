package media

import (
	"encoding/binary"
	"testing"

	"yesterdesk-nt/w4w/internal/textenc"
)

// messageTable has one block for each message.
func messageTable(ids []uint32, wide bool, texts ...string) []byte {
	word := binary.LittleEndian.AppendUint32
	head, body := word(nil, uint32(len(ids))), []byte(nil)
	for i, id := range ids {
		data, flag := []byte(texts[i]), uint16(0)
		if wide {
			data, flag = textenc.UTF16LEBytes(texts[i]), 1
		}
		head = word(word(word(head, id), id), uint32(4+12*len(ids)+len(body)))
		body = binary.LittleEndian.AppendUint16(body, uint16(4+len(data)))
		body = append(binary.LittleEndian.AppendUint16(body, flag), data...)
	}
	return append(head, body...)
}

func TestStopText(t *testing.T) {
	ids := []uint32{1, 0x7b, 0x8000007f}
	table := messageTable(ids, false, "A_NAME\r\n", "Mem\xa2ria\r\n\r\ndois\r\n", "ReactOS\r\n")
	got, err := stopText(table, true)
	if want := "@7b\nMemória\n\ndois\n@4000007f\nReactOS\n"; err != nil || got != want {
		t.Errorf("got %q, %v", got, err)
	}
	if got, err := stopText(table, false); got != "" || err != nil {
		t.Errorf("a code page that is not known: %q, %v", got, err)
	}
	if got, _ := stopText(messageTable(ids[1:2], true, "Más"), false); got != "@7b\nMás\n" {
		t.Errorf("UTF-16: %q", got)
	}
	if got, _ := stopText(messageTable(ids[1:2], true, "停止"), false); got != "" {
		t.Errorf("letters that the font has not got: %q", got)
	}
	for end := range table {
		if _, err := stopText(table[:end], true); err == nil {
			t.Errorf("a table cut at %d is no error", end)
		}
	}
}
