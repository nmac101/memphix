// SPDX-License-Identifier: GPL-2.0-or-later
// A folder of the Linux user as a drive (HostVolume::Drive::Shared): the
// folder keeps its files, permissions and links, and gets no index files.
//     python3 tools/test_linux_folder.py
#include "host_volume.h"
#include <cassert>
#include <fstream>
#undef NDEBUG
#include <cassert>
using Path = std::string;
static unsigned ModeOf(const Path &path) { struct stat info{}; return lstat(path.c_str(), &info) ? 0 : info.st_mode & 07777; }
static bool There(const Path &path) { struct stat info; return !lstat(path.c_str(), &info); }
static void Make(const Path &path, unsigned mode = 0644) { std::ofstream(path) << "text"; chmod(path.c_str(), mode); }
int main(int, char **argv)
{
    const Path base = argv[1], home = base + "/home", other = base + "/other";
    for (const Path &folder : {home, other, home + "/Private", home + "/Real", home + "/RECYCLED"}) assert(!mkdir(folder.c_str(), 0755));
    chmod((home + "/Private").c_str(), 0700);
    Make(home + "/Private/key", 0600); Make(home + "/run.sh", 0755); Make(home + "/.hidden"); Make(home + "/a:b"); Make(other + "/kept");
    Make(home + "/Case"); Make(home + "/CASE");
    assert(!symlink(other.c_str(), (home + "/Link").c_str()) && !symlink("/", (home + "/Everything").c_str()));
    assert(!symlink(other.c_str(), (home + "/RECYCLED/Dh1").c_str()) && !symlink(other.c_str(), (home + "/Docs").c_str()));
    assert(!symlink("nowhere", (home + "/Broken").c_str()) && !mkfifo((home + "/Pipe").c_str(), 0644));
    { std::ofstream large(home + "/large"); } assert(!truncate((home + "/large").c_str(), off_t(5) << 30));
    setenv("MEMPHIX_DOCUMENTS", (home + "/Docs").c_str(), 1); setenv("HOME", home.c_str(), 1);
    assert(HostVolume::GuestFolder("MEMPHIX_DOCUMENTS") == "H:\\Docs");

    HostVolume::Drive drive;
    drive.Shared();
    assert(drive.Open(home.c_str(), true, "somebody") && Path(drive.Label()) == "somebody");
    Volume::Entry entry;
    Path seen;
    for (unsigned i = 0; drive.Child("H:\\", i, entry); ++i) seen += Path(entry.name) + "|";
    for (const char *name : {"Private|", "run.sh|", ".hidden|", "a_b|", "Link|", "Docs|"}) assert(seen.find(name) != Path::npos);
    for (const char *name : {"Everything|", "Broken|", "Pipe|"}) assert(seen.find(name) == Path::npos);
    assert(drive.Find("H:\\.hidden", entry) && entry.attributes & 2);
    char text[8]; unsigned done = 0;
    assert(!drive.Read("H:\\a_b", 0, text, 4, done) && done == 4);
    assert(drive.Find("H:\\large", entry) && entry.size == 0xffffffffu && drive.Read("H:\\large", 0, text, 4, done));

    // Permissions: only the read-only attribute, and only of files.
    assert(!drive.SetAttributes("H:\\Private", 16) && ModeOf(home + "/Private") == 0700);
    assert(!drive.SetAttributes("H:\\Private\\key", 32) && ModeOf(home + "/Private/key") == 0600);
    assert(!drive.SetAttributes("H:\\run.sh", 33) && ModeOf(home + "/run.sh") == 0555);
    assert(!drive.SetAttributes("H:\\run.sh", 32) && ModeOf(home + "/run.sh") == 0755);

    // What is not shown is not written over.
    entry = {};
    assert(drive.Create("H:\\Broken", 128, false, entry) && !There(home + "/nowhere"));
    assert(drive.Rename("H:\\run.sh", "H:\\Pipe") && There(home + "/run.sh"));

    // Links: nothing is deleted through one, but in a folder the user named.
    assert(drive.Remove("H:\\Link\\kept", false, false) == 5 && There(other + "/kept"));
    assert(drive.Find("H:\\RECYCLED\\Dh1", entry) && !(entry.attributes & 16));
    assert(!drive.Remove("H:\\RECYCLED\\Dh1", false, false) && !There(home + "/RECYCLED/Dh1") && There(other + "/kept"));
    assert(!drive.Remove("H:\\Docs\\kept", false, false) && !There(other + "/kept"));

    // The usual work, and no trace but what was made.
    entry = {};
    assert(!drive.Create("H:\\Real\\Long name.txt", 128, false, entry) && !drive.Write("H:\\Real\\Long name.txt", 0, "abc", 3, done));
    assert(!drive.Rename("H:\\Real\\Long name.txt", "H:\\Real\\Other name.txt") && There(home + "/Real/Other name.txt"));
    assert(!drive.Remove("H:\\Real\\Other name.txt", false, false) && !drive.Remove("H:\\Real", true, false) && !There(home + "/Real"));
    drive.Flush();
    assert(system(("test -z \"$(find '" + base + "' -name '.neo98*')\"").c_str()) == 0);

    HostVolume::Drive all;
    all.Shared();
    assert(all.Open("/", false, "/") && all.Find("Z:\\etc\\passwd", entry) && !all.Find("Z:\\proc", entry));
    assert(all.Find(("Z:" + base + "/home/run.sh").c_str(), entry) && all.Remove(("Z:" + base + "/home/run.sh").c_str(), false, false) == 19);
    puts("Linux folder: ok");
}
