// SPDX-License-Identifier: GPL-2.0-or-later
// A floppy that is looked for on use, and the sound output that rests.
//     python3 tools/test_linux_folder.py
#include "host_volume.h"
#include "../src/sound.h"
#include <fstream>
#undef NDEBUG
#include <cassert>
namespace Sound { namespace Speaker { void Reset() {} } namespace Microphone { void ResetAll() {} } }
static HostVolume::Drive disk;
static int looked = 0, opened = 0;
static bool inserted = false;
static short block[1024 * 2];
static void Tone(void *owner, short *out, unsigned frames) { for (unsigned i = 0; i < frames * 2; ++i) out[i] = *(bool *)owner ? 99 : 0; }
int main(int, char **folder)
{
    std::filesystem::create_directory(std::string(folder[1]) + "/a");
    std::ofstream(std::string(folder[1]) + "/a/LETTER.TXT") << "x";
    disk.Shared(false);
    assert(disk.Open((std::string(folder[1]) + "/a").c_str(), true, ""));
    Volume::Mount('A', nullptr, Volume::Removable, false);
    assert(Volume::Exists('A'));
    Volume::Mount('E', nullptr, Volume::Removable, false);
    assert(!Volume::Exists('E')); // a stick that is gone takes its letter along
    static Files::Store store;
    Volume::Wake = [](char letter) {
        ++looked;
        if (!inserted || letter != 'A') return false;
        if (!Volume::Mounted('A')) { Volume::Mount('A', &disk, Volume::Removable, true); store.ChangeMedium('A', true); }
        return true;
    };
    Files::U node = 0;
    assert(store.Drive('A') && store.DriveType('A') == 2 && !looked);
    assert(store.Lookup("A:\\LETTER.TXT", node) == 21 && looked == 1);
    inserted = true;
    assert(store.Lookup("A:\\LETTER.TXT", node) == 0 && !store.InUse('A'));
    // No Recycle Bin on a disk that comes and goes.
    assert(store.Lookup("A:\\RECYCLED", node) == 2);
    assert(!std::filesystem::exists(std::string(folder[1]) + "/a/.neo98-index"));

    Sound::Output output;
    output.Start = [](void *) { ++opened; return true; };
    Sound::SetOutput(output);
    auto &mixer = Sound::Shared();
    bool playing = true;
    const unsigned always = mixer.OpenGenerator(Tone, &playing);
    playing = false;
    mixer.Render(block, 1024);
    assert(!mixer.Quiet()); // a silent piece of music goes on
    mixer.Close(always);
    const unsigned rests = mixer.OpenGenerator(Tone, &playing, [](void *) { return true; });
    mixer.Render(block, 1024);
    assert(mixer.Quiet() == 1024);
    playing = true;
    mixer.Render(block, 1024);
    assert(!mixer.Quiet());
    mixer.Close(rests);
    const unsigned wave = mixer.Open({});
    mixer.Render(block, 1024);
    assert(mixer.Quiet() == 1024);
    const int before = opened;
    const unsigned char bytes[4096] = {};
    assert(!mixer.Submit(wave, bytes, sizeof bytes, 1, 0, 0) && opened == before + 1 && !mixer.Quiet());
    mixer.Render(block, 16);
    assert(!mixer.Quiet()); // silence a program plays is not quiet
    puts("Linux drives: ok");
}
