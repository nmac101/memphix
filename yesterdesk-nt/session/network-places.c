/* Follow what is on the local network, for XP's My Network Places.
 *
 *   network-places PREFIX --wine WINE [--options JSON]
 *
 * The XP and Windows 2000 sessions run it. It follows the computers that announce
 * SMB over mDNS/DNS-SD through Avahi (D-Bus), and keeps those seen until Avahi
 * says they are gone. When they change, once three seconds pass without another
 * change (ten at most), it runs .local/bridge/network-shortcuts --write
 * (session/network-shortcuts.c) with them as JSON lines on its input; that
 * program makes the shortcuts of them with Wine and ends. Only this program
 * stays for the session. At its start and its end (SIGTERM) it has
 * network-shortcuts --remove take the shortcuts away, so that none stay behind
 * from a crash or another network.
 *
 * Names and addresses come from the network and are not trusted:
 * network-shortcuts checks them.
 *
 * --options is session.json's "network_places" object, passed on to
 * network-shortcuts, which checks it; "grace" (seconds a computer that went is
 * kept, 60) is read here too.
 *
 * For tests: --writer COMMAND runs COMMAND instead of network-shortcuts.
 *
 * bridge-wm/build.sh builds it into .local/bridge/network-places.
 */
#include <gio/gio.h>
#include <glib-unix.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define SETTLE_MS 3000        /* changes are collected: each write starts Wine */
#define LONGEST_WAIT_US (10 * G_USEC_PER_SEC)
#define MAX_SERVICES 256
#define AVAHI "org.freedesktop.Avahi"

#define SERVICE_TYPE "_smb._tcp"

/* ---- JSON for network-shortcuts ---------------------------------------------- */

static void json_string(GString *out, const char *text)
{
    char *valid = g_utf8_make_valid(text, -1);

    g_string_append_c(out, '"');
    for (const unsigned char *p = (const unsigned char *)valid; *p; p++) {
        if (*p == '"' || *p == '\\')
            g_string_append_printf(out, "\\%c", *p);
        else if (*p < 0x20 || *p == 0x7f)
            g_string_append_printf(out, "\\u%04x", *p);
        else
            g_string_append_c(out, *p);
    }
    g_string_append_c(out, '"');
    g_free(valid);
}

/* ---- the services seen -------------------------------------------------------- */

typedef struct {
    char *json;      /* the service, as network-shortcuts gets it */
    double deadline; /* < 0: none */
} Service;

static double grace = 60;
static GHashTable *services; /* key: Service */

static double now_s(void)
{
    return g_get_monotonic_time() / (double)G_USEC_PER_SEC;
}

static void free_service(gpointer data)
{
    Service *s = data;
    g_free(s->json);
    g_free(s);
}

/* Whether that changed what is known. */
static gboolean registry_add(const char *key, const char *json)
{
    Service *old = g_hash_table_lookup(services, key), *s;
    gboolean changed;

    if (!old && g_hash_table_size(services) >= MAX_SERVICES)
        return FALSE;
    changed = !old || strcmp(old->json, json);
    s = g_new(Service, 1);
    s->json = g_strdup(json);
    s->deadline = -1;
    g_hash_table_replace(services, g_strdup(key), s);
    return changed;
}

/* Gone, but kept for the grace period in case it comes back at once. */
static void registry_remove(const char *key, double now)
{
    Service *s = g_hash_table_lookup(services, key);
    if (s && (s->deadline < 0 || s->deadline > now + grace))
        s->deadline = now + grace;
}

/* Drop what has been gone long enough; its keys. */
static GPtrArray *registry_expire(double now)
{
    GPtrArray *gone = g_ptr_array_new_with_free_func(g_free);
    GHashTableIter iter;
    gpointer key, value;

    g_hash_table_iter_init(&iter, services);
    while (g_hash_table_iter_next(&iter, &key, &value))
        if (((Service *)value)->deadline >= 0 && ((Service *)value)->deadline <= now)
            g_ptr_array_add(gone, g_strdup(key));
    for (guint i = 0; i < gone->len; i++)
        g_hash_table_remove(services, gone->pdata[i]);
    return gone;
}

static double registry_deadline(void)
{
    GHashTableIter iter;
    gpointer value;
    double first = -1;

    g_hash_table_iter_init(&iter, services);
    while (g_hash_table_iter_next(&iter, NULL, &value)) {
        double until = ((Service *)value)->deadline;
        if (until >= 0 && (first < 0 || until < first))
            first = until;
    }
    return first;
}

/* ---- writing the shortcuts ---------------------------------------------------- */

static char **writer;            /* network-shortcuts and the arguments for it */
static GMainLoop *loop;
static guint write_timer, expiry_timer;
static gint64 changed_since;     /* 0: nothing waits */
static GPid writing;             /* the running write, or 0 */
static gboolean write_again;     /* a change came while it ran */

static void schedule_expiry(void);

/* The last --remove: the session's end signals the whole process group, maybe
 * after it has started, and it is short. */
static void ignore_the_end(gpointer data)
{
    signal(SIGTERM, SIG_IGN);
    signal(SIGHUP, SIG_IGN);
    signal(SIGINT, SIG_IGN);
}

/* Run the writer with MODE ("--remove", "--write") and INPUT; its exit status,
 * or -1 when it did not start. With PID_OUT it is not waited for. */
static int run_writer(const char *mode, const char *input, GPid *pid_out, gboolean last)
{
    GPtrArray *argv = g_ptr_array_new();
    GError *error = NULL;
    GPid pid;
    int in = -1, status;

    for (char **a = writer; *a; a++)
        g_ptr_array_add(argv, *a);
    g_ptr_array_add(argv, (char *)mode);
    g_ptr_array_add(argv, NULL);
    if (!g_spawn_async_with_pipes(NULL, (char **)argv->pdata, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_DO_NOT_REAP_CHILD,
                                  last ? ignore_the_end : NULL, NULL, &pid, input ? &in : NULL, NULL, NULL,
                                  &error)) {
        fprintf(stderr, "network-places: %s\n", error->message);
        g_error_free(error);
        g_ptr_array_free(argv, TRUE);
        return -1;
    }
    g_ptr_array_free(argv, TRUE);
    if (input) {
        gsize length = strlen(input), done = 0;
        while (done < length) {
            ssize_t n = write(in, input + done, length - done);
            if (n < 0 && errno == EINTR)
                continue;
            if (n <= 0)
                break;
            done += n;
        }
        close(in);
    }
    if (pid_out) {
        *pid_out = pid;
        return 0;
    }
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR)
        ;
    g_spawn_close_pid(pid);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}

static gboolean on_write(gpointer data);

static void on_written(GPid pid, gint status, gpointer data)
{
    GError *error = NULL;

    g_spawn_close_pid(pid);
    writing = 0;
    if (!g_spawn_check_wait_status(status, &error)) {
        fprintf(stderr, "network-places: network-shortcuts --write: %s\n", error->message);
        g_error_free(error);
    }
    if (write_again) {
        write_again = FALSE;
        write_timer = g_timeout_add(0, on_write, NULL);
    }
}

static int compare_keys(gconstpointer a, gconstpointer b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

/* The table's keys, as g_hash_table_get_keys_as_ptr_array (GLib 2.76's; Debian 12 has 2.74). */
static GPtrArray *keys_of(GHashTable *table)
{
    GPtrArray *keys = g_ptr_array_sized_new(g_hash_table_size(table));
    GHashTableIter it;
    gpointer key;
    g_hash_table_iter_init(&it, table);
    while (g_hash_table_iter_next(&it, &key, NULL))
        g_ptr_array_add(keys, key);
    return keys;
}

static gboolean on_write(gpointer data)
{
    GPtrArray *keys = keys_of(services);
    GString *input = g_string_new(NULL);

    write_timer = 0;
    changed_since = 0;
    if (writing) {
        write_again = TRUE;
        g_ptr_array_unref(keys);
        g_string_free(input, TRUE);
        return G_SOURCE_REMOVE;
    }
    g_ptr_array_sort(keys, compare_keys);
    for (guint i = 0; i < keys->len; i++) {
        g_string_append(input, ((Service *)g_hash_table_lookup(services, keys->pdata[i]))->json);
        g_string_append_c(input, '\n');
    }
    g_ptr_array_unref(keys);
    if (run_writer("--write", input->str, &writing, FALSE) == 0)
        g_child_watch_add(writing, on_written, NULL);
    else
        writing = 0;
    g_string_free(input, TRUE);
    return G_SOURCE_REMOVE;
}

/* Write the shortcuts once the changes have settled. */
static void changed(void)
{
    gint64 now = g_get_monotonic_time();
    gint64 delay;

    if (!changed_since)
        changed_since = now;
    if (write_timer)
        g_source_remove(write_timer);
    delay = MAX(0, MIN(SETTLE_MS, (changed_since + LONGEST_WAIT_US - now) / 1000));
    write_timer = g_timeout_add(delay, on_write, NULL);
    schedule_expiry();
}

static gboolean on_expire(gpointer data)
{
    GPtrArray *gone = registry_expire(now_s());

    expiry_timer = 0;
    if (gone->len) {
        changed();
    } else {
        schedule_expiry();
    }
    g_ptr_array_unref(gone);
    return G_SOURCE_REMOVE;
}

static void schedule_expiry(void)
{
    double deadline = registry_deadline();

    if (expiry_timer)
        g_source_remove(expiry_timer);
    expiry_timer = 0;
    if (deadline >= 0)
        expiry_timer = g_timeout_add((guint)(MAX(0, deadline - now_s()) * 1000) + 100, on_expire, NULL);
}

/* ---- mDNS, through Avahi's D-Bus API --------------------------------------------- */

static GDBusConnection *bus;
static GHashTable *browsers;  /* object paths */
static GHashTable *resolving; /* keys */

static void avahi_call(const char *path, const char *interface, const char *method, GVariant *arguments,
                       GAsyncReadyCallback done, gpointer data)
{
    char *full = g_strconcat("org.freedesktop.Avahi.", interface, NULL);
    g_dbus_connection_call(bus, AVAHI, path, full, method, arguments, NULL, G_DBUS_CALL_FLAGS_NONE, 10000, NULL,
                           done, data);
    g_free(full);
}

static void on_prepared(GObject *source, GAsyncResult *result, gpointer data)
{
    char *kind_of = data, *path;
    GError *error = NULL;
    GVariant *reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, &error);

    if (!reply) {
        fprintf(stderr, "network-places: no browser for %s %s\n", kind_of, error->message);
        g_error_free(error);
        g_free(kind_of);
        return;
    }
    g_variant_get(reply, "(o)", &path);
    /* Prepared first and started now, so that no signal is missed. */
    g_hash_table_add(browsers, g_strdup(path));
    avahi_call(path, "ServiceBrowser", "Start", NULL, NULL, NULL);
    g_free(path);
    g_variant_unref(reply);
    g_free(kind_of);
}

static void on_avahi(GDBusConnection *connection, const char *name, const char *owner, gpointer data)
{
    /* any interface, IPv4 */
    avahi_call("/", "Server2", "ServiceBrowserPrepare", g_variant_new("(iissu)", -1, 0, SERVICE_TYPE, "", 0),
               on_prepared, g_strdup(SERVICE_TYPE));
}

static void on_avahi_gone(GDBusConnection *connection, const char *name, gpointer data)
{
    GHashTableIter iter;
    gpointer key;
    double now = now_s();

    g_hash_table_remove_all(browsers);
    g_hash_table_remove_all(resolving);
    g_hash_table_iter_init(&iter, services);
    while (g_hash_table_iter_next(&iter, &key, NULL))
        registry_remove(key, now);
    schedule_expiry();
}

typedef struct {
    char *key, *kind_of;
} Resolving;

static void on_resolved(GObject *source, GAsyncResult *result, gpointer data)
{
    Resolving *r = data;
    GError *error = NULL;
    GVariant *reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, &error);
    const char *name, *host, *ip;
    GString *json;

    if (!g_hash_table_remove(resolving, r->key)) { /* removed meanwhile */
        if (reply)
            g_variant_unref(reply);
        g_clear_error(&error);
        goto done;
    }
    if (!reply) {
        fprintf(stderr, "network-places: not resolved: %s %s\n", r->kind_of, error->message);
        g_error_free(error);
        goto done;
    }
    g_variant_get(reply, "(ii&s&s&s&si&sqaayu)", NULL, NULL, &name, NULL, NULL, &host, NULL, &ip, NULL, NULL, NULL);
    json = g_string_new("{\"name\": ");
    json_string(json, name);
    g_string_append(json, ", \"host\": ");
    json_string(json, host);
    g_string_append(json, ", \"ip\": ");
    json_string(json, ip);
    g_string_append_c(json, '}');
    /* An address that cannot be a local device's is left to network-shortcuts to refuse. */
    if (registry_add(r->key, json->str))
        changed();
    else
        schedule_expiry(); /* back within the grace period */
    g_string_free(json, TRUE);
    g_variant_unref(reply);
done:
    g_free(r->key);
    g_free(r->kind_of);
    g_free(r);
}

static void on_browser(GDBusConnection *connection, const char *sender, const char *path, const char *interface,
                       const char *signal_name, GVariant *parameters, gpointer data)
{
    gint32 index, protocol;
    const char *name, *kind_of, *domain;
    guint32 flags;
    char *key;
    Resolving *r;

    if (!g_hash_table_contains(browsers, path) || (strcmp(signal_name, "ItemNew") && strcmp(signal_name, "ItemRemove")) ||
        !g_variant_is_of_type(parameters, G_VARIANT_TYPE("(iisssu)")))
        return;
    g_variant_get(parameters, "(ii&s&s&su)", &index, &protocol, &name, &kind_of, &domain, &flags);
    key = g_strdup_printf("%d\t%d\t%s\t%s\t%s", index, protocol, name, kind_of, domain);
    if (!strcmp(signal_name, "ItemRemove")) {
        g_hash_table_remove(resolving, key);
        registry_remove(key, now_s());
        schedule_expiry();
        g_free(key);
        return;
    }
    if ((flags & (8 | 16)) || g_hash_table_size(resolving) >= MAX_SERVICES) { /* LOCAL, OUR_OWN: this machine */
        g_free(key);
        return;
    }
    g_hash_table_add(resolving, g_strdup(key));
    r = g_new(Resolving, 1);
    r->key = key;
    r->kind_of = g_strdup(kind_of);
    avahi_call("/", "Server", "ResolveService", g_variant_new("(iisssiu)", index, protocol, name, kind_of, domain, 0, 0),
               on_resolved, r);
}

static void start_avahi(void)
{
    GError *error = NULL;

    browsers = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    resolving = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    bus = g_bus_get_sync(G_BUS_TYPE_SYSTEM, NULL, &error);
    if (!bus) {
        fprintf(stderr, "network-places: no system bus, so no mDNS: %s\n", error->message);
        g_error_free(error);
        return;
    }
    g_dbus_connection_signal_subscribe(bus, AVAHI, "org.freedesktop.Avahi.ServiceBrowser", NULL, NULL, NULL,
                                       G_DBUS_SIGNAL_FLAGS_NONE, on_browser, NULL, NULL);
    g_bus_watch_name_on_connection(bus, AVAHI, G_BUS_NAME_WATCHER_FLAGS_NONE, on_avahi, on_avahi_gone, NULL, NULL);
}

/* ---- the program ----------------------------------------------------------------- */

static gboolean on_signal(gpointer data)
{
    g_main_loop_quit(loop);
    return G_SOURCE_CONTINUE;
}

int main(int argc, char **argv)
{
    char *wine = NULL, *options_text = NULL, *writer_text = NULL;
    GOptionEntry entries[] = {
        {"wine", 0, 0, G_OPTION_ARG_FILENAME, &wine, "the Wine to write the shortcuts with", "WINE"},
        {"options", 0, 0, G_OPTION_ARG_STRING, &options_text, "session.json's \"network_places\" object", "JSON"},
        {"writer", 0, G_OPTION_FLAG_HIDDEN, G_OPTION_ARG_STRING, &writer_text, NULL, NULL},
        {NULL}};
    GOptionContext *context = g_option_context_new("PREFIX");
    GError *error = NULL;
    GPtrArray *command = g_ptr_array_new();
    char *iexplore;
    int status;

    g_option_context_add_main_entries(context, entries, NULL);
    if (!g_option_context_parse(context, &argc, &argv, &error)) {
        fprintf(stderr, "network-places: %s\n", error->message);
        return 2;
    }
    if (argc != 2 || !wine) {
        fprintf(stderr, "usage: network-places PREFIX --wine WINE [--options JSON]\n");
        return 2;
    }
    setvbuf(stderr, NULL, _IOLBF, 0);
    if (writer_text) {
        char **words;
        if (!g_shell_parse_argv(writer_text, NULL, &words, &error)) {
            fprintf(stderr, "network-places: --writer: %s\n", error->message);
            return 2;
        }
        for (char **w = words; *w; w++)
            g_ptr_array_add(command, *w);
        g_free(words);
    } else {
        /* network-shortcuts, from .local/bridge where this program is. */
        char *self = g_file_read_link("/proc/self/exe", NULL), *bridge = g_path_get_dirname(self ? self : ".");
        g_ptr_array_add(command, g_build_filename(bridge, "network-shortcuts", NULL));
        g_free(bridge);
        g_free(self);
    }
    g_ptr_array_add(command, g_strdup(argv[1]));
    g_ptr_array_add(command, g_strdup("--wine"));
    g_ptr_array_add(command, g_strdup(wine));
    if (options_text) {
        static const char pattern[] = "\"grace\"\\s*:\\s*([0-9]+(\\.[0-9]*)?)";
        GRegex *regex = g_regex_new(pattern, 0, 0, NULL);
        GMatchInfo *match;
        g_ptr_array_add(command, g_strdup("--options"));
        g_ptr_array_add(command, g_strdup(options_text));
        if (g_regex_match(regex, options_text, 0, &match)) {
            char *value = g_match_info_fetch(match, 1);
            grace = g_ascii_strtod(value, NULL);
            g_free(value);
        }
        g_match_info_free(match);
        g_regex_unref(regex);
    }
    g_ptr_array_add(command, NULL);
    writer = (char **)g_ptr_array_free(command, FALSE);
    signal(SIGPIPE, SIG_IGN);

    /* None stays from a crash or another network; this also checks the prefix and the options. */
    status = run_writer("--remove", NULL, NULL, FALSE);
    if (status)
        return status < 0 ? 1 : status;
    iexplore = g_build_filename(argv[1], "drive_c/xp/bin/iexplore.exe", NULL);
    if (!g_file_test(iexplore, G_FILE_TEST_IS_REGULAR)) {
        /* the Windows 2000 shell's: network-shortcuts places what it needs */
        g_free(iexplore);
        iexplore = g_build_filename(argv[1], "win2k-shell.json", NULL);
    }
    if (!g_file_test(iexplore, G_FILE_TEST_IS_REGULAR)) {
        fprintf(stderr, "XP Explorer's additions are missing (w4w extras)\n");
        return 1;
    }
    g_free(iexplore);

    services = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, free_service);
    loop = g_main_loop_new(NULL, FALSE);
    g_unix_signal_add(SIGTERM, on_signal, NULL);
    g_unix_signal_add(SIGINT, on_signal, NULL);
    g_unix_signal_add(SIGHUP, on_signal, NULL);
    start_avahi();
    g_main_loop_run(loop);
    if (writing) {
        int ignored;
        kill(writing, SIGTERM);
        waitpid(writing, &ignored, 0);
    }
    run_writer("--remove", NULL, NULL, TRUE);
    return 0;
}
