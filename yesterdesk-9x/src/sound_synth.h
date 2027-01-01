// SPDX-License-Identifier: GPL-2.0-or-later
// The General MIDI software synthesizer of NEO98. It is the lower half of the
// MIDI output device in src/x86_midi_out.cpp, the way the mixer is the lower
// half of the wave output device: WINMM checks arguments, this file makes the
// sound, and the mixer carries it to the speaker.
// Windows 98 without a MIDI driver counts zero MIDI devices and every program
// with music stays silent. A Windows 98 with a sound card but without a synth
// on it reports an external MIDI port and is silent too, because the notes go
// out of a cable. This port has neither a cable nor a wavetable, so it answers
// with what it is: a synthesizer, with voices of its own.
// Its instruments are the recordings of GM.DLS, which Windows 98 installs for
// its own software synthesizer (src/sound_dls.h). Without that file every voice
// is a square, a triangle or a noise generator with an envelope, picked by the
// General MIDI family of the program: enough to hear the melody.
// Route sends the messages to a MIDI port of the host instead.
// A host that has a SoundFont gives the synthesizer a player for it (Instruments,
// tools/host_soundfont.cpp), and the notes go there instead.
#pragma once
namespace Sound
{
// What plays the notes of one Synth in place of its own voices. It gets the
// channel messages as they come and is told the state of every channel when it
// takes over, so it can come and go in the middle of a piece. Every call runs
// under the lock of the synthesizer it belongs to.
class Instruments
{
  public:
    virtual ~Instruments() = default;
    virtual void Message(unsigned status, unsigned data1, unsigned data2) = 0;
    virtual void AllNotesOff() = 0;
    virtual void Render(short *out, unsigned frames) = 0;
    virtual bool Sounding() const = 0;
};
// From now on every synthesizer of the process plays with what `create`
// answers, one for each, beginning with its next message; null gives them
// their own voices back.
void SetInstruments(Instruments *(*create)());

// How many notes sound at once. A voice that is needed while all of them are
// busy takes the oldest one, which is what a card of 1998 did.
constexpr unsigned SynthVoices = 32;
constexpr unsigned MidiChannels = 16;

// The bytes of GM.DLS, for as long as the program runs; asked once, at the
// first music. The host sets it before that.
extern const unsigned char *(*InstrumentFile)(unsigned &size);
// The MIDI ports of the host: synthesizers of sound cards and others.
struct MidiPorts
{
    unsigned (*Count)();
    bool (*Name)(unsigned port, char *name, unsigned size);
    int (*Open)(unsigned port);   // negative when it does not
    void (*Send)(int handle, const unsigned char *bytes, unsigned length);
    void (*Close)(int handle);
};
extern const MidiPorts *HostMidi;
// The device the MIDI mapper chose last: 0 this synthesizer, from 1 the ports.
extern unsigned MappedMidi;

class Synth
{
  public:
    // Plays on a device from now on. Whoever routed to a port routes to 0 again.
    bool Route(unsigned device);
    bool External() const { return port >= 0; }
    // A channel message in the packing of midiOutShortMsg: status in the low
    // byte, the two data bytes above it. A running status is not allowed here,
    // because midiOutShortMsg never carries one.
    void ShortMessage(unsigned message);
    // The same for a message that was due `age` microseconds ago. All of them
    // are heard the same short time later and at the distance they had: a
    // block of sound is too long for its notes to start together. A port of
    // the host gets it at once.
    // A message of a file may come before it is due, with a negative age: it is
    // heard in time however long the player is held up then.
    void Play(unsigned message, long long age = 0);
    static constexpr long long Ahead = 500000;   // microseconds a player may be early
    bool TakesAhead() const { return port < 0 && timed_count < Waiting / 2; }
    // Takes back what is not due yet.
    void Recall();
    // A system exclusive block. Only the two messages that change the sound
    // are followed: the General MIDI reset and the master volume of the
    // universal real time block.
    void LongMessage(const unsigned char *bytes, unsigned length);
    // Silences everything and puts every channel back to its power-on state.
    void Reset();
    void AllNotesOff();
    // Writes `frames` stereo frames. This runs on the host audio thread.
    void Render(short *out, unsigned frames);
    // Whether any voice is still sounding. midiOutReset and the MCI sequencer
    // ask, because a file is over when the last note has died away.
    bool Sounding() const;

  private:
    struct Voice
    {
        bool used = false, held = false;
        unsigned channel = 0, key = 0, velocity = 0;
        unsigned wave = 0;          // 0 square, 1 triangle, 2 noise
        unsigned phase = 0, step = 0;
        unsigned noise = 0x1234abcdu;
        unsigned envelope = 0;      // 0 attack, 1 decay, 2 sustain, 3 release
        unsigned level = 0;         // 0 to 0x10000
        unsigned age = 0;
        unsigned attack = 0, decay = 0, sustain = 0, release = 0;
        // With a recording (Dls::Region): where it plays, in 1/2^32 frames,
        // and the state of the envelopes and of the vibrato.
        unsigned region = 0;        // from 1, nought without; a number, so a saved state can keep it
        unsigned long long position = 0;
        float peak = 0, decibels = 0, bend_level = 0, time = 0, left = 0, right = 0;
        unsigned bend_stage = 0;
        bool cut = false;
    };
    struct Channel
    {
        unsigned program = 0;
        unsigned volume = 100, expression = 127, pan = 64;
        unsigned bend = 8192;
        unsigned bend_range = 2;    // semitones, the General MIDI default
        bool sustain = false;
        unsigned bank = 0, chosen_bank = 0, wheel = 0, parameter = 0x3fff;
        float tuning = 0;           // semitones
        unsigned font_bank[2] = {128, 128}; // controllers 0 and 32, for Instruments; 128 is none yet
    };
    Voice voices[SynthVoices];
    Channel channels[MidiChannels];
    unsigned master = 0x4000;       // 0 to 0x4000, the universal master volume
    unsigned clock = 0;
    int port = -1;
    // What Play got and Render has not reached, and the clock of the sound.
    struct Timed { unsigned long long when; unsigned message; };
    static constexpr unsigned Waiting = 1024;
    Timed timed[Waiting];
    unsigned timed_head = 0, timed_count = 0, settled = 0;
    unsigned long long heard = 0, spare = 0;   // microseconds: where the next block begins; more delay, learned
    void PlayNext();
    void Clear();

    bool StartRecording(unsigned channel, unsigned key, unsigned velocity);
    void RenderVoices(short *out, unsigned frames);
    void RenderRecordings(short *out, unsigned frames);
    Voice *FreeVoice();
    // The player of this synthesizer. Reset lets it go, and so does an owner
    // that assigns a new state over the old one; a copy never shares it. It
    // has no destructor: the owners are static, and the audio thread may still
    // render while the process ends.
    struct Held
    {
        Instruments *player = nullptr;
        unsigned seen = 0;          // the SetInstruments it came from
        Held() = default;
        Held(const Held &) {}
        Held &operator=(const Held &) { Drop(); return *this; }
        void Drop() { delete player; player = nullptr; seen = 0; }
    };
    Held held;

    void Follow();
    void Tell(unsigned channel, bool instrument);
    void NoteOn(unsigned channel, unsigned key, unsigned velocity);
    void NoteOff(unsigned channel, unsigned key);
    void Controller(unsigned channel, unsigned number, unsigned value);
    void ReleaseHeld(unsigned channel);
    unsigned StepOf(const Channel &channel, unsigned key) const;
    void Retune(unsigned channel);
};
} // namespace Sound
