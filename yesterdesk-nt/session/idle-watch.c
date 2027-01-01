/* Tell the session supervisor when the user has been idle.
 *
 * The XP session starts its screen savers itself (session/screen.c). This
 * helper follows the X server's IDLETIME counter (XSync) with alarms, so it
 * sleeps in poll() and wakes only when the idle time is reached and when the
 * user comes back: an idle machine is not woken up. Programs that call
 * XResetScreenSaver (mpv, VLC, Wine's dinput for a joystick) reset the
 * counter and so hold the screen saver off.
 *
 * What SetThreadExecutionState and PowerSetRequest keep awake (Wine patch
 * dlls-thread-execution-state) is not input: the screen saver comes all the
 * same. Wine writes it to _YESTERDESK_NT_AWAKE on the root window: a window that
 * lives as long as what is held, the flags that are held and those whose time
 * starts afresh. 1, the system: no "sleep"; 2, the display: no power saving.
 * Wine does so while this program owns the selection _YESTERDESK_NT_IDLE_WATCH.
 *
 * The X server's own blanking is turned off, as the session replaces it, and
 * the monitor's power saving (DPMS) is set as the session asks; the X server
 * then does that by itself.
 *
 *   stdin:  idle SECONDS   report "idle" after SECONDS without input
 *           off            report nothing
 *           again          "idle" once more after the same time from now, if
 *                          no input comes
 *           sleep SECONDS  report "sleep" after SECONDS without input (Power
 *                          Options' standby or hibernation); 0: never
 *           dpms SECONDS   turn the monitor off after SECONDS; 0: never
 *   stdout: idle [XID]     the idle time was reached, with this active window
 *           active         input came after "idle"
 *           sleep          the sleeping time was reached
 *           awake          input came after "sleep"
 *
 * It exits when stdin ends or the X server goes away. */
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/extensions/dpms.h>
#include <X11/extensions/sync.h>

/* The longest idle time, so that it fits in the alarm's milliseconds */
#define LONGEST (24 * 60 * 60)
/* The flags of _YESTERDESK_NT_AWAKE, as SetThreadExecutionState has them */
#define AWAKE_SYSTEM 1
#define AWAKE_DISPLAY 2
#define AGAIN 4          /* restart(): the screen saver's time */

static Display *display;
static XSyncCounter counter;
static int alarm_event;

/* Two times without input, each with its alarm: the screen saver's and Power Options' sleep. */
static struct watch
{
    const char *reached, *back;   /* what is reported */
    XSyncAlarm alarm;
    int timeout_ms;               /* 0: off */
    int idle;                     /* REACHED was reported, and BACK not yet */
    long long from;               /* the idle time from which TIMEOUT_MS counts */
} watches[2] = {{"idle", "active", None, 0, 0, 0}, {"sleep", "awake", None, 0, 0, 0}};

static Atom awake;                /* _YESTERDESK_NT_AWAKE */
static Window holder;             /* its window */
static unsigned held;             /* AWAKE_* flags */
static XSyncAlarm input_alarm;    /* input came: the times count from 0 again */
static int dpms_seconds = -1;     /* -1: not set yet */
static long long dpms_from;
static int gone;                  /* an X error: the holder's window does not exist */

static void report(const char *word)
{
    puts(word);
    fflush(stdout);
}

static long long idle_time(void)
{
    XSyncValue value;
    if (!XSyncQueryCounter(display, counter, &value)) return 0;
    return ((long long)XSyncValueHigh32(value) << 32) | XSyncValueLow32(value);
}

static void report_reached(const struct watch *w)
{
    unsigned long count, left, *active = NULL;
    Atom type;
    int format;

    /* Who may refuse the screen saver (session/screen.c) */
    if (w == &watches[0] &&
        !XGetWindowProperty(display, DefaultRootWindow(display), XInternAtom(display, "_NET_ACTIVE_WINDOW", False), 0, 1,
                            False, XA_WINDOW, &type, &format, &count, &left, (unsigned char **)&active) &&
        format == 32 && count == 1 && active[0]) printf("idle %lu\n", active[0]);
    else puts(w->reached);
    fflush(stdout);
    if (active) XFree(active);
}

static void disarm(XSyncAlarm *alarm)
{
    if (*alarm != None) XSyncDestroyAlarm(display, *alarm);
    *alarm = None;
}

/* One alarm for the counter crossing MS upwards or downwards. */
static void set_alarm(XSyncAlarm *alarm, XSyncTestType test, long long ms)
{
    XSyncAlarmAttributes attributes;
    disarm(alarm);
    attributes.trigger.counter = counter;
    attributes.trigger.value_type = XSyncAbsolute;
    attributes.trigger.test_type = test;
    XSyncIntsToValue(&attributes.trigger.wait_value, (unsigned)ms, (int)(ms >> 32));
    XSyncIntToValue(&attributes.delta, 0);
    attributes.events = True;
    *alarm = XSyncCreateAlarm(display, XSyncCACounter | XSyncCAValueType | XSyncCATestType | XSyncCAValue |
                              XSyncCADelta | XSyncCAEvents, &attributes);
}

/* Wait for the next change. The counter is read after the alarm is set: an
 * alarm only sees the counter cross its value, which it may just have done. */
static void arm(struct watch *w)
{
    for (;;)
    {
        if (w->idle)
        {
            set_alarm(&w->alarm, XSyncNegativeTransition, w->from + w->timeout_ms - 1);
            if (idle_time() >= w->from + w->timeout_ms) return;
            w->idle = 0;
            report(w->back);
        }
        else
        {
            if (!w->timeout_ms || (w == &watches[1] && (held & AWAKE_SYSTEM)))
            {
                disarm(&w->alarm);
                return;
            }
            set_alarm(&w->alarm, XSyncPositiveTransition, w->from + w->timeout_ms);
            if (idle_time() < w->from + w->timeout_ms) return;
            w->idle = 1;
            report_reached(w);
        }
    }
}

static void set_dpms(void)
{
    int event, error;
    long long seconds = dpms_seconds;

    if (seconds < 0) return;
    if (!DPMSQueryExtension(display, &event, &error) || !DPMSCapable(display))
    {
        if (seconds) fprintf(stderr, "idle-watch: the display has no power saving (DPMS)\n");
        return;
    }
    if (seconds) DPMSEnable(display);
    /* The X server counts from the last input. */
    if (seconds) seconds += (dpms_from + 999) / 1000;
    if (held & AWAKE_DISPLAY) seconds = 0;
    DPMSSetTimeouts(display, 0, 0, seconds > 0xffff ? 0xffff : seconds);
}

static void display_on(void)
{
    int event, error;
    CARD16 level;
    BOOL enabled;
    if (DPMSQueryExtension(display, &event, &error) && DPMSInfo(display, &level, &enabled) && enabled &&
        level != DPMSModeOn) DPMSForceLevel(display, DPMSModeOn);
}

static void input_came(void)
{
    disarm(&input_alarm);
    if (dpms_from)
    {
        dpms_from = 0;
        set_dpms();
    }
    for (struct watch *w = watches; w < watches + 2; w++)
    {
        if (!w->from) continue;
        w->from = 0;
        if (!w->idle) arm(w);
    }
}

/* The times of FLAGS start now, as if input had come for them alone. */
static void restart(unsigned flags)
{
    long long now = idle_time();

    if (flags & AWAKE_DISPLAY)
    {
        dpms_from = now;
        set_dpms();
    }
    for (struct watch *w = watches; w < watches + 2; w++)
    {
        if (!(flags & (w == &watches[0] ? AGAIN : AWAKE_SYSTEM))) continue;
        if (w->idle && w == &watches[1]) report(w->back);
        w->idle = 0;
        w->from = now;
        arm(w);
    }
    if (!now) return;
    set_alarm(&input_alarm, XSyncNegativeTransition, now - 1);
    if (idle_time() < now) input_came();
}

static int x_error(Display *d, XErrorEvent *error)
{
    (void)d;
    (void)error;
    gone = 1;
    return 0;
}

static void hold(unsigned flags)
{
    unsigned changed = flags ^ held;
    held = flags;
    if (changed) restart(changed);
}

/* What Wine wrote; ONCE: also what starts afresh, which an old property does not say. */
static void read_awake(int once)
{
    unsigned long count, left, *state = NULL;
    unsigned flags = 0, again = 0;
    Atom type;
    int format;

    holder = None;
    if (!XGetWindowProperty(display, DefaultRootWindow(display), awake, 0, 3, False, XA_CARDINAL, &type, &format,
                            &count, &left, (unsigned char **)&state) && format == 32 && count == 3)
    {
        /* DestroyNotify says when it goes, also when its program is killed. */
        XErrorHandler old;
        XSync(display, False);
        gone = 0;
        old = XSetErrorHandler(x_error);
        XSelectInput(display, state[0], StructureNotifyMask);
        XSync(display, False);
        XSetErrorHandler(old);
        if (!gone)
        {
            holder = state[0];
            flags = state[1] & (AWAKE_SYSTEM | AWAKE_DISPLAY);
            if (once) again = state[2] & (AWAKE_SYSTEM | AWAKE_DISPLAY);
        }
    }
    if (state) XFree(state);
    if ((again | (flags & ~held)) & AWAKE_DISPLAY) display_on();
    again &= ~(flags ^ held);
    hold(flags);
    if (again) restart(again);
}

static void command(char *line)
{
    char *end, *value = strchr(line, ' ');
    long seconds = 0;
    if (value)
    {
        *value++ = 0;
        errno = 0;
        seconds = strtol(value, &end, 10);
        if (errno || end == value || *end || seconds < 0) value = NULL;
        if (seconds > LONGEST) seconds = LONGEST;
    }
    if ((!strcmp(line, "idle") || !strcmp(line, "sleep")) && value)
    {
        /* A new time starts afresh: it is reported again if it is reached. */
        struct watch *w = &watches[line[0] == 's'];
        w->idle = 0;
        w->timeout_ms = seconds * 1000;
        arm(w);
    }
    else if (!strcmp(line, "off"))
    {
        watches[0].idle = 0;
        watches[0].timeout_ms = 0;
        disarm(&watches[0].alarm);
    }
    else if (!strcmp(line, "again")) restart(AGAIN);
    else if (!strcmp(line, "dpms") && value)
    {
        dpms_seconds = seconds;
        set_dpms();
    }
    else fprintf(stderr, "idle-watch: unknown command %s\n", line);
}

int main(void)
{
    int sync_error, major, minor, count, blank, interval, prefer, exposures, i;
    XSyncSystemCounter *counters;
    char input[256];
    size_t used = 0;

    if (!(display = XOpenDisplay(NULL)))
    {
        fprintf(stderr, "idle-watch: cannot open the display\n");
        return 1;
    }
    if (!XSyncQueryExtension(display, &alarm_event, &sync_error) || !XSyncInitialize(display, &major, &minor))
    {
        fprintf(stderr, "idle-watch: the X server has no SYNC extension\n");
        return 1;
    }
    alarm_event += XSyncAlarmNotify;
    counters = XSyncListSystemCounters(display, &count);
    for (i = 0; i < count; i++)
        if (!strcmp(counters[i].name, "IDLETIME")) counter = counters[i].counter;
    if (counters) XSyncFreeSystemCounterList(counters);
    if (!counter)
    {
        fprintf(stderr, "idle-watch: the X server has no IDLETIME counter\n");
        return 1;
    }
    XGetScreenSaver(display, &blank, &interval, &prefer, &exposures);
    XSetScreenSaver(display, 0, interval, prefer, exposures);
    awake = XInternAtom(display, "_YESTERDESK_NT_AWAKE", False);
    XSelectInput(display, DefaultRootWindow(display), PropertyChangeMask);
    XSetSelectionOwner(display, XInternAtom(display, "_YESTERDESK_NT_IDLE_WATCH", False),
                       XCreateSimpleWindow(display, DefaultRootWindow(display), 0, 0, 1, 1, 0, 0, 0), CurrentTime);
    read_awake(0);

    for (;;)
    {
        struct pollfd fds[2] = {{ConnectionNumber(display), POLLIN, 0}, {STDIN_FILENO, POLLIN, 0}};

        /* Replies to the requests above may have brought events with them. */
        while (XPending(display))
        {
            XEvent event;
            XSyncAlarmNotifyEvent *notify = (XSyncAlarmNotifyEvent *)&event;
            XNextEvent(display, &event);
            if (event.type == PropertyNotify && event.xproperty.atom == awake) read_awake(1);
            if (event.type == DestroyNotify && event.xdestroywindow.window == holder) hold(0);
            if (event.type != alarm_event || notify->state == XSyncAlarmDestroyed) continue;
            if (input_alarm != None && notify->alarm == input_alarm) input_came();
            for (i = 0; i < 2; i++)
            {
                struct watch *w = &watches[i];
                if (w->alarm == None || notify->alarm != w->alarm) continue;
                w->idle = !w->idle;
                if (w->idle) report_reached(w);
                else report(w->back);
                arm(w);
            }
        }
        XFlush(display);
        if (poll(fds, 2, -1) < 0)
        {
            if (errno == EINTR) continue;
            perror("idle-watch: poll");
            return 1;
        }
        if (fds[1].revents)
        {
            ssize_t n = read(STDIN_FILENO, input + used, sizeof(input) - 1 - used);
            char *start = input, *end;
            if (n <= 0) return 0;  /* the supervisor is gone */
            used += n;
            input[used] = 0;
            while ((end = strchr(start, '\n')))
            {
                *end = 0;
                command(start);
                start = end + 1;
            }
            used = strlen(start);
            memmove(input, start, used);
            if (used >= sizeof(input) - 1) used = 0;  /* no command is that long */
        }
    }
}
