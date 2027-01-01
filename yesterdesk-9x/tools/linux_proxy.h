// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <map>
#include <string>
#include <vector>
namespace LinuxControl
{
// Internet Options: the server for each protocol, and where to go without one.
struct Proxy
{
    std::map<std::string, std::string> servers; // http, https, socks: host:port
    std::string without, script;
    static std::vector<std::string> Split(const std::string &text, const char *by)
    {
        std::vector<std::string> parts;
        for (size_t at = 0; at < text.size();)
        {
            const size_t end = std::min(text.find_first_of(by, at), text.size());
            if (end > at) parts.push_back(text.substr(at, end - at));
            at = end + 1;
        }
        return parts;
    }
    static Proxy Parse(bool enabled, const std::string &server, const std::string &override, const std::string &script)
    {
        Proxy out;
        out.script = script;
        if (!enabled) return out;
        for (std::string part : Split(server, "; "))
        {
            const size_t equals = part.find('=');
            const std::string protocol = equals == std::string::npos ? "" : part.substr(0, equals);
            std::string host = part.substr(equals == std::string::npos ? 0 : equals + 1);
            if (const size_t scheme = host.find("://"); scheme != std::string::npos) host.erase(0, scheme + 3);
            if (host.empty()) continue;
            if (protocol.empty()) out.servers["http"] = out.servers["https"] = host;
            else if (protocol == "http" || protocol == "https" || protocol == "socks") out.servers[protocol] = host;
        }
        for (const std::string &part : Split(override, "; ,")) out.without += (out.without.empty() ? "" : ",") + (part == "<local>" ? std::string("localhost,127.0.0.1") : part);
        return out;
    }
};
}
