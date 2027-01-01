/* SPDX-License-Identifier: GPL-2.0-or-later */
/* FD NODE FOLDER: takes the pictures of a shared screen as programs for calls do,
   and writes each as FOLDER/N.ppm (tools/test_screen_sharing_host.py). */
#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>
#include <stdio.h>
#include <stdlib.h>
static struct pw_main_loop *loop;
static struct pw_stream *stream;
static struct spa_video_info_raw info;
static const char *folder;
static void parameter(void *data, uint32_t id, const struct spa_pod *param)
{
    (void)data;
    if (id == SPA_PARAM_Format && param) spa_format_video_raw_parse(param, &info);
}
static void process(void *data)
{
    static int number;
    (void)data;
    struct pw_buffer *b = pw_stream_dequeue_buffer(stream);
    if (!b) return;
    const struct spa_data *d = b->buffer->datas;
    const uint32_t w = info.size.width, h = info.size.height;
    if (d->data && !(d->chunk->flags & SPA_CHUNK_FLAG_CORRUPTED) && d->chunk->size == w * h * 4)
    {
        char part[512], whole[512];
        snprintf(part, sizeof part, "%s/part", folder);
        snprintf(whole, sizeof whole, "%s/%d.ppm", folder, number++);
        FILE *f = fopen(part, "wb");
        if (!f) exit(1);
        fprintf(f, "P6 %u %u 255\n", w, h);
        for (uint32_t i = 0; i < w * h; ++i)
        {
            const unsigned char *p = (const unsigned char *)d->data + i * 4;
            const unsigned char rgb[3] = {p[2], p[1], p[0]};
            fwrite(rgb, 1, 3, f);
        }
        fclose(f);
        rename(part, whole);
    }
    pw_stream_queue_buffer(stream, b);
}
static const struct pw_stream_events events = {PW_VERSION_STREAM_EVENTS, .param_changed = parameter, .process = process};
int main(int count, char **words)
{
    if (count != 4) return 2;
    folder = words[3];
    pw_init(NULL, NULL);
    loop = pw_main_loop_new(NULL);
    struct pw_context *context = pw_context_new(pw_main_loop_get_loop(loop), NULL, 0);
    struct pw_core *core = pw_context_connect_fd(context, atoi(words[1]), NULL, 0);
    if (!core) return 1;
    struct spa_hook hook;
    stream = pw_stream_new(core, "test", pw_properties_new(PW_KEY_MEDIA_TYPE, "Video", PW_KEY_MEDIA_CATEGORY, "Capture", PW_KEY_MEDIA_ROLE, "Screen", NULL));
    pw_stream_add_listener(stream, &hook, &events, NULL);
    uint8_t space[512];
    struct spa_pod_builder b = SPA_POD_BUILDER_INIT(space, sizeof space);
    const struct spa_pod *params[] = {spa_pod_builder_add_object(&b, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat,
        SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video), SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw),
        SPA_FORMAT_VIDEO_format, SPA_POD_Id(SPA_VIDEO_FORMAT_BGRx))};
    if (pw_stream_connect(stream, PW_DIRECTION_INPUT, (uint32_t)atoi(words[2]), PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS | PW_STREAM_FLAG_DONT_RECONNECT, params, 1) < 0) return 1;
    return pw_main_loop_run(loop);
}
