/* libXext's DPMS for an X server without it (Xvfb), for tests/idle_watch.py: LD_PRELOAD this.
 * Each call goes as a line to the file that DPMS_LOG names; the monitor is on or off as
 * DPMS_LOG.level says ("0" or "3", on without the file).
 * gcc -shared -fPIC -o dpms-stand-in.so tests/dpms-stand-in.c */
#include <stdio.h>
#include <stdlib.h>
#include <X11/Xlib.h>
#include <X11/Xmd.h>

static void say(const char *what, int value)
{
    FILE *file = fopen(getenv("DPMS_LOG"), "a");
    if (!file) return;
    fprintf(file, "%s %d\n", what, value);
    fclose(file);
}

Bool DPMSQueryExtension(Display *d, int *event, int *error) { return True; }
Bool DPMSCapable(Display *d) { return True; }
Status DPMSEnable(Display *d) { return 1; }
Status DPMSSetTimeouts(Display *d, CARD16 standby, CARD16 suspend, CARD16 off) { say("off", off); return 1; }
Status DPMSForceLevel(Display *d, CARD16 level) { say("level", level); return 1; }

Status DPMSInfo(Display *d, CARD16 *level, BOOL *state)
{
    char name[4096];
    int value = 0;
    FILE *file;
    snprintf(name, sizeof(name), "%s.level", getenv("DPMS_LOG"));
    if ((file = fopen(name, "r")))
    {
        if (fscanf(file, "%d", &value) != 1) value = 0;
        fclose(file);
    }
    *level = value;
    *state = True;
    return 1;
}
