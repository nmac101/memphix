// SPDX-License-Identifier: GPL-2.0-or-later
// The names of the real devices (tools/host_names_linux.h) out of a made-up /sys and /proc.
//     python3 tools/test_linux_folder.py
#include "host_names_linux.h"
#undef NDEBUG
#include <cassert>
#include <cstdio>
int main(int, char **argv)
{
    using namespace LinuxNames;
    const fs::path root = argv[1];
    const auto file = [&](const std::string &path, const std::string &text) {
        fs::create_directories((root / path).parent_path());
        std::ofstream(root / path, std::ios::binary) << text;
    };
    const Found none = Look(root);
    assert(none.display.empty() && none.monitor.empty() && none.net.empty() && none.sound.empty() && none.cd.empty() && none.disk.empty() && none.processor.empty());
    file("sys/bus/pci/devices/0000:01:00.0/boot_vga", "1\n");
    file("run/udev/data/+pci:0000:01:00.0", "E:ID_VENDOR_FROM_DATABASE=NVIDIA Corporation\nE:ID_MODEL_FROM_DATABASE=G98 [GeForce 8400 GS Rev. 2]\n");
    std::string edid(128, '\0');
    edid.replace(108, 18, std::string("\0\0\0\xfc\0", 5) + "Nokia 447Za\n ");
    file("sys/class/drm/card0-DVI-I-1/enabled", "disabled\n");
    file("sys/class/drm/card0-VGA-1/enabled", "enabled\n");
    file("sys/class/drm/card0-VGA-1/edid", edid);
    file("proc/net/route", "Iface\tDestination\tGateway\neth0\t0001A8C0\t00000000\neth1\t00000000\t0101A8C0\n");
    file("sys/class/net/eth1/ifindex", "3\n");
    file("run/udev/data/n3", "E:ID_VENDOR_FROM_DATABASE=Realtek Semiconductor Co., Ltd.\nE:ID_MODEL_FROM_DATABASE=RTL8111/8168 PCI Express Gigabit Ethernet Controller (Some Board)\n");
    file("proc/asound/cards", " 0 [NVidia         ]: HDA-Intel - HDA NVidia\n                      HDA NVidia at 0\n 1 [Live           ]: EMU10K1 - SB Live! 5.1\n                      at 1\n");
    file("proc/asound/card0/codec#0", "Codec: Nvidia GPU aa HDMI/DP\n");
    file("proc/asound/card0/pcm0p/info", "");
    file("proc/asound/card1/pcm0p/info", "");
    file("sys/class/block/sr0/device/vendor", "HL-DT-ST\n");
    file("sys/class/block/sr0/device/model", "DVDRAM GH20NS15 \n");
    file("sys/class/block/sda/device/model", "USB Stick\n");
    file("sys/class/block/sda/removable", "1\n");
    file("sys/class/block/sdb/device/vendor", "ATA     \n");
    file("sys/class/block/sdb/device/model", "WDC WD5000AZLX-2\n");
    file("sys/class/block/sdb/removable", "0\n");
    file("proc/cpuinfo", "processor\t: 0\nmodel name\t: Intel(R) Core(TM)2 Duo CPU     E7400  @ 2.80GHz\n");
    const Found all = Look(root);
    for (const auto *text : {&all.display, &all.monitor, &all.net, &all.sound, &all.cd, &all.disk, &all.processor}) puts(text->c_str());
    assert(all.display == "NVIDIA GeForce 8400 GS Rev. 2" && all.monitor == "Nokia 447Za");
    assert(all.net == "Realtek RTL8111/8168 PCI Express Gigabit Ethernet Controller" && all.sound == "SB Live! 5.1");
    assert(all.cd_maker == "HL-DT-ST" && all.cd == "DVDRAM GH20NS15" && all.disk_maker.empty() && all.disk == "WDC WD5000AZLX-2");
    assert(all.processor == "Intel Core2 Duo E7400");
    assert(Device("Advanced Micro Devices, Inc. [AMD/ATI]", "RV610 [Radeon HD 2400 PRO]") == "AMD Radeon HD 2400 PRO");
    assert(Device("Intel Corporation", "82865G Integrated Graphics Controller") == "Intel 82865G Integrated Graphics Controller");
    file("proc/asound/card1/codec#0", "Codec: Realtek ALC662 rev1\n");
    assert(Look(root).sound == "Realtek ALC662");
    puts("Linux names: ok");
}
