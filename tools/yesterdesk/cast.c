/* SPDX-License-Identifier: GPL-2.0-or-later */
/* "yesterdesk-cast WINDOW POINTER": the picture of an X11 window, or with 0 of the whole
   screen, as a video source of PipeWire; POINTER is 1 with the mouse pointer in it.
   The screen sharing of YesterDesk starts it (tools/host_cast_linux.h). It writes
   "NODE WIDTH HEIGHT" when the source is there, and ends with its window or its input.
   shortcut: screens of 32 bits a pixel only, others when somebody has one. */
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/XShm.h>
#include <X11/extensions/Xcomposite.h>
#include <X11/extensions/Xdamage.h>
#include <X11/extensions/Xfixes.h>
#include <pipewire/pipewire.h>
#include <pipewire/extensions/metadata.h>
#include <spa/param/video/format-utils.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <unistd.h>

enum { FRAMES = 30 };
static struct pw_main_loop *loop;
static struct pw_core *core;
static struct pw_registry *registry;
static struct pw_stream *stream;
static Display *display;
static Window root, window;
static Drawable from;              /* the window's own pixels, whatever is over it; or the root */
static XImage *image;
static XShmSegmentInfo segment;
static int width, height, pointer, damage_event, told, manager, seen_x = -1, seen_y = -1;
static unsigned quiet;             /* ticks since the last picture */
static int fresh = 1, agreed;      /* something to show; a program takes pictures of this size */

static int ignore(Display *d, XErrorEvent *e) { (void)d; (void)e; return 0; }
static void end(const char *why)
{
    if (why) fprintf(stderr, "yesterdesk-cast: %s\n", why);
    exit(why != NULL);
}
static void drop_image(void)
{
    if (!image) return;
    XShmDetach(display, &segment);
    XDestroyImage(image);
    shmdt(segment.shmaddr);
    image = NULL;
}
/* The window as it is now; its picture needs a new place after each change of size. */
static void measure(void)
{
    XWindowAttributes now;
    if (!XGetWindowAttributes(display, window, &now)) end(NULL);
    if (window != root)
    {
        if (from) XFreePixmap(display, from);
        from = now.map_state == IsViewable ? XCompositeNameWindowPixmap(display, window) : None;
    }
    else from = root;
    if (image && now.width == width && now.height == height) return;
    drop_image();
    width = now.width; height = now.height;
    image = XShmCreateImage(display, now.visual, (unsigned)now.depth, ZPixmap, NULL, &segment, (unsigned)width, (unsigned)height);
    if (!image || image->bits_per_pixel != 32) end("this screen has not 32 bits a pixel");
    segment.shmid = shmget(IPC_PRIVATE, (size_t)image->bytes_per_line * (size_t)height, IPC_CREAT | 0600);
    if (segment.shmid < 0) end("no shared memory");
    segment.shmaddr = image->data = shmat(segment.shmid, NULL, 0);
    segment.readOnly = False;
    XShmAttach(display, &segment);
    XSync(display, False);
    shmctl(segment.shmid, IPC_RMID, NULL); /* it goes with the last of the two */
}
static const struct spa_pod *format(struct spa_pod_builder *b)
{
    return spa_pod_builder_add_object(b, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat,
        SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video), SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw),
        SPA_FORMAT_VIDEO_format, SPA_POD_Id(SPA_VIDEO_FORMAT_BGRx),
        SPA_FORMAT_VIDEO_size, SPA_POD_Rectangle(&SPA_RECTANGLE((uint32_t)width, (uint32_t)height)),
        SPA_FORMAT_VIDEO_framerate, SPA_POD_Fraction(&SPA_FRACTION(0, 1)), /* only when something changed */
        SPA_FORMAT_VIDEO_maxFramerate, SPA_POD_CHOICE_RANGE_Fraction(&SPA_FRACTION(FRAMES, 1), &SPA_FRACTION(1, 1), &SPA_FRACTION(FRAMES, 1)));
}
static void draw_pointer(unsigned char *out, int stride)
{
    Window child;
    int at_x = 0, at_y = 0;
    XFixesCursorImage *shape = XFixesGetCursorImage(display);
    if (!shape) return;
    if (XTranslateCoordinates(display, root, window, shape->x - shape->xhot, shape->y - shape->yhot, &at_x, &at_y, &child))
        for (int y = 0; y < shape->height; ++y)
            for (int x = 0; x < shape->width; ++x)
            {
                if (at_x + x < 0 || at_y + y < 0 || at_x + x >= width || at_y + y >= height) continue;
                const unsigned long p = shape->pixels[y * shape->width + x]; /* colours already times alpha */
                const unsigned clear = 255 - (p >> 24 & 255);
                unsigned char *to = out + (at_y + y) * stride + (at_x + x) * 4;
                for (int i = 0; i < 3; ++i) to[i] = (unsigned char)((p >> i * 8 & 255) + to[i] * clear / 255);
            }
    XFree(shape);
}
static void process(void *data)
{
    (void)data;
    struct pw_buffer *b = pw_stream_dequeue_buffer(stream);
    if (!b) return;
    struct spa_data *to = b->buffer->datas;
    const int stride = width * 4;
    to->chunk->offset = 0; to->chunk->stride = stride; to->chunk->size = 0;
    to->chunk->flags = SPA_CHUNK_FLAG_CORRUPTED;
    if (agreed && from && to->data && to->maxsize >= (uint32_t)(stride * height) && XShmGetImage(display, from, image, 0, 0, AllPlanes))
    {
        /* The fourth byte is unused, but some programs take it for opacity. */
        for (int y = 0; y < height; ++y)
        {
            const uint32_t *in = (const uint32_t *)(image->data + y * image->bytes_per_line);
            uint32_t *out = (uint32_t *)((char *)to->data + y * stride);
            for (int x = 0; x < width; ++x) out[x] = in[x] | 0xff000000u;
        }
        if (pointer) draw_pointer(to->data, stride);
        to->chunk->size = (uint32_t)(stride * height);
        to->chunk->flags = 0;
        fresh = 0; quiet = 0;
    }
    pw_stream_queue_buffer(stream, b);
}
static void tick(void *data, uint64_t times)
{
    (void)data; (void)times;
    int resized = 0;
    while (XPending(display))
    {
        XEvent e;
        XNextEvent(display, &e);
        if (e.type == DestroyNotify && e.xdestroywindow.window == window) end(NULL);
        if (e.type == ConfigureNotify || e.type == MapNotify || e.type == UnmapNotify) resized = 1;
        if (e.type == damage_event + XDamageNotify) { XDamageSubtract(display, ((XDamageNotifyEvent *)&e)->damage, None, None); fresh = 1; }
    }
    if (resized)
    {
        const int w = width, h = height;
        measure();
        fresh = 1;
        if (w != width || h != height)
        {
            uint8_t space[1024];
            struct spa_pod_builder b = SPA_POD_BUILDER_INIT(space, sizeof space);
            const struct spa_pod *params[] = {format(&b)};
            agreed = 0;
            pw_stream_update_params(stream, params, 1);
        }
    }
    if (pw_stream_get_state(stream, NULL) != PW_STREAM_STATE_STREAMING || !agreed) return;
    if (pointer)
    {
        Window a, c; int x, y, i; unsigned mask;
        XQueryPointer(display, root, &a, &c, &x, &y, &i, &i, &mask);
        if (x != seen_x || y != seen_y) seen_x = x, seen_y = y, fresh = 1;
    }
    if (fresh || ++quiet >= FRAMES) pw_stream_trigger_process(stream); /* a still picture once a second */
}
static void parameter(void *data, uint32_t id, const struct spa_pod *param)
{
    (void)data;
    struct spa_video_info_raw info = {0};
    if (id != SPA_PARAM_Format || !param || spa_format_video_raw_parse(param, &info) < 0) return;
    if ((int)info.size.width != width || (int)info.size.height != height) return; /* it was resized meanwhile */
    uint8_t space[1024];
    struct spa_pod_builder b = SPA_POD_BUILDER_INIT(space, sizeof space);
    const struct spa_pod *params[] = {spa_pod_builder_add_object(&b, SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers,
        SPA_PARAM_BUFFERS_buffers, SPA_POD_CHOICE_RANGE_Int(3, 2, 8), SPA_PARAM_BUFFERS_blocks, SPA_POD_Int(1),
        SPA_PARAM_BUFFERS_size, SPA_POD_Int(width * 4 * height), SPA_PARAM_BUFFERS_stride, SPA_POD_Int(width * 4),
        SPA_PARAM_BUFFERS_dataType, SPA_POD_CHOICE_FLAGS_Int((1 << SPA_DATA_MemPtr) | (1 << SPA_DATA_MemFd)))};
    pw_stream_update_params(stream, params, 1);
    agreed = fresh = 1;
}
static void state(void *data, enum pw_stream_state old, enum pw_stream_state now, const char *error)
{
    (void)data; (void)old;
    if (now == PW_STREAM_STATE_ERROR || now == PW_STREAM_STATE_UNCONNECTED) end(error ? error : "PipeWire ended");
    if (now == PW_STREAM_STATE_STREAMING) fresh = 1;
    if (now == PW_STREAM_STATE_PAUSED && !told)
    {
        told = 1;
        printf("%u %d %d\n", pw_stream_get_node_id(stream), width, height);
        fflush(stdout);
    }
}
static const struct pw_stream_events events = {PW_VERSION_STREAM_EVENTS, .state_changed = state, .param_changed = parameter, .process = process};

/* A program that wants this source is joined to it by the session manager of
   PipeWire. Where PulseAudio has the sound there is none, and it would take the
   sound card: then this joins the two itself. */
struct taker { struct pw_proxy *node; struct spa_hook events; struct pw_proxy *link; uint32_t id; struct taker *next; };
static struct taker *takers;
static void taker_info(void *data, const struct pw_node_info *info)
{
    struct taker *t = data;
    if (manager || t->link || !info->n_input_ports || !info->props) return;
    /* Two ways to name a source: its id, as the portal gives it, or its serial number. */
    const char *wants_id = spa_dict_lookup(info->props, PW_KEY_NODE_TARGET), *wants = spa_dict_lookup(info->props, PW_KEY_TARGET_OBJECT);
    const char *serial = pw_properties_get(pw_stream_get_properties(stream), PW_KEY_OBJECT_SERIAL);
    char id[16];
    snprintf(id, sizeof id, "%u", pw_stream_get_node_id(stream));
    if (!(wants_id ? !strcmp(wants_id, id) : wants && serial && !strcmp(wants, serial))) return;
    char in[16];
    snprintf(in, sizeof in, "%u", t->id);
    struct pw_properties *made = pw_properties_new(PW_KEY_LINK_OUTPUT_NODE, id, PW_KEY_LINK_INPUT_NODE, in, NULL);
    t->link = pw_core_create_object(core, "link-factory", PW_TYPE_INTERFACE_Link, PW_VERSION_LINK, &made->dict, 0);
    pw_properties_free(made);
}
static const struct pw_node_events node_events = {PW_VERSION_NODE_EVENTS, .info = taker_info};
static void appeared(void *data, uint32_t id, uint32_t permissions, const char *type, uint32_t version, const struct spa_dict *props)
{
    (void)data; (void)permissions; (void)version;
    const char *value;
    if (!props) return;
    if (!strcmp(type, PW_TYPE_INTERFACE_Metadata) && (value = spa_dict_lookup(props, PW_KEY_METADATA_NAME)) && !strcmp(value, "default")) manager = 1;
    if (strcmp(type, PW_TYPE_INTERFACE_Node) || !(value = spa_dict_lookup(props, PW_KEY_MEDIA_CLASS)) || strcmp(value, "Stream/Input/Video")) return;
    struct taker *t = calloc(1, sizeof *t);
    if (!t || !(t->node = pw_registry_bind(registry, id, type, PW_VERSION_NODE, 0))) { free(t); return; }
    t->id = id; t->next = takers; takers = t;
    pw_node_add_listener((struct pw_node *)t->node, &t->events, &node_events, t);
}
static void gone(void *data, uint32_t id)
{
    (void)data;
    for (struct taker **at = &takers; *at; at = &(*at)->next)
        if ((*at)->id == id)
        {
            struct taker *t = *at;
            *at = t->next;
            spa_hook_remove(&t->events);
            pw_proxy_destroy(t->node);
            if (t->link) pw_proxy_destroy(t->link);
            free(t);
            return;
        }
}
static const struct pw_registry_events registry_events = {PW_VERSION_REGISTRY_EVENTS, .global = appeared, .global_remove = gone};

static void input(void *data, int fd, uint32_t mask)
{
    (void)data;
    char byte;
    if (mask & (SPA_IO_HUP | SPA_IO_ERR) || read(fd, &byte, 1) <= 0) end(NULL);
}
int main(int argc, char **argv)
{
    int error, xfixes;
    if (argc != 3) return 2;
    if (!(display = XOpenDisplay(NULL))) end("no display");
    if (!XShmQueryExtension(display) || !XDamageQueryExtension(display, &damage_event, &error) ||
        !XFixesQueryExtension(display, &xfixes, &error) || !XCompositeQueryExtension(display, &error, &error)) end("the X server lacks an extension");
    XSetErrorHandler(ignore); /* a window can go at any time */
    root = DefaultRootWindow(display);
    window = strtoul(argv[1], NULL, 0);
    if (!window) window = root;
    pointer = atoi(argv[2]);
    XSelectInput(display, window, StructureNotifyMask);
    if (window != root) XCompositeRedirectWindow(display, window, CompositeRedirectAutomatic);
    XDamageCreate(display, window, XDamageReportNonEmpty);
    measure();

    pw_init(&argc, &argv);
    loop = pw_main_loop_new(NULL);
    struct pw_loop *l = pw_main_loop_get_loop(loop);
    struct pw_context *context = pw_context_new(l, NULL, 0);
    if (!context || !(core = pw_context_connect(context, NULL, 0))) end("PipeWire is not running");
    static struct spa_hook registry_hook, stream_hook;
    registry = pw_core_get_registry(core, PW_VERSION_REGISTRY, 0);
    stream = pw_stream_new(core, "yesterdesk-screen", pw_properties_new(PW_KEY_MEDIA_CLASS, "Video/Source", PW_KEY_NODE_DESCRIPTION, "Screen", NULL));
    pw_stream_add_listener(stream, &stream_hook, &events, NULL);
    pw_registry_add_listener(registry, &registry_hook, &registry_events, NULL);
    uint8_t space[1024];
    struct spa_pod_builder b = SPA_POD_BUILDER_INIT(space, sizeof space);
    const struct spa_pod *params[] = {format(&b)};
    if (pw_stream_connect(stream, PW_DIRECTION_OUTPUT, PW_ID_ANY, PW_STREAM_FLAG_DRIVER | PW_STREAM_FLAG_MAP_BUFFERS, params, 1) < 0) end("PipeWire refused the source");
    pw_loop_add_io(l, 0, SPA_IO_IN | SPA_IO_HUP | SPA_IO_ERR, false, input, NULL);
    struct timespec every = {0, 1000000000 / FRAMES};
    pw_loop_update_timer(l, pw_loop_add_timer(l, tick, NULL), &every, &every, false);
    pw_main_loop_run(loop);
    return 0;
}
