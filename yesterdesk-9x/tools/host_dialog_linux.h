// SPDX-License-Identifier: GPL-2.0-or-later
// The file dialogs and message boxes of Linux programs (yesterdesk-shared/portal/dialogs.h)
// in Windows 98: a LINUX.EXE of its own asks for each what to show, and tells what was chosen.
#pragma once
#include "../src/host_devices_abi.h"
#include "../../yesterdesk-shared/portal/dialogs.h"
namespace LinuxDialog
{
static_assert(unsigned(AH_DIALOG_SAVE) == Save && unsigned(AH_DIALOG_FOLDER) == Folder && unsigned(AH_DIALOG_SEVERAL) == Several && unsigned(AH_DIALOG_MESSAGE) == Box);
class Exchanged : public Dialogs
{
  public:
    std::function<unsigned(unsigned)> owner;                            // the window of Windows around one of X11
    std::function<bool(const std::string &, std::string &)> guest, host; // paths of the other side
    // LINUX.EXE asks about its dialog, or tells what was chosen.
    unsigned Exchange(const AH_Desktop &in, AH_Desktop &out)
    {
        const auto at = open.find(in.id);
        if (at == open.end()) return 87;
        Asked &asked = at->second;
        const auto text = [&](const std::string &utf8) { snprintf(out.text, sizeof out.text, "%s", ansi(utf8).c_str()); };
        if (in.op == AH_DESK_DIALOG_END) { End(in.id, in.flags ? 0 : 1, in.parent); return 0; }
        if (in.op == AH_DESK_DIALOG_FILE && in.parent)
        {
            if (in.parent > asked.controls.size()) return 87;
            asked.controls[in.parent - 1].active = in.w;
            return 0;
        }
        if (in.op == AH_DESK_DIALOG_FILE)
        {
            std::string path;
            if (!host(std::string(in.text, strnlen(in.text, sizeof in.text)), path)) return 3;
            const std::string folder = asked.flags & Folder ? path : std::filesystem::path(path).parent_path().string();
            if (asked.flags & Save && access(access(path.c_str(), F_OK) ? folder.c_str() : path.c_str(), W_OK)) return 5;
            asked.chosen.push_back(path);
            return 0;
        }
        if (asked.flags & Box)
        {
            if (!in.parent) { text(asked.title); out.flags = asked.flags; out.hwnd = owner(asked.owner); out.w = int(asked.type); }
            else snprintf(reinterpret_cast<char *>(out.pixels), sizeof out.pixels, "%s", asked.text.c_str());
            return 0;
        }
        if (in.parent >= AH_DIALOG_CONTROL)
        {
            if (in.parent - AH_DIALOG_CONTROL >= asked.controls.size()) return 87;
            const Control &control = asked.controls[in.parent - AH_DIALOG_CONTROL];
            text(control.label); out.h = control.active; out.min_w = int(control.rows.size()); out.w = 0;
            size_t used = 0;
            for (size_t i = size_t(in.w); i < control.rows.size(); ++i, ++out.w)
            {
                const std::string row = ansi(control.rows[i].second).substr(0, 255);
                if (used + row.size() + 1 > sizeof out.pixels) break;
                memcpy(reinterpret_cast<char *>(out.pixels) + used, row.c_str(), row.size() + 1); used += row.size() + 1;
            }
            return 0;
        }
        std::string path;
        switch (in.parent)
        {
        case 0: text(asked.title); out.flags = asked.flags; out.hwnd = owner(asked.owner); out.w = int(asked.filters.size()); out.h = int(asked.filter); out.min_w = int(asked.controls.size()); break;
        case 1: if (guest(asked.folder, path)) snprintf(out.text, sizeof out.text, "%s", path.c_str()); break; // in the letters of Windows already
        case 2: if (!asked.name.empty()) snprintf(out.text, sizeof out.text, "%s", guest(asked.folder + "/" + asked.name, path) ? path.substr(path.rfind('\\') + 1).c_str() : ansi(asked.name).c_str()); break;
        default:
            if (in.parent - 3 >= asked.filters.size()) return 87;
            const char *name = ""; g_variant_get_child(asked.filters[in.parent - 3], 0, "&s", &name);
            text(name);
            snprintf(reinterpret_cast<char *>(out.pixels), sizeof out.pixels, "%s", ansi(Patterns(asked.filters[in.parent - 3])).c_str());
        }
        return 0;
    }
};
inline Exchanged dialogs;
}
