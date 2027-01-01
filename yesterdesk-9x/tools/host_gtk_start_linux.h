// SPDX-License-Identifier: GPL-2.0-or-later
// Starts GTK and lets it work, for the host and for the setup screen of yesterdesk-nt.
#pragma once
#include <SDL.h>
#include <gtk/gtk.h>
#include <clocale>
#include <cstdlib>
#include <cstring>
namespace LinuxGtk
{
inline bool ready = false;
inline bool Init()
{
    if (ready)
        return true;
    g_set_prgname("neo98");
    g_set_application_name("Neo98");
    // The embedded SDL surface and GTK must use the same window system.
    if (SDL_GetCurrentVideoDriver() && !strcmp(SDL_GetCurrentVideoDriver(), "x11"))
    {
        setenv("GDK_BACKEND", "x11", 1);
        gdk_set_allowed_backends("x11");
    }
    ready = gtk_init_check(nullptr, nullptr);
    // GTK takes the locale of the environment. The runtime formats and
    // reads numbers with the C library as Win98 does, with a point.
    setlocale(LC_NUMERIC, "C");
    return ready;
}
inline void Pump()
{
    if (ready)
    {
        while (g_main_context_iteration(nullptr, FALSE))
        {
        }
        gdk_display_flush(gdk_display_get_default());
    }
}
}
