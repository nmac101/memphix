// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <gio/gio.h>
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
    bool Empty() const { return servers.empty() && script.empty(); }
    // For programs that follow GNOME's setting, browsers among them.
    void Tell() const
    {
        const bool none = Empty();
        GSettingsSchemaSource *source = g_settings_schema_source_get_default();
        GSettingsSchema *schema = source ? g_settings_schema_source_lookup(source, "org.gnome.system.proxy", TRUE) : nullptr;
        if (!schema) return;
        g_settings_schema_unref(schema);
        GSettings *settings = g_settings_new("org.gnome.system.proxy");
        g_settings_set_string(settings, "mode", none ? "none" : servers.empty() ? "auto" : "manual");
        g_settings_set_string(settings, "autoconfig-url", script.c_str());
        gchar **hosts = g_strsplit(without.c_str(), ",", -1);
        g_settings_set_strv(settings, "ignore-hosts", hosts);
        g_strfreev(hosts);
        for (const char *protocol : {"http", "https", "socks"})
        {
            const auto at = servers.find(protocol);
            const std::string server = at == servers.end() ? "" : at->second;
            const size_t colon = server.rfind(':');
            GSettings *child = g_settings_get_child(settings, protocol);
            g_settings_set_string(child, "host", server.substr(0, colon).c_str());
            g_settings_set_int(child, "port", colon == std::string::npos ? server.empty() ? 0 : 80 : std::max(0, std::min(65535, atoi(server.c_str() + colon + 1))));
            g_object_unref(child);
        }
        g_object_unref(settings);
        g_settings_sync();
    }
};
}
