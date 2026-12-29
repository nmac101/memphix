// SPDX-License-Identifier: GPL-2.0-or-later
// The trash of the Linux user (freedesktop.org) as the Recycle Bin of a drive:
// what H:\RECYCLED holds are the files of ~/.local/share/Trash under the names
// Windows gives them (DH0.TXT), and its INFO2 is made from their .trashinfo.
//   INFO2  a head of 20 bytes, then 280 for each file: where it was (260, its
//          first byte zero when the file is gone), number, drive, time, size
// The size is only for Windows to empty the bin by itself when it is full,
// oldest first; it is 0 here, so that it never does that to the user's trash.
#pragma once
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <fcntl.h>
#include <map>
#include <spawn.h>
#include <string>
#include <thread>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>
namespace HostVolume { inline std::string ToGuest(const std::string &); }
namespace HostTrash
{
constexpr size_t Head = 20, Size = 280;
// To another disk, which rename cannot do.
// shortcut: Windows waits for the copy; when someone moves large files that way.
inline bool Move(const std::string &from, const std::string &to)
{
    const char *command[] = {"mv", "-T", "--", from.c_str(), to.c_str(), nullptr};
    pid_t child; int status = 0;
    // A thread of its own, like Desktop::Run of host_desktop_linux.h.
    int failed = 0;
    std::thread([&] { failed = posix_spawnp(&child, "mv", nullptr, nullptr, const_cast<char **>(command), environ); }).join();
    if (failed) return false;
    while (waitpid(child, &status, 0) < 0) if (errno != EINTR) return false;
    return WIFEXITED(status) && !WEXITSTATUS(status);
}
class Trash
{
    std::string folder;
    std::map<std::string, std::string> names; // of Windows, in capitals, to those on the disk
    unsigned next = 0;
    static std::string Capitals(std::string text)
    {
        for (char &c : text) if (c >= 'a' && c <= 'z') c = char(c - 32);
        return text;
    }
    static void Put(std::string &out, size_t at, unsigned long long value, int bytes) { while (bytes--) { out[at++] = char(value); value >>= 8; } }
    static unsigned Get(const std::string &in, size_t at) { unsigned value = 0; for (int i = 3; i >= 0; --i) value = value << 8 | (unsigned char)in[at + size_t(i)]; return value; }
    static std::string Extension(const std::string &path)
    {
        const size_t dot = path.rfind('.'), slash = path.find_last_of("/\\");
        return dot == std::string::npos || (slash != std::string::npos && dot < slash) ? "" : path.substr(dot);
    }
    std::string InfoFile(const std::string &disk) const { return folder + "/info/" + disk + ".trashinfo"; }
    // Where the file was and when it was deleted.
    bool Origin(const std::string &disk, std::string &path, time_t &when) const
    {
        FILE *file = fopen(InfoFile(disk).c_str(), "r");
        if (!file) return false;
        char line[8192];
        path.clear(); when = 0;
        while (fgets(line, sizeof line, file))
        {
            line[strcspn(line, "\r\n")] = 0;
            if (!strncmp(line, "Path=", 5) && path.empty())
                for (const char *at = line + 5; *at; ++at)
                {
                    char code[3] = {};
                    if (*at == '%' && at[1] && at[2]) { code[0] = at[1]; code[1] = at[2]; path += char(strtoul(code, nullptr, 16)); at += 2; }
                    else path += *at;
                }
            struct tm date{};
            if (!strncmp(line, "DeletionDate=", 13) && strptime(line + 13, "%Y-%m-%dT%H:%M:%S", &date)) { date.tm_isdst = -1; when = mktime(&date); }
        }
        fclose(file);
        return !path.empty() && path[0] == '/';
    }

  public:
    std::string files, info = Empty();
    // Never without its head: Windows loses the first file it puts into a bin
    // that is there and has no index.
    static std::string Empty() { std::string head(Head, '\0'); Put(head, 0, 4, 4); Put(head, 12, Size, 4); return head; }
    bool Open()
    {
        if (!files.empty()) return true;
        const char *data = getenv("XDG_DATA_HOME"), *home = getenv("HOME");
        if (!home) return false;
        const std::string base = data && data[0] == '/' ? data : std::string(home) + "/.local/share";
        for (size_t at = 1; at != std::string::npos; ) { at = base.find('/', at + 1); mkdir(base.substr(0, at).c_str(), 0700); }
        folder = base + "/Trash";
        for (const std::string &path : {folder, folder + "/files", folder + "/info"})
            if (mkdir(path.c_str(), 0700) && errno != EEXIST) return false;
        files = folder + "/files";
        return true;
    }
    // The name Windows has for a file of the trash; none when it cannot name it.
    std::string Name(const std::string &disk) const
    {
        for (const auto &[name, known] : names) if (known == disk) return name;
        return "";
    }
    // Takes in what Linux put into the trash or took out of it. `home` is H:.
    void Sync(const std::string &home)
    {
        for (auto it = names.begin(); it != names.end();)
        {
            struct stat status;
            if (!lstat((files + "/" + it->second).c_str(), &status)) { ++it; continue; }
            for (size_t at = Head; at + Size <= info.size(); at += Size)
                if (Get(info, at + 260) == unsigned(strtoul(it->first.c_str() + 2, nullptr, 10))) info[at] = 0;
            it = names.erase(it);
        }
        std::vector<std::pair<time_t, std::pair<std::string, std::string>>> fresh;
        if (DIR *directory = opendir(files.c_str()))
        {
            while (const auto *entry = readdir(directory))
            {
                std::string path; time_t when = 0;
                const std::string disk = entry->d_name;
                if (disk != "." && disk != ".." && Name(disk).empty() && Origin(disk, path, when)) fresh.push_back({when, {disk, path}});
            }
            closedir(directory);
        }
        std::sort(fresh.begin(), fresh.end());
        for (const auto &[when, file] : fresh)
        {
            const std::string &path = file.second;
            const bool own = !path.compare(0, home.size() + 1, home + "/");
            std::string guest = (own ? "H:" : "Z:") + HostVolume::ToGuest(own ? path.substr(home.size()) : path);
            for (size_t i = 2; i < guest.size(); ++i) if (guest[i] == '/') guest[i] = '\\'; else if (strchr(":*?\"<>|", guest[i])) guest[i] = '_';
            if (guest.size() >= 260) continue;
            const size_t at = info.size();
            info.resize(at + Size);
            memcpy(&info[at], guest.data(), guest.size());
            Put(info, at + 260, next, 4); Put(info, at + 264, 7, 4);
            Put(info, at + 268, (static_cast<unsigned long long>(when) + 11644473600ull) * 10000000ull, 8);
            names[Capitals("DH" + std::to_string(next++) + Extension(guest))] = file.first;
        }
    }
    // A place in the trash for `source`, which Windows calls `name` there.
    bool Reserve(const std::string &source, const std::string &name, std::string &target)
    {
        const std::string leaf = source.substr(source.rfind('/') + 1), extension = Extension(leaf), stem = leaf.substr(0, leaf.size() - extension.size());
        for (unsigned n = 1; n < 10000; ++n)
        {
            const std::string disk = n == 1 ? leaf : stem + "." + std::to_string(n) + extension;
            struct stat status;
            if (!lstat((files + "/" + disk).c_str(), &status)) continue;
            const int file = open(InfoFile(disk).c_str(), O_CREAT | O_EXCL | O_WRONLY, 0600);
            if (file < 0) { if (errno == EEXIST) continue; return false; }
            std::string text = "[Trash Info]\nPath=";
            for (const unsigned char c : source)
            {
                char code[4];
                if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || strchr("/-_.~", c)) text += char(c);
                else { snprintf(code, sizeof code, "%%%02X", c); text += code; }
            }
            const time_t now = time(nullptr); struct tm local{}; char date[40];
            strftime(date, sizeof date, "\nDeletionDate=%Y-%m-%dT%H:%M:%S\n", localtime_r(&now, &local));
            text += date;
            const bool whole = write(file, text.data(), text.size()) == ssize_t(text.size());
            if (close(file) || !whole) { unlink(InfoFile(disk).c_str()); return false; }
            names[Capitals(name)] = disk;
            next = std::max(next, unsigned(strtoul(name.c_str() + std::min<size_t>(2, name.size()), nullptr, 10)) + 1);
            target = files + "/" + disk;
            return true;
        }
        return false;
    }
    // The file left the trash: restored, or deleted for good.
    void Gone(const std::string &name)
    {
        const auto at = names.find(Capitals(name));
        if (at == names.end()) return;
        unlink(InfoFile(at->second).c_str());
        names.erase(at);
    }
    // INFO2 as Windows wrote it.
    void Take(std::string text)
    {
        info = text.size() < Head ? Empty() : std::move(text);
        for (size_t at = Head; at + Size <= info.size(); at += Size) Put(info, at + 276, 0, 4);
    }
    void Forget() { info = Empty(); names.clear(); next = 0; }
};
}
