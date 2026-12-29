// SPDX-License-Identifier: GPL-2.0-or-later
// The MIDI ports of Linux for Windows: the synthesizer of a sound card, a
// keyboard on USB, or a program such as FluidSynth. They are all in the ALSA
// sequencer, which the kernel offers without a library.
#pragma once
#include "../src/sound_synth.h"
#include <sound/asequencer.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace LinuxMidi
{
struct Port { std::string name; snd_seq_addr address; };
inline int Sequencer() { return open("/dev/snd/seq", O_RDWR | O_NONBLOCK | O_CLOEXEC); }
// "FLUID Synth (1234)": the number changes with every start, and Windows keeps the name.
inline std::string Plain(std::string name)
{
    const size_t open = name.rfind(" (");
    if (open != std::string::npos && name.find_first_not_of("0123456789:)", open + 2) == std::string::npos) name.resize(open);
    return name;
}
inline std::vector<Port> Ports()
{
    std::vector<Port> all;
    const int seq = Sequencer();
    if (seq < 0) return all;
    snd_seq_client_info client{};
    for (client.client = -1; !ioctl(seq, SNDRV_SEQ_IOCTL_QUERY_NEXT_CLIENT, &client);)
    {
        const std::string maker = Plain(std::string(client.name, strnlen(client.name, sizeof client.name)));
        // The kernel's own, its cable from programs to programs, and the sound server.
        if (!client.client || maker == "Midi Through" || !maker.rfind("PipeWire", 0)) continue;
        const size_t before = all.size();
        snd_seq_port_info port{};
        port.addr.client = (unsigned char)client.client;
        for (int number = -1;; number = port.addr.port)
        {
            port.addr.port = (unsigned char)number;
            if (ioctl(seq, SNDRV_SEQ_IOCTL_QUERY_NEXT_PORT, &port)) break;
            const unsigned takes = SNDRV_SEQ_PORT_CAP_WRITE | SNDRV_SEQ_PORT_CAP_SUBS_WRITE;
            if ((port.capability & takes) == takes && !(port.capability & SNDRV_SEQ_PORT_CAP_NO_EXPORT))
                all.push_back({Plain(std::string(port.name, strnlen(port.name, sizeof port.name))), port.addr});
        }
        if (all.size() == before + 1) all.back().name = maker;
    }
    close(seq);
    for (size_t i = 0; i < all.size(); ++i)
    {
        std::string &name = all[i].name;
        for (char &c : name) if ((unsigned char)c < ' ' || (unsigned char)c > '~' || c == '\\') c = '_';
        name.resize(std::min<size_t>(name.size(), 28)); // MAXPNAMELEN with a number behind
        const std::string base = name;
        for (int number = 2; std::any_of(all.begin(), all.begin() + (std::ptrdiff_t)i, [&](const Port &other) { return other.name == name; }); ++number)
            name = base + " " + std::to_string(number);
    }
    return all;
}
inline int Open(unsigned number)
{
    const std::vector<Port> all = Ports();
    if (number >= all.size()) return -1;
    const int seq = Sequencer();
    if (seq < 0) return -1;
    snd_seq_client_info client{};
    snd_seq_port_info port{};
    snd_seq_port_subscribe wire{};
    bool okay = !ioctl(seq, SNDRV_SEQ_IOCTL_CLIENT_ID, &client.client) && !ioctl(seq, SNDRV_SEQ_IOCTL_GET_CLIENT_INFO, &client);
    snprintf(client.name, sizeof client.name, "Windows 98");
    port.addr.client = (unsigned char)client.client;
    snprintf(port.name, sizeof port.name, "MIDI Out");
    port.capability = SNDRV_SEQ_PORT_CAP_READ | SNDRV_SEQ_PORT_CAP_SUBS_READ;
    port.type = SNDRV_SEQ_PORT_TYPE_MIDI_GENERIC | SNDRV_SEQ_PORT_TYPE_APPLICATION;
    okay = okay && !ioctl(seq, SNDRV_SEQ_IOCTL_SET_CLIENT_INFO, &client) && !ioctl(seq, SNDRV_SEQ_IOCTL_CREATE_PORT, &port);
    wire.sender = port.addr;
    wire.dest = all[number].address;
    if (okay && !ioctl(seq, SNDRV_SEQ_IOCTL_SUBSCRIBE_PORT, &wire)) return seq;
    close(seq);
    return -1;
}
inline void Send(int seq, const unsigned char *bytes, unsigned length)
{
    std::vector<unsigned char> packet(sizeof(snd_seq_event));
    snd_seq_event event{};
    event.queue = SNDRV_SEQ_QUEUE_DIRECT;
    event.dest = {SNDRV_SEQ_ADDRESS_SUBSCRIBERS, SNDRV_SEQ_ADDRESS_UNKNOWN};
    const unsigned status = bytes[0], first = length > 1 ? bytes[1] : 0, second = length > 2 ? bytes[2] : 0;
    event.data.note = {};
    switch (status < 0xf0 ? status & 0xf0 : 0)
    {
    case 0x80: case 0x90: case 0xa0:
        event.type = (status & 0xf0) == 0x80 ? SNDRV_SEQ_EVENT_NOTEOFF : (status & 0xf0) == 0x90 ? SNDRV_SEQ_EVENT_NOTEON : SNDRV_SEQ_EVENT_KEYPRESS;
        event.data.note.channel = status & 15;
        event.data.note.note = (unsigned char)first;
        event.data.note.velocity = (unsigned char)second;
        break;
    case 0xb0: case 0xc0: case 0xd0: case 0xe0:
        event.data.control.channel = status & 15;
        event.data.control.param = first;
        event.data.control.value = (int)((status & 0xf0) == 0xb0 ? second : first);
        event.type = (status & 0xf0) == 0xb0 ? SNDRV_SEQ_EVENT_CONTROLLER : (status & 0xf0) == 0xc0 ? SNDRV_SEQ_EVENT_PGMCHANGE : SNDRV_SEQ_EVENT_CHANPRESS;
        if ((status & 0xf0) != 0xe0) break;
        event.type = SNDRV_SEQ_EVENT_PITCHBEND;
        event.data.control.value = (int)(first | second << 7) - 8192;
        break;
    default:
        event.type = SNDRV_SEQ_EVENT_SYSEX;
        event.flags = SNDRV_SEQ_EVENT_LENGTH_VARIABLE;
        event.data.ext.len = length;
        packet.insert(packet.end(), bytes, bytes + length);
    }
    memcpy(packet.data(), &event, sizeof event);
    // A port whose queue is full loses the message, as a slow cable did.
    if (write(seq, packet.data(), packet.size()) < 0) return;
}
inline std::string &InstrumentPath() { static std::string path; return path; }
// `instruments` is GM.DLS of drive C:, or empty.
inline void Start(const std::string &instruments)
{
    static const Sound::MidiPorts ports = {
        [] { return (unsigned)Ports().size(); },
        [](unsigned number, char *name, unsigned size) {
            const std::vector<Port> all = Ports();
            if (number >= all.size()) return false;
            snprintf(name, size, "%s", all[number].name.c_str());
            return true;
        }, Open, Send, [](int seq) { close(seq); }};
    Sound::HostMidi = &ports;
    InstrumentPath() = instruments;
    // Mapped, so only the instruments that play take memory.
    Sound::InstrumentFile = [](unsigned &size) -> const unsigned char * {
        const int file = open(InstrumentPath().c_str(), O_RDONLY | O_CLOEXEC);
        struct stat about{};
        void *bytes = file < 0 || fstat(file, &about) || about.st_size > 0x10000000 ? MAP_FAILED : mmap(nullptr, (size_t)about.st_size, PROT_READ, MAP_PRIVATE, file, 0);
        if (file >= 0) close(file);
        size = (unsigned)about.st_size;
        return bytes == MAP_FAILED ? nullptr : (const unsigned char *)bytes;
    };
}
} // namespace LinuxMidi
