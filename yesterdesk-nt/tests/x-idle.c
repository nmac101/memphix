/* Print the X server's idle time (the XSync counter that session/idle-watch.c
 * follows) every FIRST argument seconds, SECOND argument times. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <X11/Xlib.h>
#include <X11/extensions/sync.h>

int main(int argc, char **argv)
{
    Display *display = XOpenDisplay(NULL);
    int event, error, major, minor, count, i, step = atoi(argv[1]), times = atoi(argv[2]);
    XSyncSystemCounter *counters;
    XSyncCounter idle = 0;
    XSyncValue value;

    if (!display || !XSyncQueryExtension(display, &event, &error) || !XSyncInitialize(display, &major, &minor)) return 1;
    counters = XSyncListSystemCounters(display, &count);
    for (i = 0; i < count; i++) if (!strcmp(counters[i].name, "IDLETIME")) idle = counters[i].counter;
    for (i = 0; i < times; i++)
    {
        XSyncQueryCounter(display, idle, &value);
        printf("%d:%.1f ", i * step, XSyncValueLow32(value) / 1000.);
        fflush(stdout);
        sleep(step);
    }
    printf("\n");
    return 0;
}
