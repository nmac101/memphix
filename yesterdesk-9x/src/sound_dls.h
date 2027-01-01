// SPDX-License-Identifier: GPL-2.0-or-later
// The instruments of a DLS level 1 file, as GM.DLS of Windows 98 is one: which
// recording a key of an instrument plays, and how its volume and pitch move.
// The recordings stay in the bytes given, which must outlive the bank.
#pragma once
#include <math.h>
#include <string.h>
#include <vector>
namespace Sound
{
struct Dls
{
    // One envelope: seconds, and the level it holds from 0 to 1.
    struct Envelope { float attack = 0, decay = 0, sustain = 1, release = 0, key_decay = 0, velocity_attack = 0; };
    struct Articulation
    {
        Envelope volume, pitch;
        float lfo_rate = 5, lfo_delay = 0.01f, lfo_decibels = 0, lfo_cents = 0, wheel_cents = 0, pitch_cents = 0, pan = 0;
    };
    struct Region
    {
        unsigned low = 0, high = 0, group = 0, rate = 0, frames = 0, loop = 0, loop_frames = 0, articulation = 0;
        bool stacks = false;            // a repeated key does not end the one before
        float unity = 60, gain = 1;     // unity in semitones, with the fine tuning
        const unsigned char *data = nullptr;
    };
    struct Instrument { unsigned bank = 0, program = 0, first = 0, count = 0; };
    std::vector<Instrument> instruments;
    std::vector<Region> regions;
    std::vector<Articulation> articulations;

    static unsigned U16(const unsigned char *p) { return p[0] | p[1] << 8; }
    static unsigned U32(const unsigned char *p) { return U16(p) | U16(p + 2) << 16; }
    struct Chunk { const unsigned char *data = nullptr; unsigned size = 0; };
    // The next chunk of a list; a size beyond the end is cut to it.
    static bool Next(Chunk &rest, unsigned &name, Chunk &chunk)
    {
        if (rest.size < 8) return false;
        name = U32(rest.data);
        const unsigned size = U32(rest.data + 4), left = rest.size - 8;
        chunk = {rest.data + 8, size < left ? size : left};
        const unsigned step = chunk.size + (chunk.size & 1 && chunk.size < left);
        rest = {chunk.data + step, left - step};
        if ((name == Name("LIST") || name == Name("RIFF")) && chunk.size >= 4)
        {
            name = U32(chunk.data);
            chunk = {chunk.data + 4, chunk.size - 4};
        }
        return true;
    }
    static constexpr unsigned Name(const char *n)
    {
        return (unsigned char)n[0] | (unsigned char)n[1] << 8 | (unsigned char)n[2] << 16 | (unsigned)(unsigned char)n[3] << 24;
    }
    static Chunk Find(Chunk list, const char *wanted)
    {
        unsigned name = 0; Chunk chunk;
        while (Next(list, name, chunk)) if (name == Name(wanted)) return chunk;
        return {};
    }
    static float Seconds(int scale) { return scale == (int)0x80000000 ? 0 : powf(2, scale / (1200.0f * 65536)); }
    static float Level(int scale) { const float level = scale / (1000.0f * 65536); return level < 0 ? 0 : level > 1 ? 1 : level; }
    static bool Read(Chunk list, Articulation &out)
    {
        const Chunk art = Find(list, "art1");
        if (art.size < 8) return false;
        const unsigned head = U32(art.data), count = U32(art.data + 4);
        if (head > art.size) return true;
        for (unsigned i = 0; i < count && (i + 1) * 12ull + head <= art.size; ++i)
        {
            const unsigned char *at = art.data + head + i * 12;
            const unsigned source = U16(at), control = U16(at + 2), to = U16(at + 4);
            const int scale = (int)U32(at + 8);
            const float cents = scale / 65536.0f;
            Envelope &part = (to & 0xf00) == 0x300 ? out.pitch : out.volume;
            if (to == 3 && source == 1) (control ? out.wheel_cents : out.lfo_cents) = cents;
            else if (to == 3 && source == 5) out.pitch_cents = cents;
            else if (to == 1 && source == 1 && !control) out.lfo_decibels = scale / 655360.0f;
            else if (to == 4 && !source) out.pan = scale / (1000.0f * 65536);
            else if (to == 0x104 && !source) out.lfo_rate = 440 * powf(2, (cents - 6900) / 1200);
            else if (to == 0x105 && !source) out.lfo_delay = Seconds(scale);
            else if ((to & 0xf0f) == 0x206 || (to & 0xf0f) == 0x30a) source == 2 ? part.velocity_attack = cents : part.attack = Seconds(scale);
            else if (to == 0x207 || to == 0x30b) source == 3 ? part.key_decay = cents : part.decay = Seconds(scale);
            else if (to == 0x209 || to == 0x30d) part.release = Seconds(scale);
            else if (to == 0x20a || to == 0x30e) part.sustain = Level(scale);
        }
        return true;
    }
    static void Sample(Chunk info, Region &region)
    {
        if (info.size < 20) return;
        region.unity = U16(info.data + 4) - (short)U16(info.data + 6) / 100.0f;
        const int gain = (int)U32(info.data + 8);
        region.gain = gain == (int)0x80000000 ? 0 : powf(10, gain / (20 * 655360.0f));
        const unsigned head = U32(info.data);
        region.loop = region.loop_frames = 0;
        if (U32(info.data + 16) && head <= info.size && info.size - head >= 16)
        {
            region.loop = U32(info.data + head + 8);
            region.loop_frames = U32(info.data + head + 12);
        }
    }
    bool Load(const unsigned char *bytes, unsigned size)
    {
        unsigned name = 0; Chunk file{bytes, size}, all, list, chunk;
        if (!bytes || !Next(file, name, all) || name != Name("DLS ")) return false;
        const Chunk pool = Find(all, "wvpl"), table = Find(all, "ptbl");
        if (!pool.size || table.size < 8) return false;
        const unsigned cues = U32(table.data), cue_count = U32(table.data + 4);
        articulations.emplace_back();
        list = Find(all, "lins");
        while (Next(list, name, chunk))
        {
            if (name != Name("ins ")) continue;
            const Chunk head = Find(chunk, "insh");
            if (head.size < 12) continue;
            Instrument instrument;
            instrument.bank = U32(head.data + 4); instrument.program = U32(head.data + 8);
            instrument.first = (unsigned)regions.size();
            unsigned shared = 0;
            Articulation art;
            if (Read(Find(chunk, "lart"), art)) { shared = (unsigned)articulations.size(); articulations.push_back(art); }
            Chunk keys = Find(chunk, "lrgn"), key;
            while (Next(keys, name, key))
            {
                const Chunk range = Find(key, "rgnh"), link = Find(key, "wlnk");
                if (name != Name("rgn ") || range.size < 12 || link.size < 12) continue;
                const unsigned cue = U32(link.data + 8);
                if (cue >= cue_count || cues + (cue + 1) * 4ull > table.size) continue;
                const unsigned at = U32(table.data + cues + cue * 4);
                if (at >= pool.size) continue;
                Chunk rest{pool.data + at, pool.size - at}, wave;
                if (!Next(rest, name, wave) || name != Name("wave")) continue;
                const Chunk format = Find(wave, "fmt "), data = Find(wave, "data"), own = Find(key, "wsmp");
                // shortcut: 16-bit mono as in GM.DLS, more when another file is offered
                if (format.size < 16 || U16(format.data) != 1 || U16(format.data + 2) != 1 || U16(format.data + 14) != 16 || data.size < 4) continue;
                Region region;
                region.low = U16(range.data); region.high = U16(range.data + 2);
                region.stacks = U16(range.data + 8) & 1; region.group = U16(range.data + 10);
                region.rate = U32(format.data + 4); region.data = data.data; region.frames = data.size / 2;
                Sample(own.size ? own : Find(wave, "wsmp"), region);
                if (region.loop >= region.frames || region.loop_frames > region.frames - region.loop) region.loop_frames = 0;
                region.articulation = shared;
                if (Read(Find(key, "lart"), art = Articulation())) { region.articulation = (unsigned)articulations.size(); articulations.push_back(art); }
                regions.push_back(region);
                ++instrument.count;
            }
            instruments.push_back(instrument);
        }
        return !regions.empty();
    }
    // The recording of a key; what a variation lacks, the first bank has.
    const Region *Find(bool drums, unsigned bank, unsigned program, unsigned key) const
    {
        const unsigned tries[][2] = {{drums ? 0x80000000u : bank << 8, program}, {drums ? 0x80000000u : 0, drums ? 0 : program}};
        for (const auto &wanted : tries)
            for (const Instrument &one : instruments)
                if (one.bank == wanted[0] && one.program == wanted[1])
                    for (unsigned i = one.first; i < one.first + one.count; ++i)
                        if (regions[i].low <= key && key <= regions[i].high) return &regions[i];
        return nullptr;
    }
};
} // namespace Sound
