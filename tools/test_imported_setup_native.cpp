// SPDX-License-Identifier: GPL-2.0-or-later
#include "host_registry.h"
#include <cassert>
#include <cstdlib>
#include <unistd.h>

int main()
{
    char folder[] = "/tmp/neo98-imported-setup-XXXXXX";
    assert(mkdtemp(folder));
    auto *store = new Registry::Store;
    unsigned setup = 0;
    bool created = false;
    assert(!store->Open(store->roots[2], "Software\\Microsoft\\Windows\\CurrentVersion\\Setup",
                        true, setup, created));
    assert(!store->Set(setup, "HWSetup", 1, "1", 1));
    assert(!HostRegistry::FinishImportedSetup(*store, folder));
    const Registry::Value *value = nullptr;
    assert(!store->Query(setup, "HWSetup", value));
    const std::string marker = std::string(folder) + "/.neo98-setup.json";
    FILE *file = fopen(marker.c_str(), "wb");
    assert(file);
    fputs("{}\n", file);
    fclose(file);
    const unsigned other = 1;
    assert(!store->Set(setup, "HWSetup", 4, &other, sizeof other));
    assert(!HostRegistry::FinishImportedSetup(*store, folder));
    assert(!store->Query(setup, "HWSetup", value) && value->type == 4);
    assert(!store->Set(setup, "HWSetup", 1, "2", 2));
    assert(!HostRegistry::FinishImportedSetup(*store, folder));
    assert(!store->Query(setup, "HWSetup", value) && value->data[0] == '2');
    assert(!store->Set(setup, "HWSetup", 1, "1", 1));
    assert(HostRegistry::FinishImportedSetup(*store, folder));
    assert(store->Query(setup, "HWSetup", value) == 2);
    assert(!HostRegistry::FinishImportedSetup(*store, folder));
    // A subsequent guest installer owns its new flag, even across calls.
    assert(!store->Set(setup, "HWSetup", 1, "1", 2));
    assert(!HostRegistry::FinishImportedSetup(*store, folder));
    assert(!store->Query(setup, "HWSetup", value) && value->size == 2);
    // The desktop session: the user's name every time, Welcome only once.
    const auto text = [&](const char *path, const char *name) {
        unsigned key = 0;
        return store->Open(store->roots[2], path, false, key, created) || store->Query(key, name, value)
            ? std::string() : std::string(reinterpret_cast<const char *>(value->data), value->size - 1);
    };
    static const char run[] = "Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    HostRegistry::StartDesktopSession(*store, "ana");
    assert(text("Network\\Logon", "username") == "ana" && text("System\\CurrentControlSet\\Control", "Current User") == "ana");
    assert(text(run, "Welcome") == "C:\\WINDOWS\\welcome.exe");
    unsigned key = 0;
    assert(!store->Open(store->roots[2], run, false, key, created) && !store->DeleteValue(key, "Welcome"));
    HostRegistry::StartDesktopSession(*store, "rui");
    HostRegistry::StartDesktopSession(*store, "not a name");
    HostRegistry::StartDesktopSession(*store, nullptr);
    assert(text("Network\\Logon", "username") == "rui" && text(run, "Welcome").empty());
    delete store;
    unlink(marker.c_str());
    rmdir(folder);
    puts("IMPORTED SETUP PASS: unmarked drive and other flags untouched, stale flag cleared once, later guest setup preserved, desktop session names the user and starts Welcome once");
}
