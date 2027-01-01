// SPDX-License-Identifier: GPL-2.0-or-later
// The names of the real devices for the Device Manager, the Control Panel and
// programs, from what the kernel and udev already wrote down.
#pragma once
#include "../src/neo98_hardware.h"
#include "../src/registry.h"
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <string>
#include <strings.h>
#include <vector>

namespace LinuxNames
{
namespace fs = std::filesystem;
inline std::string Trim(std::string text)
{
    while (!text.empty() && (unsigned char)text.back() <= ' ') text.pop_back();
    text.erase(0, std::min(text.find_first_not_of(" \t\n"), text.size()));
    return text;
}
inline std::string Read(const fs::path &path)
{
    std::ifstream file(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(file), {});
}
// The rest of the first line that starts so.
inline std::string Line(const std::string &text, const std::string &start)
{
    const size_t at = ("\n" + text).find("\n" + start);
    return at == std::string::npos ? "" : Trim(text.substr(at + start.size(), text.find('\n', at + start.size()) - at - start.size()));
}
// "NVIDIA Corporation", "G98 [GeForce 8400 GS Rev. 2]": NVIDIA GeForce 8400 GS Rev. 2
inline std::string Device(std::string maker, std::string model)
{
    if (model.empty()) return "";
    const size_t open = model.find('['), close = model.find(']', open);
    if (open != std::string::npos && close != std::string::npos) model = model.substr(open + 1, close - open - 1);
    else if (model.find(" (") != std::string::npos) model.resize(model.find(" ("));
    if (!maker.rfind("Advanced Micro Devices", 0)) maker = "AMD";
    for (const char *form : {" Corp", " Semiconductor", " Technolog", " Communications", " Co.", ",", " Inc", " Ltd", " ["})
        maker.resize(std::min(maker.find(form), maker.size()));
    return maker.empty() || !model.rfind(maker, 0) ? model : maker + " " + model;
}
inline std::string Udev(const fs::path &root, const std::string &record)
{
    const std::string text = Read(root / "run/udev/data" / record);
    return Device(Line(text, "E:ID_VENDOR_FROM_DATABASE="), Line(text, "E:ID_MODEL_FROM_DATABASE="));
}
// The product name in the monitor's own data (EDID descriptor FCh).
inline std::string Edid(const std::string &bytes)
{
    for (size_t at = 54; at + 18 <= std::min<size_t>(bytes.size(), 128); at += 18)
        if (!bytes.compare(at, 5, std::string("\0\0\0\xfc\0", 5)))
            return Trim(bytes.substr(at + 5, 13).substr(0, bytes.substr(at + 5, 13).find('\n')));
    return "";
}
// "Intel(R) Core(TM)2 Duo CPU     E7400  @ 2.80GHz": Intel Core2 Duo E7400
inline std::string Processor(std::string name)
{
    name.resize(std::min(name.find('@'), name.size()));
    for (const char *mark : {"(R)", "(r)", "(TM)", "(tm)", " CPU"})
        for (size_t at; (at = name.find(mark)) != std::string::npos;) name.erase(at, strlen(mark));
    for (size_t at; (at = name.find("  ")) != std::string::npos;) name.erase(at, 1);
    return Trim(name);
}
// A path of drive C: on the disk of Linux, whose names have a case.
inline std::string DrivePath(fs::path at, std::initializer_list<const char *> parts)
{
    for (const char *part : parts)
    {
        std::error_code error; fs::path next;
        for (const auto &entry : fs::directory_iterator(at, error))
            if (!strcasecmp(entry.path().filename().c_str(), part)) next = entry.path();
        if (next.empty()) return "";
        at = next;
    }
    return fs::absolute(at).string();
}
inline std::vector<fs::path> List(const fs::path &folder)
{
    std::error_code error;
    std::vector<fs::path> all;
    for (fs::directory_iterator at(folder, error), end; !error && at != end; at.increment(error)) all.push_back(at->path());
    std::sort(all.begin(), all.end());
    return all;
}
struct Found { std::string display, monitor, sound, net, cd_maker, cd, disk_maker, disk, processor, midi; };
// What stays empty is not known.
inline Found Look(const fs::path &root = "/")
{
    Found found;
    for (const fs::path &device : List(root / "sys/bus/pci/devices"))
        if (Trim(Read(device / "boot_vga")) == "1") found.display = Udev(root, "+pci:" + device.filename().string());
    for (const fs::path &output : List(root / "sys/class/drm"))
        if (found.monitor.empty() && Trim(Read(output / "enabled")) == "enabled") found.monitor = Edid(Read(output / "edid"));
    // The card of the default route.
    const std::string routes = Read(root / "proc/net/route");
    const size_t route = routes.find("\t00000000\t"), start = route == std::string::npos ? 0 : routes.rfind('\n', route) + 1;
    if (route != std::string::npos)
        found.net = Udev(root, "n" + Trim(Read(root / "sys/class/net" / routes.substr(start, route - start) / "ifindex")));
    // shortcut: the first card that is no HDMI output, to follow the sound server when a PC with several cards shows the wrong one
    const std::string cards = Read(root / "proc/asound/cards");
    for (const fs::path &card : List(root / "proc/asound"))
    {
        const std::string number = card.filename().string();
        if (!found.sound.empty() || number.rfind("card", 0) || number.size() < 5 || number[4] < '0' || number[4] > '9' || !fs::exists(card / "pcm0p")) continue;
        std::string codec = Line(Read(card / "codec#0"), "Codec:");
        if (codec.find("HDMI") != std::string::npos) continue;
        codec.resize(std::min(codec.find(" rev"), codec.size()));
        if (codec.empty()) // " 0 [Live           ]: EMU10K1 - SB Live! 5.1"
        {
            const size_t line = ("\n" + cards).find("\n" + std::string(number.size() < 6 ? " " : "") + number.substr(4) + " ["), name = cards.find(" - ", line);
            if (line != std::string::npos && name != std::string::npos) codec = Trim(cards.substr(name + 3, cards.find('\n', name) - name - 3));
        }
        found.sound = codec;
    }
    for (const fs::path &block : List(root / "sys/class/block"))
    {
        const std::string model = Trim(Read(block / "device/model")), maker = Trim(Read(block / "device/vendor"));
        const bool cd = !block.filename().string().rfind("sr", 0);
        if (model.empty() || (!cd && Trim(Read(block / "removable")) != "0") || !(cd ? found.cd : found.disk).empty()) continue;
        (cd ? found.cd : found.disk) = model;
        (cd ? found.cd_maker : found.disk_maker) = maker == "ATA" || maker.rfind("0x", 0) == 0 ? "" : maker;
    }
    std::string processor = Read(root / "proc/cpuinfo");
    processor = Line(processor, "model name");
    if (!processor.empty() && processor[0] == ':') found.processor = Processor(processor.substr(1));
    return found;
}

inline std::string Get(Registry::Store &store, unsigned root, const std::string &key, const char *name)
{
    unsigned node = 0; bool created = false; const Registry::Value *value = nullptr;
    if (store.Open(store.roots[root], key.c_str(), false, node, created) || store.Query(node, name, value) || value->type != 1 || !value->data) return "";
    return std::string((const char *)value->data, strnlen((const char *)value->data, value->size));
}
// Only where Windows has the device, and only when it changes.
inline void Put(Registry::Store &store, unsigned root, const std::string &key, const char *name, const std::string &text)
{
    unsigned node = 0; bool created = false;
    if (text.empty() || Get(store, root, key, name) == text || store.Open(store.roots[root], key.c_str(), false, node, created)) return;
    store.Set(node, name, 1, text.c_str(), unsigned(text.size()) + 1);
}
inline std::string Child(Registry::Store &store, const std::string &key)
{
    unsigned node = 0, child = 0; bool created = false;
    if (store.Open(store.roots[2], key.c_str(), false, node, created) || store.EnumKey(node, 0, child)) return "";
    return key + "\\" + store.nodes[child].name;
}
inline void Apply(Registry::Store &store, const Found &found)
{
    using namespace Neo98Hardware;
    static std::string kept[7];
    const std::string classes = "System\\CurrentControlSet\\Services\\Class\\";
    // The name for programs is the one Windows shows, so a card without a
    // name today (no network yet) keeps that of the last time.
    const auto device = [&](std::string &keep, const char *&shown, const char *node, const std::string &driver, const std::string &name) {
        Put(store, 2, node, "DeviceDesc", name);
        Put(store, 2, classes + driver, "DriverDesc", name);
        keep = Get(store, 2, node, "DeviceDesc");
        if (!keep.empty()) shown = keep.c_str();
    };
    device(kept[0], names.display, DisplayNode, "Display\\0000", found.display);
    device(kept[1], names.monitor, MonitorNode, MonitorDriver, found.monitor);
    device(kept[2], names.sound, SoundNode, SoundDriver, found.sound);
    device(kept[3], names.net, "Enum\\Root\\Net\\0001", NetDriver, found.net);
    if (!found.sound.empty())
    {
        const std::string media = std::string(MediaResources) + "\\", before = Get(store, 2, media + "wave\\" + SoundResource, "FriendlyName");
        const char *mapper = "Software\\Microsoft\\Multimedia\\Sound Mapper";
        kept[4] = found.sound.substr(0, 31); // MAXPNAMELEN
        names.wave_out = names.wave_in = names.mixer = kept[4].c_str();
        for (const char *part : {"wave\\", "mixer\\"})
            for (const char *value : {"Description", "FriendlyName"}) Put(store, 2, media + part + SoundResource, value, kept[4]);
        for (const char *value : {"Playback", "Record"})
        {
            const std::string chosen = Get(store, 1, mapper, value);
            if (chosen == before || chosen == WaveOutName || chosen == WaveInName) Put(store, 1, mapper, value, kept[4]);
        }
    }
    if (!found.midi.empty())
    {
        const std::string entry = std::string(MediaResources) + "\\midi\\" + SoundResource, before = Get(store, 2, entry, "FriendlyName");
        const char *mapper = "Software\\Microsoft\\Windows\\CurrentVersion\\Multimedia\\MIDIMap";
        kept[6] = found.midi;
        names.midi_out = kept[6].c_str();
        for (const char *value : {"Description", "FriendlyName"}) Put(store, 2, entry, value, kept[6]);
        const std::string chosen = Get(store, 1, mapper, "CurrentInstrument");
        // Setup found no sound hardware, so nothing is chosen at first.
        if (chosen.empty() || chosen == before || chosen == MidiOutName) Put(store, 1, mapper, "CurrentInstrument", kept[6]);
    }
    const auto drive = [&](const std::string &node, const std::string &maker, const std::string &model) {
        if (node.empty() || model.empty()) return;
        Put(store, 2, node, "DeviceDesc", Trim(maker + " " + model));
        std::string first = maker.substr(0, 8), second = model.substr(0, 16); // the fields of an inquiry
        first.resize(8, ' '); second.resize(16, ' ');
        Put(store, 2, node, "Manufacturer", first);
        Put(store, 2, node, "ProductId", second);
    };
    drive(Child(store, CdDevice), found.cd_maker, found.cd);
    const std::string disk = Child(store, "Enum\\ESDI");
    if (!disk.empty()) drive(Child(store, disk), found.disk_maker, found.disk);
    kept[5] = found.processor.substr(0, 39); // the room of what it replaces
    if (!kept[5].empty()) names.processor = kept[5].c_str();
}
}
