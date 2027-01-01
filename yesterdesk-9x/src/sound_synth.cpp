// SPDX-License-Identifier: GPL-2.0-or-later
// The General MIDI software synthesizer. See src/sound_synth.h for its capabilities and limits.
// Three things happen here and nothing else happens here:
// the channels Sixteen of them, with the power-on state of General MIDI:
// program 0, volume 100, expression 127, pan 64, no bend,
// a bend range of two semitones. Channel 10, the tenth, is
// the percussion channel: its key is an instrument and not a
// pitch.
// the voices Thirty-two, each a square, a triangle or a noise generator
// with an attack, a decay, a sustain and a release. Which of
// the three a note takes comes from the General MIDI family
// of the program, which is the program number divided by
// eight.
// the render One pass over the voices per output frame, in the output
// format of the mixer. Everything is integer arithmetic; the
// phase is a 32 bit accumulator and the step of a key is a
// table entry, so a note costs an addition and a shift.
#include "sound_synth.h"
#include "sound.h"
#include "sound_dls.h"
#include <atomic>
#include <chrono>
namespace Sound
{
const unsigned char *(*InstrumentFile)(unsigned &size) = nullptr;
const MidiPorts *HostMidi = nullptr;
unsigned MappedMidi = 0;
namespace
{
// GM.DLS, read at the first music and not when Windows starts.
const Dls *Recordings()
{
    static const Dls *const bank = []() -> const Dls * {
        unsigned size = 0;
        const unsigned char *bytes = InstrumentFile ? InstrumentFile(size) : nullptr;
        Dls *read = new Dls; // for as long as the program runs
        if (bytes && read->Load(bytes, size)) return read;
        delete read;
        return nullptr;
    }();
    return bank;
}
// How often envelopes and vibrato move, in frames, and the level of one voice
// at full volume: chords stay below the limit, as with the Windows original.
constexpr unsigned Block = 64;
constexpr float BlockSeconds = Block / (float)OutputRate, VoiceLevel = 0.4f, Silence = -96;
std::atomic<Instruments *(*)()> instruments{nullptr};
std::atomic<unsigned> instruments_change{0};
} // namespace
void SetInstruments(Instruments *(*create)())
{
    instruments = create;
    ++instruments_change;
}
// The choice of SetInstruments, taken over with the next message. Notes that
// sound at that moment end.
void Synth::Follow()
{
    const unsigned change = instruments_change;
    if (held.seen == change) return;
    held.Drop();
    if (const auto create = instruments.load()) held.player = create();
    held.seen = change;
    for (auto &voice : voices) voice = Voice{};
    if (held.player)
        for (unsigned channel = 0; channel < MidiChannels; ++channel) Tell(channel, true);
}
// The state of a channel for the player.
void Synth::Tell(unsigned channel, bool instrument)
{
    const Channel &state = channels[channel];
    const unsigned controller = 0xb0 | channel;
    if (instrument)
    {
        if (state.font_bank[0] < 128) held.player->Message(controller, 0, state.font_bank[0]);
        if (state.font_bank[1] < 128) held.player->Message(controller, 32, state.font_bank[1]);
        held.player->Message(0xc0 | channel, state.program, 0);
    }
    held.player->Message(controller, 7, state.volume);
    held.player->Message(controller, 11, state.expression);
    held.player->Message(controller, 10, state.pan);
    held.player->Message(controller, 64, state.sustain ? 127 : 0);
    held.player->Message(0xe0 | channel, state.bend & 0x7f, state.bend >> 7);
}
namespace
{
// The phase step of every MIDI key at the output rate of the mixer:
// round(440 * 2^((key - 69) / 12) * 2^32 / 44100). Key 69 is 440 Hz, and the
// table is the only place where a frequency is written down.
const unsigned NoteStep[128] = {
    796254u, 843601u, 893765u, 946911u, 1003217u, 1062871u,
    1126073u, 1193033u, 1263974u, 1339134u, 1418763u, 1503127u,
    1592507u, 1687203u, 1787529u, 1893821u, 2006434u, 2125742u,
    2252146u, 2386065u, 2527948u, 2678268u, 2837526u, 3006254u,
    3185015u, 3374406u, 3575058u, 3787642u, 4012867u, 4251485u,
    4504291u, 4772130u, 5055896u, 5356535u, 5675051u, 6012507u,
    6370030u, 6748811u, 7150117u, 7575285u, 8025735u, 8502970u,
    9008582u, 9544261u, 10111792u, 10713070u, 11350103u, 12025015u,
    12740059u, 13497623u, 14300233u, 15150569u, 16051469u, 17005939u,
    18017165u, 19088521u, 20223584u, 21426141u, 22700205u, 24050030u,
    25480119u, 26995246u, 28600467u, 30301139u, 32102938u, 34011878u,
    36034330u, 38177043u, 40447168u, 42852281u, 45400411u, 48100060u,
    50960238u, 53990491u, 57200933u, 60602278u, 64205876u, 68023757u,
    72068660u, 76354085u, 80894335u, 85704563u, 90800821u, 96200119u,
    101920476u, 107980983u, 114401866u, 121204555u, 128411753u, 136047513u,
    144137319u, 152708170u, 161788671u, 171409126u, 181601643u, 192400238u,
    203840952u, 215961966u, 228803732u, 242409110u, 256823506u, 272095026u,
    288274639u, 305416341u, 323577341u, 342818251u, 363203285u, 384800477u,
    407681904u, 431923931u, 457607465u, 484818220u, 513647012u, 544190053u,
    576549277u, 610832681u, 647154683u, 685636503u, 726406571u, 769600953u,
    815363807u, 863847862u, 915214929u, 969636441u, 1027294024u, 1088380105u,
    1153098554u, 1221665363u};
// round(2^(n / 12) * 65536) for n from -2 to 2. A bend lands between two of
// them and is interpolated; over one semitone the error of the straight line
// is under a fiftieth of a percent, which is below what an ear resolves.
const unsigned SemitoneRatio[5] = {58386u, 61858u, 65536u, 69433u, 73562u};

// 0 square, 1 triangle, 2 noise. One entry per General MIDI family, and a
// family is eight programs: piano, chromatic percussion, organ, guitar, bass,
// strings, ensemble, brass, reed, pipe, synth lead, synth pad, synth effects,
// ethnic, percussive, sound effects.
const unsigned char FamilyWave[16] = {1, 1, 0, 1, 1, 0, 0, 0, 0, 1, 0, 1, 1, 1, 2, 2};
// Whether the family holds its note while the key is down. An organ does, a
// piano does not; the ones that do not fade away on their own.
const unsigned char FamilyHolds[16] = {0, 0, 1, 0, 0, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0};

// An envelope step: how much of the full level 10000h one frame covers. A
// time of zero is a step of the whole level, so the stage passes at once.
unsigned Step(unsigned milliseconds)
{
    const unsigned frames = milliseconds * OutputRate / 1000;
    return frames ? (0x10000u / frames ? 0x10000u / frames : 1u) : 0x10000u;
}
inline unsigned Clip(unsigned value, unsigned limit) { return value > limit ? limit : value; }
inline int Clamp(int value)
{
    if (value > 32767) return 32767;
    if (value < -32768) return -32768;
    return value;
}
} // namespace

namespace
{
unsigned long long Microseconds()
{
    return (unsigned long long)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
} // namespace

bool Synth::Route(unsigned device)
{
    if (port >= 0) { Reset(); HostMidi->Close(port); port = -1; }
    if (device && HostMidi) port = HostMidi->Open(device - 1);
    return !device || port >= 0;
}
void Synth::Reset()
{
    timed_count = 0;
    Clear();
}
void Synth::Clear()
{
    Recordings();
    if (port >= 0)
        for (unsigned channel = 0; channel < MidiChannels; ++channel)
            for (unsigned number : {120u, 121u})
            {
                const unsigned char bytes[] = {(unsigned char)(0xb0 | channel), (unsigned char)number, 0};
                HostMidi->Send(port, bytes, 3);
            }
    for (auto &voice : voices) voice = Voice{};
    for (auto &channel : channels) channel = Channel{};
    held.Drop();
    master = 0x4000;
    clock = 0;
}
void Synth::AllNotesOff()
{
    Recall();
    // The notes that wait are not played; programs and controllers still count.
    while (timed_count)
    {
        if ((timed[timed_head].message & 0xe0) == 0x80) timed[timed_head].message = 0;
        PlayNext();
    }
    if (port >= 0)
        for (unsigned channel = 0; channel < MidiChannels; ++channel)
            for (unsigned number : {64u, 123u})
            {
                const unsigned char bytes[] = {(unsigned char)(0xb0 | channel), (unsigned char)number, 0};
                HostMidi->Send(port, bytes, 3);
            }
    if (held.player) held.player->AllNotesOff();
    for (auto &voice : voices)
    {
        if (!voice.used) continue;
        voice.envelope = 3;
        voice.held = false;
    }
}
bool Synth::Sounding() const
{
    if (timed_count) return true;
    if (held.player) return held.player->Sounding();
    for (const auto &voice : voices)
        if (voice.used) return true;
    return false;
}

// The step of a key under the bend of its channel. The bend is fourteen bits
// around 2000h and covers the bend range in both directions, so the distance
// from the centre, scaled to the range, is the number of semitones.
unsigned Synth::StepOf(const Channel &channel, unsigned key) const
{
    const unsigned base = NoteStep[Clip(key, 127)];
    const int offset = (int)channel.bend - 8192;
    if (!offset || !channel.bend_range) return base;
    // In units of a twelfth of a semitone times 4096, so the whole part is the
    // semitone and the rest is the fraction.
    long long units = (long long)offset * (int)channel.bend_range * 4096 / 8192;
    if (units < -2 * 4096) units = -2 * 4096;
    if (units > 2 * 4096 - 1) units = 2 * 4096 - 1;
    int whole = (int)(units >> 12);
    const unsigned fraction = (unsigned)(units & 4095);
    const unsigned low = SemitoneRatio[whole + 2], high = SemitoneRatio[whole + 3];
    const unsigned ratio = low + (unsigned)((long long)(high - low) * fraction / 4096);
    return (unsigned)((unsigned long long)base * ratio >> 16);
}
void Synth::Retune(unsigned channel)
{
    for (auto &voice : voices)
    {
        if (!voice.used || voice.channel != channel || channel == 9) continue;
        voice.step = StepOf(channels[channel], voice.key);
    }
}

// The percussion map of channel 10. A key there names an instrument, so it
// picks the generator, the pitch and how long the sound lasts instead of a
// note. The groups are the ones General MIDI lays down.
namespace
{
struct Percussion
{
    unsigned wave, step, decay;
};
Percussion PercussionOf(unsigned key)
{
    if (key <= 36) return {1, NoteStep[28], 160};           // bass drum
    if (key == 37) return {2, 0x40000000u, 70};             // rim shot
    if (key == 38 || key == 40) return {2, 0x40000000u, 170}; // snare
    if (key == 39) return {2, 0x30000000u, 200};            // hand clap
    if (key == 42 || key == 44) return {2, 0x70000000u, 60};  // closed hi-hat
    if (key == 46) return {2, 0x70000000u, 320};            // open hi-hat
    if (key == 49 || key == 52 || key == 55 || key == 57 || key == 59)
        return {2, 0x60000000u, 700};                       // cymbals
    if (key >= 41 && key <= 50) return {1, NoteStep[36 + (key - 41)], 240}; // toms
    if (key >= 60 && key <= 69) return {1, NoteStep[60], 130}; // bongos, congas
    return {2, 0x50000000u, 130};
}
} // namespace

// A silent voice, or the oldest one, of those whose key is up if any is.
Synth::Voice *Synth::FreeVoice()
{
    Voice *slot = nullptr;
    for (auto &voice : voices)
    {
        if (!voice.used) return &voice;
        if (!slot || (voice.envelope == 3) > (slot->envelope == 3) ||
            ((voice.envelope == 3) == (slot->envelope == 3) && voice.age < slot->age)) slot = &voice;
    }
    return slot;
}
bool Synth::StartRecording(unsigned channel, unsigned key, unsigned velocity)
{
    const Channel &state = channels[channel];
    const bool drums = channel == 9;
    const Dls &bank = *Recordings();
    const Dls::Region *region = bank.Find(drums, state.bank, state.program, key);
    if (!region) return false;
    // The same key again ends the note before, and so does another drum of its
    // group: a closed hi-hat ends the open one.
    for (auto &voice : voices)
        if (voice.used && voice.channel == channel && voice.region && voice.region <= bank.regions.size() &&
            ((voice.key == key && !region->stacks) || (drums && region->group && bank.regions[voice.region - 1].group == region->group)))
        {
            voice.held = false;
            voice.envelope = 3;
            voice.cut = true;
        }
    Voice *slot = FreeVoice();
    *slot = Voice{};
    slot->used = slot->held = true;
    slot->channel = channel;
    slot->key = key;
    slot->velocity = velocity;
    slot->age = ++clock;
    slot->region = unsigned(region - bank.regions.data()) + 1;
    slot->decibels = Silence;
    return true;
}
void Synth::NoteOn(unsigned channel, unsigned key, unsigned velocity)
{
    if (!velocity) { NoteOff(channel, key); return; }
    key = Clip(key, 127);
    if (held.player) { held.player->Message(0x90 | channel, key, velocity); return; }
    if (Recordings()) { StartRecording(channel, key, velocity); return; }
    // A second note on the same key of the same channel takes over its voice,
    // as a driver does, so a repeated note does not stack up.
    Voice *slot = nullptr;
    for (auto &voice : voices)
        if (voice.used && voice.channel == channel && voice.key == key) slot = &voice;
    if (!slot) slot = FreeVoice();
    const Channel &state = channels[channel];
    const unsigned family = Clip(state.program, 127) / 8;
    *slot = Voice{};
    slot->used = true;
    slot->held = true;
    slot->channel = channel;
    slot->key = key;
    slot->velocity = velocity;
    slot->age = ++clock;
    slot->noise = 0x1234abcdu + key * 2654435761u;
    if (channel == 9)
    {
        const Percussion hit = PercussionOf(key);
        slot->wave = hit.wave;
        slot->step = hit.step;
        slot->attack = Step(2);
        slot->decay = Step(hit.decay);
        slot->sustain = 0;
        slot->release = Step(40);
    }
    else
    {
        slot->wave = FamilyWave[family];
        slot->step = StepOf(state, key);
        if (FamilyHolds[family])
        {
            slot->attack = Step(15);
            slot->decay = Step(60);
            slot->sustain = 0xc000;
            slot->release = Step(120);
        }
        else
        {
            slot->attack = Step(4);
            slot->decay = Step(900);
            slot->sustain = 0;
            slot->release = Step(80);
        }
    }
}
void Synth::NoteOff(unsigned channel, unsigned key)
{
    key = Clip(key, 127);
    if (held.player) { held.player->Message(0x80 | channel, key, 0); return; }
    for (auto &voice : voices)
    {
        if (!voice.used || voice.channel != channel || voice.key != key || !voice.held) continue;
        voice.held = false;
        if (!channels[channel].sustain) voice.envelope = 3;
    }
}
void Synth::ReleaseHeld(unsigned channel)
{
    for (auto &voice : voices)
        if (voice.used && voice.channel == channel && !voice.held) voice.envelope = 3;
}

void Synth::Controller(unsigned channel, unsigned number, unsigned value)
{
    Channel &state = channels[channel];
    // The player has to know every controller, also those this file ignores;
    // 124 to 127 end the notes like 123.
    if (held.player) held.player->Message(0xb0 | channel, number > 123 ? 123 : number, value);
    switch (number)
    {
    case 0: state.chosen_bank = value; state.font_bank[0] = value; state.font_bank[1] = 128; break;
    case 1: state.wheel = value; break;
    case 6: // the registered parameters 0 to 2: bend range, fine and coarse tuning
        if (state.parameter == 0) state.bend_range = value;
        else if (state.parameter == 1) state.tuning = (float)(int)state.tuning + ((int)value - 64) / 64.0f;
        else if (state.parameter == 2) state.tuning = (float)((int)value - 64);
        break;
    case 98: case 99: state.parameter = 0x3fff; break;
    case 100: state.parameter = (state.parameter & 0x3f80) | value; break;
    case 101: state.parameter = (state.parameter & 0x7f) | value << 7; break;
    case 32: state.font_bank[1] = value; break;
    case 7: state.volume = value; break;
    case 10: state.pan = value; break;
    case 11: state.expression = value; break;
    case 64:
        state.sustain = value >= 64;
        if (!state.sustain) ReleaseHeld(channel);
        break;
    case 120: // all sound off: no release, the voices stop
        for (auto &voice : voices)
            if (voice.channel == channel) voice = Voice{};
        break;
    case 121: // reset all controllers
        state.volume = 100;
        state.expression = 127;
        state.pan = 64;
        state.wheel = 0;
        state.parameter = 0x3fff;
        state.bend = 8192;
        state.sustain = false;
        state.font_bank[0] = state.font_bank[1] = 128;
        Retune(channel);
        if (held.player) Tell(channel, false);
        break;
    case 123: // all notes off
    case 124:
    case 125:
    case 126:
    case 127:
        for (auto &voice : voices)
            if (voice.used && voice.channel == channel) { voice.held = false; voice.envelope = 3; }
        break;
    default:
        break;
    }
}

void Synth::ShortMessage(unsigned message)
{
    const unsigned status = message & 0xff;
    if (status < 0x80) return;
    if (port >= 0)
    {
        const unsigned char bytes[] = {(unsigned char)status, (unsigned char)(message >> 8 & 0x7f), (unsigned char)(message >> 16 & 0x7f)};
        HostMidi->Send(port, bytes, status >= 0xf0 ? 1 : (status & 0xe0) == 0xc0 ? 2 : 3);
        return;
    }
    const unsigned data1 = (message >> 8) & 0x7f, data2 = (message >> 16) & 0x7f;
    if (status >= 0xf0)
    {
        if (status == 0xff) Clear();
        if (status == 0xf4) master = message >> 8;   // LongMessage's, no program sends it
        return;
    }
    const unsigned channel = status & 0xf;
    Follow();
    switch (status & 0xf0)
    {
    case 0x80: NoteOff(channel, data1); break;
    case 0x90: NoteOn(channel, data1, data2); break;
    case 0xa0: break; // polyphonic aftertouch changes nothing in this synth
    case 0xb0: Controller(channel, data1, data2); break;
    case 0xc0:
        channels[channel].program = data1; channels[channel].bank = channels[channel].chosen_bank;
        if (held.player) held.player->Message(status, data1, 0);
        break;
    case 0xd0: break; // channel aftertouch, likewise
    case 0xe0:
        channels[channel].bend = data1 | (data2 << 7);
        Retune(channel);
        if (held.player) held.player->Message(status, data1, data2);
        break;
    default: break;
    }
}

// The two system exclusive messages that change what is heard. Everything
// else is addressed to a device this synthesizer is not.
void Synth::LongMessage(const unsigned char *bytes, unsigned length)
{
    if (port >= 0 && bytes && length) { HostMidi->Send(port, bytes, length); return; }
    if (!bytes || length < 4 || bytes[0] != 0xf0) return;
    // F0 7E <device> 09 01 F7, the General MIDI system on reset.
    if (bytes[1] == 0x7e && length >= 6 && bytes[3] == 0x09) { if (timed_count) Play(0xff); else Reset(); return; }
    // F0 7F <device> 04 01 <lsb> <msb> F7, the universal master volume.
    if (bytes[1] == 0x7f && length >= 8 && bytes[3] == 0x04 && bytes[4] == 0x01)
    {
        const unsigned level = (bytes[5] & 0x7f) | ((unsigned)(bytes[6] & 0x7f) << 7);
        if (timed_count) Play(0xf4 | level << 8); else master = level;
    }
}

// One envelope for a block of time. `level` is linear while it rises, and
// falls by the whole range `depth` in the time the file names.
namespace
{
void Move(const Dls::Envelope &part, unsigned &stage, float &level, float low, float key, float velocity, float shortest)
{
    const float depth = -low;
    if (stage == 0)
    {
        // Rising: the volume in amplitude, so from decibels and back.
        const float time = part.attack * powf(2, part.velocity_attack * velocity / 1200);
        const float now = (low < -1 ? powf(10, level / 20) : level + 1) + (time > BlockSeconds ? BlockSeconds / time : 1);
        level = now >= 1 ? 0 : low < -1 ? 20 * log10f(now) : now - 1;
        if (now >= 1) stage = 1;
        return;
    }
    const float floor = stage == 1 ? low * (1 - part.sustain) : low;
    float time = stage == 1 ? part.decay * powf(2, part.key_decay * key / 1200) : part.release;
    if (stage == 2) return;
    if (stage == 3 && time < shortest) time = shortest;
    level -= time > BlockSeconds ? depth * BlockSeconds / time : depth;
    if (level > floor) return;
    level = floor;
    if (stage == 1) stage = 2;
}
} // namespace
void Synth::RenderRecordings(short *out, unsigned frames)
{
    const Dls &bank = *Recordings();
    while (frames)
    {
        const unsigned count = frames < Block ? frames : Block;
        float mix[Block * 2] = {};
        for (auto &voice : voices)
        {
            if (!voice.used) continue;
            // A note out of a saved state, made without these instruments.
            if (!voice.region || voice.region > bank.regions.size()) { voice.used = false; continue; }
            const Dls::Region &region = bank.regions[voice.region - 1];
            const Dls::Articulation &art = bank.articulations[region.articulation];
            const Channel &state = channels[voice.channel];
            const float key = voice.key / 128.0f, velocity = voice.velocity / 128.0f;
            if (voice.envelope == 3) voice.bend_stage = 3;
            Move(art.volume, voice.envelope, voice.decibels, Silence, key, velocity, 0.02f);
            if (voice.cut && voice.decibels > Silence) voice.decibels -= -Silence * BlockSeconds / 0.03f;
            if (art.pitch_cents != 0)
            {
                float level = voice.bend_level - 1;   // -1 to 0
                Move(art.pitch, voice.bend_stage, level, -1, key, velocity, 0);
                voice.bend_level = level + 1;
            }
            voice.time += BlockSeconds;
            const float wave = voice.time > art.lfo_delay ? sinf(6.2831853f * fmodf((voice.time - art.lfo_delay) * art.lfo_rate, 1)) : 0;
            const float semitones = voice.key - region.unity + state.tuning * (voice.channel != 9) +
                ((int)state.bend - 8192) / 8192.0f * state.bend_range +
                (wave * (art.lfo_cents + art.wheel_cents * state.wheel / 127) + voice.bend_level * art.pitch_cents) / 100;
            const unsigned long long step = (unsigned long long)(powf(2, semitones / 12) * region.rate / OutputRate * 4294967296.0);
            const float loud = Clip(voice.velocity, 127) / 127.0f * Clip(state.volume, 127) / 127 * Clip(state.expression, 127) / 127;
            const float gain = voice.decibels <= Silence ? 0 : VoiceLevel * region.gain * loud * loud * Clip(master, 0x4000) / 0x4000 *
                powf(10, (voice.decibels + wave * art.lfo_decibels) / 20);
            float side = Clip(state.pan, 127) / 127.0f + art.pan;
            side = side < 0 ? 0 : side > 1 ? 1 : side;
            const float left = gain * sqrtf(1 - side), right = gain * sqrtf(side);
            const float left_step = (left - voice.left) / count, right_step = (right - voice.right) / count;
            const unsigned end = region.loop_frames ? region.loop + region.loop_frames : region.frames;
            float l = voice.left, r = voice.right;
            for (unsigned f = 0; f < count; ++f)
            {
                unsigned at = (unsigned)(voice.position >> 32);
                if (at >= end)
                {
                    if (!region.loop_frames) { voice.used = false; break; }
                    const unsigned back = (at - region.loop) / region.loop_frames * region.loop_frames;
                    voice.position -= (unsigned long long)back << 32;
                    at -= back;
                }
                const unsigned next = at + 1 < end ? at + 1 : region.loop_frames ? region.loop : at;
                const float a = (short)Dls::U16(region.data + at * 2), b = (short)Dls::U16(region.data + next * 2);
                const float value = a + (b - a) * (float)(unsigned)voice.position * (1 / 4294967296.0f);
                mix[f * 2] += value * (l += left_step);
                mix[f * 2 + 1] += value * (r += right_step);
                voice.position += step;
            }
            voice.left = left;
            voice.right = right;
            if (voice.decibels <= Silence && voice.envelope) voice.used = false;
        }
        for (unsigned i = 0; i < count * 2; ++i) out[i] = (short)Clamp((int)mix[i]);
        out += count * 2;
        frames -= count;
    }
}
void Synth::PlayNext()
{
    const unsigned message = timed[timed_head].message;
    timed_head = (timed_head + 1) % Waiting;
    --timed_count;
    ShortMessage(message);
}
void Synth::Recall()
{
    const unsigned long long now = Microseconds();
    while (timed_count && timed[(timed_head + timed_count - 1) % Waiting].when > now) --timed_count;
}
void Synth::Play(unsigned message, long long age)
{
    if (port >= 0) { ShortMessage(message); return; }
    // What reads a file is done here, not between two blocks of sound.
    Recordings();
    Follow();
    if (timed_count == Waiting) PlayNext();
    unsigned long long when = Microseconds() - age;
    if (timed_count)   // the order stays, whatever the ages say
        if (const auto last = timed[(timed_head + timed_count - 1) % Waiting].when; when < last) when = last;
    timed[(timed_head + timed_count++) % Waiting] = {when, message};
}
void Synth::Render(short *out, unsigned frames)
{
    // A block plays what was due while the one before it was heard. 10 ms more
    // are for the players, which look at their music every 5 ms, and the rest
    // for a computer or a sound server that turns out to need it.
    const unsigned long long length = frames * 1000000ull / OutputRate, aim = Microseconds() - length - 10000 - spare;
    // Sound servers ask for several blocks at once, so only a long way off is a new start.
    if (heard + 100000 < aim || heard > aim + 100000) { heard = aim; settled = 0; }
    else heard += (long long)(aim - heard) / 16;
    ++settled;
    unsigned done = 0;
    while (timed_count && timed[timed_head].when < heard + length)
    {
        const unsigned long long when = timed[timed_head].when;
        if (when < heard && settled > 20) { spare += heard - when; if (spare > 40000) spare = 40000; }
        // Envelopes count in blocks, so a note begins with one: 1.5 ms.
        const unsigned at = when <= heard ? 0 : unsigned((when - heard) * OutputRate / 1000000) / Block * Block;
        if (at > done) { RenderVoices(out + done * OutputChannels, at - done); done = at; }
        PlayNext();
    }
    RenderVoices(out + done * OutputChannels, frames - done);
    heard += length;
}
void Synth::RenderVoices(short *out, unsigned frames)
{
    if (!frames) return;
    if (held.player)
    {
        held.player->Render(out, frames);
        // The master volume is the synthesizer's; the player knows channels.
        if (master < 0x4000)
            for (unsigned i = 0; i < frames * OutputChannels; ++i) out[i] = (short)((int)out[i] * (int)master / 0x4000);
        return;
    }
    if (Recordings()) { RenderRecordings(out, frames); return; }
    for (unsigned i = 0; i < frames * OutputChannels; ++i) out[i] = 0;
    for (auto &voice : voices)
    {
        if (!voice.used) continue;
        const Channel &state = channels[voice.channel];
        // The gain of this voice, in units of 1/16384: the velocity, the
        // channel volume, the expression controller and the master volume.
        unsigned gain = 6000;
        gain = (unsigned)((unsigned long long)gain * voice.velocity / 127);
        gain = (unsigned)((unsigned long long)gain * Clip(state.volume, 127) / 127);
        gain = (unsigned)((unsigned long long)gain * Clip(state.expression, 127) / 127);
        gain = (unsigned)((unsigned long long)gain * Clip(master, 0x4000) / 0x4000);
        const unsigned pan = Clip(state.pan, 127);
        const unsigned left_gain = pan <= 64 ? 256u : 256u * (127 - pan) / 63;
        const unsigned right_gain = pan >= 64 ? 256u : 256u * pan / 64;
        for (unsigned f = 0; f < frames; ++f)
        {
            // The envelope, one stage at a time.
            switch (voice.envelope)
            {
            case 0:
                voice.level += voice.attack;
                if (voice.level >= 0x10000) { voice.level = 0x10000; voice.envelope = 1; }
                break;
            case 1:
                if (voice.level <= voice.sustain + voice.decay)
                {
                    voice.level = voice.sustain;
                    voice.envelope = 2;
                }
                else voice.level -= voice.decay;
                if (!voice.level) { voice.used = false; }
                break;
            case 2:
                break;
            default:
                if (voice.level <= voice.release) { voice.level = 0; voice.used = false; }
                else voice.level -= voice.release;
                break;
            }
            if (!voice.used) break;
            if (voice.envelope == 2 && !voice.level) { voice.used = false; break; }
            const unsigned previous = voice.phase;
            voice.phase += voice.step;
            int value = 0;
            if (voice.wave == 0) value = voice.phase < 0x80000000u ? 32767 : -32768;
            else if (voice.wave == 1)
            {
                // A triangle over the phase: up over the first half, down over
                // the second, from -8000h to 7FFFh.
                const unsigned quarter = voice.phase >> 15;   // 0.. 1FFFFh
                value = quarter < 0x10000 ? (int)quarter - 0x8000
                                          : 0x8000 - (int)(quarter - 0x10000);
                if (value > 32767) value = 32767;
            }
            else
            {
                if (voice.phase < previous)
                {
                    // A maximal length shift register over 32 bits; the taps
                    // are the standard ones, so the sequence does not repeat
                    // inside any note.
                    voice.noise = (voice.noise >> 1) ^ (voice.noise & 1 ? 0xd0000001u : 0);
                }
                value = (int)(short)(voice.noise & 0xffff);
            }
            const int sample = (int)((long long)value * gain / 32768 * voice.level / 0x10000);
            const int left = out[f * 2] + sample * (int)left_gain / 256;
            const int right = out[f * 2 + 1] + sample * (int)right_gain / 256;
            out[f * 2] = (short)Clamp(left);
            out[f * 2 + 1] = (short)Clamp(right);
        }
    }
}
} // namespace Sound
