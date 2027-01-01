// SPDX-License-Identifier: GPL-2.0-or-later
// The synthesizer with the recordings of a DLS file, one made up here (a sine
// that loops, a drum without a loop) or, with a path, GM.DLS itself:
//     python3 tools/test_linux_folder.py
//     test_sound_dls <folder> GM.DLS   writes <folder>/song.raw and the time it took
#include "../src/sound.h"
#include "../src/sound_synth.h"
#undef NDEBUG
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>
using namespace Sound;
static std::string file, sent;
static std::string n2(unsigned v) { return {char(v), char(v >> 8)}; }
static std::string n4(unsigned v) { return n2(v & 0xffff) + n2(v >> 16); }
static std::string chunk(const std::string &name, const std::string &data) { return name + n4(unsigned(data.size())) + data + (data.size() & 1 ? std::string(1, '\0') : ""); }
static std::string list(const std::string &kind, const std::string &data) { return chunk("LIST", kind + data); }
static std::string region(unsigned low, unsigned high, unsigned wave, bool loop, unsigned group)
{
    return list("rgn ", chunk("rgnh", n2(low) + n2(high) + n2(0) + n2(127) + n2(0) + n2(group)) +
        chunk("wsmp", n4(20) + n2(69) + n2(0) + n4(0) + n4(0) + n4(loop) + (loop ? n4(16) + n4(0) + n4(0) + n4(200) : "")) + chunk("wlnk", n2(0) + n2(0) + n4(1) + n4(wave)));
}
static std::string wave(unsigned frames, unsigned period)
{
    std::string data;
    for (unsigned i = 0; i < frames; ++i) data += n2((unsigned)(int)(20000 * std::sin(6.28318530718 * i / period)) & 0xffff);
    return list("wave", chunk("fmt ", n2(1) + n2(1) + n4(22000) + n4(44000) + n2(2) + n2(16)) + chunk("data", data));
}
static std::vector<short> play(Synth &synth, unsigned frames) { std::vector<short> out(frames * 2); synth.Render(out.data(), frames); return out; }
static unsigned crossings(const std::vector<short> &s) { unsigned n = 0; for (size_t i = 2; i < s.size(); i += 2) n += s[i - 2] < 0 && s[i] >= 0; return n; }
static int peak(const std::vector<short> &s, unsigned side) { int p = 0; for (size_t i = side; i < s.size(); i += 2) p = std::max(p, std::abs(int(s[i]))); return p; }
int main(int argc, char **argv)
{
    const bool real = argc > 2;
    if (real) { std::ifstream in(argv[2], std::ios::binary); file.assign(std::istreambuf_iterator<char>(in), {}); }
    else
    {
        const std::string one = wave(220, 50), two = wave(2200, 20);
        // A release of about a tenth of a second.
        const std::string art = list("lart", chunk("art1", n4(8) + n4(1) + n2(0) + n2(0) + n2(0x209) + n2(0) + n4(unsigned(-3986 * 65536))));
        file = chunk("RIFF", "DLS " + chunk("colh", n4(2)) + list("lins",
            list("ins ", chunk("insh", n4(1) + n4(0) + n4(0)) + list("lrgn", region(0, 127, 0, true, 0)) + art) +
            list("ins ", chunk("insh", n4(2) + n4(0x80000000u) + n4(0)) + list("lrgn", region(42, 42, 1, false, 1) + region(46, 46, 1, false, 1)))) +
            chunk("ptbl", n4(8) + n4(2) + n4(0) + n4(unsigned(one.size()))) + list("wvpl", one + two));
    }
    InstrumentFile = [](unsigned &size) { size = unsigned(file.size()); return (const unsigned char *)file.data(); };
    static Synth synth;
    synth.Reset();
    if (real)
    {
        std::vector<short> all;
        const auto start = std::chrono::steady_clock::now();
        for (unsigned program = 0; program < 128; program += 8)
        {
            for (unsigned c = 0; c < 4; ++c) synth.ShortMessage(0xc0 | c | (program + c) << 8);
            for (unsigned c = 0; c < 4; ++c) for (unsigned k : {48u, 55u, 60u, 64u}) synth.ShortMessage(0x90 | c | (k + c) << 8 | 100 << 16);
            for (unsigned k : {36u, 42u, 38u, 46u, 49u}) synth.ShortMessage(0x99 | k << 8 | 110 << 16);
            auto part = play(synth, OutputRate); all.insert(all.end(), part.begin(), part.end());
            assert(peak(part, 0) > 500);
            for (unsigned c = 0; c < 4; ++c) for (unsigned k : {48u, 55u, 60u, 64u}) synth.ShortMessage(0x80 | c | (k + c) << 8);
        }
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        unsigned clipped = 0; for (short s : all) clipped += s == 32767 || s == -32768;
        std::ofstream(std::string(argv[1]) + "/song.raw", std::ios::binary).write((const char *)all.data(), std::streamsize(all.size() * 2));
        std::printf("GM.DLS: 16 s of 21 notes at once in %.0f ms, peak %d, clipped %u\n", took * 1000, peak(all, 0), clipped);
        return 0;
    }
    // Key 69 is the recording as it is, 440 Hz; an octave up doubles it, and so does a bend of 12.
    synth.ShortMessage(0x90 | 69 << 8 | 127 << 16);
    assert(std::abs(int(crossings(play(synth, OutputRate))) - 440) <= 2);
    for (unsigned m : {0x0065b0u, 0x0064b0u, 0x0c06b0u, 0x7f7fe0u}) synth.ShortMessage(m);
    assert(std::abs(int(crossings(play(synth, OutputRate))) - 880) <= 2);
    // A released note fades and frees its voice; a pan to the left leaves the right silent.
    synth.ShortMessage(0x80 | 69 << 8);
    play(synth, OutputRate / 4);
    assert(!synth.Sounding());
    synth.Reset();
    synth.ShortMessage(0xb0 | 10 << 8);
    synth.ShortMessage(0x90 | 60 << 8 | 127 << 16);
    const auto panned = play(synth, 4410);
    assert(peak(panned, 0) > 1000 && !peak(panned, 1));
    // The closed hi-hat ends the open one, and a drum ends with its recording. More notes than voices do no harm.
    synth.Reset();
    synth.ShortMessage(0x99 | 46 << 8 | 127 << 16);
    play(synth, 64);
    synth.ShortMessage(0x99 | 42 << 8 | 1 << 16);
    play(synth, OutputRate / 10);
    assert(peak(play(synth, 1000), 0) < 50);
    play(synth, OutputRate);
    assert(!synth.Sounding());
    for (unsigned key = 20; key < 90; ++key) synth.ShortMessage(0x90 | key << 8 | 127 << 16);
    play(synth, 1000);
    // A cut or damaged file plays nothing and reads nothing outside.
    for (size_t size = 0; size < file.size(); size += 7)
    {
        const std::vector<unsigned char> part(file.begin(), file.begin() + std::ptrdiff_t(size));
        extern bool LoadsDls(const unsigned char *, unsigned);
        LoadsDls(part.data(), unsigned(part.size()));
    }
    // Notes that were due 20 ms apart are heard 20 ms apart, also inside one
    // block of sound: the first on the left, the second on the right.
    synth.Reset();
    play(synth, 4096);
    std::this_thread::sleep_for(std::chrono::milliseconds(93));   // as long as it is heard
    synth.Play(0xb0 | 10 << 8, 95000);
    synth.Play(0xb1 | 10 << 8 | 127 << 16, 95000);
    synth.Play(0x90 | 60 << 8 | 127 << 16, 80000);
    synth.Play(0x91 | 60 << 8 | 127 << 16, 60000);
    std::vector<short> both;
    for (unsigned i = 0; i < 3; ++i) { const auto more = play(synth, 4096); both.insert(both.end(), more.begin(), more.end()); }
    const auto starts = [&](unsigned side) { size_t i = side; while (i < both.size() && !both[i]) i += 2; assert(i < both.size()); return int(i / 2); };
    std::fprintf(stderr, "notes start at %d and %d\n", starts(0), starts(1));
    assert(starts(0) > 64 && std::abs(starts(1) - starts(0) - 882) <= 96);
    // A note that comes 150 ms before its time is heard 150 ms later, and one can be taken back.
    synth.Reset();
    play(synth, 4096);
    std::this_thread::sleep_for(std::chrono::milliseconds(93));
    synth.Play(0xb0 | 10 << 8);
    synth.Play(0xb1 | 10 << 8 | 127 << 16);
    synth.Play(0x90 | 60 << 8 | 127 << 16);
    synth.Play(0x91 | 60 << 8 | 127 << 16, -150000);
    both.clear();
    for (unsigned i = 0; i < 4; ++i)
    {
        const auto more = play(synth, 4096);
        both.insert(both.end(), more.begin(), more.end());
        std::this_thread::sleep_for(std::chrono::milliseconds(93));
    }
    std::fprintf(stderr, "early note %d frames later\n", starts(1) - starts(0));
    assert(std::abs(starts(1) - starts(0) - 6615) <= 300);
    synth.Reset();
    synth.Play(0x90 | 60 << 8 | 127 << 16, -400000);
    assert(synth.Sounding());
    synth.Recall();
    assert(!synth.Sounding());
    // Ending the music drops the notes that wait and keeps the order.
    synth.Reset();
    synth.Play(0x90 | 60 << 8 | 127 << 16);
    synth.AllNotesOff();
    assert(!synth.Sounding());
    // A port of the host gets the messages, and silence when it is left.
    static const MidiPorts ports = {[] { return 1u; }, [](unsigned, char *, unsigned) { return true; }, [](unsigned) { return 7; },
        [](int, const unsigned char *bytes, unsigned length) { sent.append((const char *)bytes, length); }, [](int) { sent += "closed"; }};
    HostMidi = &ports;
    synth.Reset();
    assert(synth.Route(1));
    synth.ShortMessage(0x90 | 60 << 8 | 100 << 16);
    synth.ShortMessage(0xc0 | 5 << 8);
    assert(sent == std::string("\x90\x3c\x64\xc0\x05", 5) && !synth.Sounding());
    synth.Route(0);
    assert(sent.substr(sent.size() - 6) == "closed" && sent.find(std::string("\xb0\x78\0", 3)) != std::string::npos);
    std::puts("MIDI instruments: ok");
}
#include "../src/sound_dls.h"
bool LoadsDls(const unsigned char *bytes, unsigned size) { Dls bank; return bank.Load(bytes, size); }
