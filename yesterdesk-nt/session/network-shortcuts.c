/* Show what is on the local network in XP's My Network Places.
 *
 *   network-shortcuts PREFIX [--wine WINE] [--options JSON] --write | --remove
 *
 * .local/bridge/network-places (session/network-places.c) runs it: that program
 * stays for the session, follows the computers that announce SMB through Avahi,
 * and on a change runs this one with --write and the computers on its input, one
 * JSON object a line:
 *
 *   {"name", "host", "ip"}
 *
 * It keeps one shortcut per computer in the user's Network Shortcuts folder; it
 * opens as \\HOST in XP's folder window. The computers are also listed in
 * C:\xp\network-places\computers.txt, where the network provider
 * (xp-explorer/helpers/linuxnp.c) takes the workgroup's computers from.
 *
 * Names and addresses come from the network and are not trusted: only private and
 * link-local addresses count, and file names and host names are cleaned. The
 * rules are those of the Python version it replaces (Python's unicodedata and
 * ipaddress), so that the same announcements give the same shortcuts.
 *
 * Only shortcuts that this program made are changed or removed; their list is
 * kept in C:\xp\network-places\state.json. --remove takes them all out; the
 * watch runs it at its start and its end, so none stay behind from a crash or
 * another network.
 *
 * For tests: --check reads calls of its functions as JSON lines on its input
 * ({"f": NAME, "a": [ARGUMENTS], "lang": LANGUAGE}) and answers each with a JSON
 * line; YESTERDESK_NT_BRIDGE stands for .local/bridge.
 *
 * bridge-wm/build.sh builds it into .local/bridge/network-shortcuts. */
#define _GNU_SOURCE
#include "w4w.h"

#include <errno.h>
#include <gio/gio.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* The XP shell's, or the Windows 2000 shell's (its prefix's marker tells,
 * main). */
static const char *STATE = "drive_c/xp/network-places";
static bool WIN2K;
#define SHELL32 "C:\\windows\\system32\\shell32.dll"
/* A copy of linux-links.exe under the name whose shell32 is XP's
 * (w4w extras): only XP's makes a shortcut to \\HOST that opens.
 * Windows 2000's prefix has its own shell32 for every program. */
#define WRITER "network-links.exe"
#define MAX_COMPUTERS 200

#define ICON_COMPUTER 15   /* in XP's shell32.dll */

/* Text as code points ---------------------------------------------------------- */

/* TEXT's code points; lone surrogates (from JSON's \uD800) come through as such. */
static GArray *code_points(const char *text)
{
    GArray *out = g_array_new(FALSE, FALSE, sizeof(gunichar));
    for (const char *p = text; *p;) {
        gunichar c = g_utf8_get_char_validated(p, -1);
        if (c == (gunichar)-1 || c == (gunichar)-2) {
            /* Three bytes of a surrogate, or a byte that is no UTF-8 at all. */
            const unsigned char *u = (const unsigned char *)p;
            if (u[0] == 0xc0 && u[1] == 0x80) {
                /* U+0000 from JSON (w4w.c's json_parse) */
                c = 0;
                p += 2;
            } else if (u[0] == 0xed && (u[1] & 0xe0) == 0xa0 && (u[2] & 0xc0) == 0x80) {
                c = ((u[0] & 0x0f) << 12) | ((u[1] & 0x3f) << 6) | (u[2] & 0x3f);
                p += 3;
            } else {
                c = 0xdc00 + u[0];
                p++;
            }
        } else
            p = g_utf8_next_char(p);
        g_array_append_val(out, c);
    }
    return out;
}

static bool is_surrogate(gunichar c)
{
    return c >= 0xd800 && c < 0xe000;
}

/* Python's str.isspace. */
static bool py_space(gunichar c)
{
    if ((c >= 0x09 && c <= 0x0d) || (c >= 0x1c && c <= 0x20) || c == 0x85)
        return true;
    GUnicodeType t = g_unichar_type(c);
    return t == G_UNICODE_SPACE_SEPARATOR || t == G_UNICODE_LINE_SEPARATOR || t == G_UNICODE_PARAGRAPH_SEPARATOR;
}

/* unicodedata.category(c)[0] == 'C' (control, format, surrogate, private use, unassigned). */
static bool category_c(gunichar c)
{
    if (is_surrogate(c))
        return true;
    GUnicodeType t = g_unichar_type(c);
    return t == G_UNICODE_CONTROL || t == G_UNICODE_FORMAT || t == G_UNICODE_SURROGATE ||
           t == G_UNICODE_PRIVATE_USE || t == G_UNICODE_UNASSIGNED;
}

static bool category_z(gunichar c)
{
    GUnicodeType t = g_unichar_type(c);
    return t == G_UNICODE_SPACE_SEPARATOR || t == G_UNICODE_LINE_SEPARATOR || t == G_UNICODE_PARAGRAPH_SEPARATOR;
}

static char *from_points(const gunichar *points, size_t count)
{
    GString *out = g_string_new(NULL);
    for (size_t i = 0; i < count; i++) {
        if (points[i])
            g_string_append_unichar(out, points[i]);
        else
            g_string_append(out, "\xc0\x80");
    }
    return g_string_free(out, FALSE);
}

/* TEXT in NFC, a lone surrogate or U+0000 kept where it is (Python's unicodedata.normalize). */
static GArray *nfc(GArray *points)
{
    GArray *out = g_array_new(FALSE, FALSE, sizeof(gunichar));
    size_t start = 0;
    for (size_t i = 0; i <= points->len; i++) {
        bool end = i == points->len;
        gunichar c = end ? 0 : g_array_index(points, gunichar, i);
        /* Normalized in runs without lone surrogates and U+0000, which
         * g_utf8_normalize takes as the end of the text. */
        if (!end && !is_surrogate(c) && c)
            continue;
        if (i > start) {
            char *run = from_points(&g_array_index(points, gunichar, start), i - start);
            char *normal = g_utf8_normalize(run, -1, G_NORMALIZE_NFC);
            GArray *again = code_points(normal ? normal : run);
            g_array_append_vals(out, again->data, again->len);
            g_array_free(again, TRUE);
            g_free(normal);
            g_free(run);
        }
        if (!end)
            g_array_append_val(out, c);
        start = i + 1;
    }
    return out;
}

static char *casefold(const char *text)
{
    return g_utf8_casefold(text, -1);
}

static int compare_folded(const char *a, const char *b)
{
    char *x = casefold(a), *y = casefold(b);
    int result = strcmp(x, y);
    g_free(x);
    g_free(y);
    return result;
}

/* What was announced, and what to show of it ------------------------------------ */

/* An announced name as part of a file name, or "" when nothing is left. */
static char *clean_limit(const char *text, size_t limit)
{
    GArray *raw = code_points(text), *points = nfc(raw);
    g_array_free(raw, TRUE);
    /* Control, format (bidirectional overrides) and unassigned characters, and
     * the line and paragraph separators. Then the spaces of runs as one. */
    GArray *kept = g_array_new(FALSE, FALSE, sizeof(gunichar));
    for (guint i = 0; i < points->len; i++) {
        gunichar c = g_array_index(points, gunichar, i);
        if (py_space(c) || (c < 0x80 && strchr("\\/:*?\"<>|", (int)c) && c))
            c = ' ';
        else if (category_c(c))
            continue;
        if (c == ' ' && (!kept->len || g_array_index(kept, gunichar, kept->len - 1) == ' '))
            continue;
        g_array_append_val(kept, c);
    }
    g_array_free(points, TRUE);
    if (kept->len && g_array_index(kept, gunichar, kept->len - 1) == ' ')
        g_array_set_size(kept, kept->len - 1);
    size_t length = MIN(kept->len, limit), start = 0;
    while (start < length && (g_array_index(kept, gunichar, start) == ' ' || g_array_index(kept, gunichar, start) == '.'))
        start++;
    while (length > start &&
           (g_array_index(kept, gunichar, length - 1) == ' ' || g_array_index(kept, gunichar, length - 1) == '.'))
        length--;
    char *result = from_points(&g_array_index(kept, gunichar, start), length - start);
    g_array_free(kept, TRUE);
    /* Names that Windows keeps for devices, also with an extension. */
    GArray *check = code_points(result);
    size_t stem = 0;
    while (stem < check->len && g_array_index(check, gunichar, stem) != '.')
        stem++;
    bool reserved = false;
    if (stem == 3 || stem == 4) {
        char lower[4];
        for (int i = 0; i < 3; i++) {
            gunichar c = g_array_index(check, gunichar, i);
            lower[i] = c < 0x80 ? g_ascii_tolower((char)c) : 0;
        }
        if (stem == 3)
            reserved = !strncmp(lower, "con", 3) || !strncmp(lower, "prn", 3) || !strncmp(lower, "aux", 3) ||
                       !strncmp(lower, "nul", 3);
        else
            reserved = (!strncmp(lower, "com", 3) || !strncmp(lower, "lpt", 3)) &&
                       g_unichar_isdigit(g_array_index(check, gunichar, 3)) &&
                       g_unichar_type(g_array_index(check, gunichar, 3)) == G_UNICODE_DECIMAL_NUMBER;
    }
    g_array_free(check, TRUE);
    if (reserved) {
        char *prefixed = g_strconcat("_", result, NULL);
        g_free(result);
        result = prefixed;
    }
    return result;
}

static char *clean(const char *text)
{
    return clean_limit(text, 60);
}

/* TEXT as an IPv4 address of a device on a local network (private or
 * link-local, as Python's ipaddress), or NULL. */
static char *address(const char *text)
{
    guint32 octets[4];
    const char *p = text;
    for (int i = 0; i < 4; i++) {
        size_t n = 0;
        while (g_ascii_isdigit(p[n]))
            n++;
        if (!n || n > 3 || (n > 1 && p[0] == '0'))
            return NULL;
        octets[i] = (guint32)atoi(p);
        if (octets[i] > 255)
            return NULL;
        p += n;
        if (i < 3 && *p++ != '.')
            return NULL;
    }
    if (*p)
        return NULL;
    guint32 ip = octets[0] << 24 | octets[1] << 16 | octets[2] << 8 | octets[3];
    static const struct { guint32 network; int bits; } private[] = {
        { 0x00000000, 8 }, { 0x0a000000, 8 }, { 0x7f000000, 8 }, { 0xa9fe0000, 16 }, { 0xac100000, 12 },
        { 0xc0000000, 24 }, { 0xc00000aa, 31 }, { 0xc0000200, 24 }, { 0xc0a80000, 16 }, { 0xc6120000, 15 },
        { 0xc6336400, 24 }, { 0xcb007100, 24 }, { 0xf0000000, 4 }, { 0xffffffff, 32 },
    };
    bool is_private = false;
    for (size_t i = 0; i < G_N_ELEMENTS(private); i++) {
        guint32 mask = private[i].bits ? 0xffffffffu << (32 - private[i].bits) : 0;
        is_private |= (ip & mask) == private[i].network;
    }
    if (ip == 0xc0000009 || ip == 0xc000000a)
        is_private = false;
    if (!is_private || (ip >> 24) == 127 || ip == 0 || ip == 0xffffffff)
        return NULL;
    return g_strdup_printf("%u.%u.%u.%u", octets[0], octets[1], octets[2], octets[3]);
}

/* Computers ------------------------------------------------------------ */

typedef struct {
    char *ip, *host, *name;
} Service;

static void service_free(Service *s)
{
    if (!s)
        return;
    g_free(s->ip);
    g_free(s->host);
    g_free(s->name);
    g_free(s);
}

/* A computer that announced SMB, or NULL. */
static Service *service_new(const char *name, const char *host, const char *ip_text)
{
    char *ip = address(ip_text);
    if (!ip)
        return NULL;
    size_t n = strlen(host);
    while (n && host[n - 1] == '.')
        n--;
    if (n >= 6 && !g_ascii_strncasecmp(host + n - 6, ".local", 6))
        n -= 6;
    Service *s = g_new0(Service, 1);
    s->ip = ip;
    s->host = g_strndup(host, n);
    s->name = g_strdup(name);
    return s;
}

/* The services grouped into devices: those that share an address or a host name.
 * Each device is a GPtrArray of Service (not owned). */
static GPtrArray *devices(GPtrArray *services)
{
    GPtrArray *tokens = g_ptr_array_new(), *members = g_ptr_array_new();
    for (guint i = 0; i < services->len; i++) {
        Service *s = services->pdata[i];
        GHashTable *mine = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
        g_hash_table_add(mine, g_strconcat("ip\x01", s->ip, NULL));
        char *lower = g_utf8_strdown(s->host, -1);
        if (*s->host && strcmp(lower, "localhost"))
            g_hash_table_add(mine, g_strconcat("host\x01", lower, NULL));
        g_free(lower);
        GPtrArray *group = g_ptr_array_new();
        g_ptr_array_add(group, s);
        for (guint g = 0; g < tokens->len;) {
            GHashTable *theirs = tokens->pdata[g];
            bool shared = false;
            GHashTableIter it;
            gpointer key;
            g_hash_table_iter_init(&it, theirs);
            while (!shared && g_hash_table_iter_next(&it, &key, NULL))
                shared = g_hash_table_contains(mine, key);
            if (!shared) {
                g++;
                continue;
            }
            g_hash_table_iter_init(&it, theirs);
            while (g_hash_table_iter_next(&it, &key, NULL))
                if (!g_hash_table_contains(mine, key))
                    g_hash_table_add(mine, g_strdup(key));
            GPtrArray *old = members->pdata[g], *merged = g_ptr_array_new();
            for (guint k = 0; k < old->len; k++)
                g_ptr_array_add(merged, old->pdata[k]);
            for (guint k = 0; k < group->len; k++)
                g_ptr_array_add(merged, group->pdata[k]);
            g_ptr_array_free(group, TRUE);
            group = merged;
            g_ptr_array_free(old, TRUE);
            g_hash_table_destroy(theirs);
            g_ptr_array_remove_index(tokens, g);
            g_ptr_array_remove_index(members, g);
        }
        g_ptr_array_add(tokens, mine);
        g_ptr_array_add(members, group);
    }
    for (guint g = 0; g < tokens->len; g++)
        g_hash_table_destroy(tokens->pdata[g]);
    g_ptr_array_free(tokens, TRUE);
    return members;
}

static void devices_free(GPtrArray *found)
{
    for (guint i = 0; i < found->len; i++)
        g_ptr_array_free(found->pdata[i], TRUE);
    g_ptr_array_free(found, TRUE);
}

static gint compare_casefold(gconstpointer a, gconstpointer b)
{
    return compare_folded(*(char *const *)a, *(char *const *)b);
}

/* The host name, else the service's name, else the address. */
static char *device_name(GPtrArray *members)
{
    for (int round = 0; round < 3; round++) {
        GPtrArray *usable = g_ptr_array_new_with_free_func(g_free);
        for (guint i = 0; i < members->len; i++) {
            Service *s = members->pdata[i];
            const char *text = round == 0 ? s->host : round == 1 ? s->name : s->ip;
            char *name = clean(text);
            if (*name)
                g_ptr_array_add(usable, name);
            else
                g_free(name);
        }
        g_ptr_array_sort(usable, compare_casefold);
        if (usable->len) {
            char *name = g_strdup(usable->pdata[0]);
            g_ptr_array_free(usable, TRUE);
            return name;
        }
        g_ptr_array_free(usable, TRUE);
    }
    return g_strdup("Unknown device");
}

static gint compare_offers(gconstpointer a, gconstpointer b)
{
    const Service *x = *(Service *const *)a, *y = *(Service *const *)b;
    if (!*x->host != !*y->host)
        return !*x->host - !*y->host;
    int c = compare_folded(x->host, y->host);
    return c ? c : strcmp(x->ip, y->ip);
}

/* One label of a host name, or several: nothing that ends a line or a path. */
static bool host_label(const char *host)
{
    size_t n = strlen(host);
    if (n < 1 || n > 63)
        return false;
    for (size_t i = 0; i < n; i++) {
        char c = host[i];
        bool edge = i == 0 || i == n - 1;
        if (!(g_ascii_isalnum(c) || c == '_' || (!edge && (c == '.' || c == '-'))))
            return false;
    }
    return true;
}

/* The name of \\name of a computer, and the comment: its host name where that can
 * be part of one, else its address; and the name it gave its service where that
 * says more. */
static void shared_computer(GPtrArray *members, char **name, char **comment)
{
    GPtrArray *offers = g_ptr_array_new();
    for (guint i = 0; i < members->len; i++)
        g_ptr_array_add(offers, members->pdata[i]);
    g_ptr_array_sort(offers, compare_offers);
    Service *s = offers->pdata[0];
    g_ptr_array_free(offers, TRUE);
    *name = g_strdup(!compare_folded(s->host, "localhost") || !host_label(s->host) ? s->ip : s->host);
    char *given = clean(s->name);
    if (!compare_folded(given, *name)) {
        g_free(given);
        given = g_strdup("");
    }
    *comment = given;
}

typedef struct {
    char *name, *comment;
} Computer;

static gint compare_computers(gconstpointer a, gconstpointer b)
{
    const Computer *x = *(Computer *const *)a, *y = *(Computer *const *)b;
    int c = compare_folded(x->name, y->name);
    if (c)
        return c;
    c = strcmp(x->name, y->name);
    return c ? c : strcmp(x->comment, y->comment);
}

static void computer_free(Computer *c)
{
    g_free(c->name);
    g_free(c->comment);
    g_free(c);
}

/* The computers, one per name. */
static GPtrArray *computers(GPtrArray *services)
{
    GPtrArray *found = devices(services), *all = g_ptr_array_new_with_free_func((GDestroyNotify)computer_free);
    for (guint i = 0; i < found->len; i++) {
        Computer *c = g_new0(Computer, 1);
        shared_computer(found->pdata[i], &c->name, &c->comment);
        g_ptr_array_add(all, c);
    }
    devices_free(found);
    g_ptr_array_sort(all, compare_computers);
    GPtrArray *result = g_ptr_array_new_with_free_func((GDestroyNotify)computer_free);
    GHashTable *seen = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    for (guint i = 0; i < all->len && result->len < MAX_COMPUTERS; i++) {
        Computer *c = all->pdata[i];
        char *key = casefold(c->name);
        if (g_hash_table_contains(seen, key)) {
            g_free(key);
            continue;
        }
        g_hash_table_add(seen, key);
        Computer *copy = g_new0(Computer, 1);
        copy->name = g_strdup(c->name);
        copy->comment = g_strdup(c->comment);
        g_ptr_array_add(result, copy);
    }
    g_hash_table_destroy(seen);
    g_ptr_array_free(all, TRUE);
    return result;
}

/* Shortcuts ------------------------------------------------------------------------ */

typedef struct {
    char *name, *target, *description;
} Entry;

static void entry_free(Entry *e)
{
    g_free(e->name);
    g_free(e->target);
    g_free(e->description);
    g_free(e);
}

static gint compare_entries(gconstpointer a, gconstpointer b)
{
    const Entry *x = *(Entry *const *)a, *y = *(Entry *const *)b;
    int c = compare_folded(x->name, y->name);
    return c ? c : strcmp(x->description, y->description);
}

/* The shortcuts for the computers, at most LIMIT. */
static GPtrArray *shortcuts(GPtrArray *services, long limit)
{
    GPtrArray *found = g_ptr_array_new_with_free_func((GDestroyNotify)entry_free), *all = devices(services);
    for (guint i = 0; i < all->len; i++) {
        GPtrArray *members = all->pdata[i];
        const char *lowest = ((Service *)members->pdata[0])->ip;
        for (guint k = 1; k < members->len; k++)
            if (strcmp(((Service *)members->pdata[k])->ip, lowest) < 0)
                lowest = ((Service *)members->pdata[k])->ip;
        char *shared, *comment;
        shared_computer(members, &shared, &comment);
        Entry *e = g_new0(Entry, 1);
        e->name = device_name(members);
        e->target = g_strconcat("\\\\", shared, NULL);
        e->description = g_strdup(lowest);
        g_ptr_array_add(found, e);
        g_free(shared);
        g_free(comment);
    }
    devices_free(all);
    g_ptr_array_sort(found, compare_entries);
    if ((long)found->len > limit)
        g_ptr_array_set_size(found, (guint)limit);
    return found;
}

/* The shortcuts in the prefix -------------------------------------------------------- */

typedef struct {
    char *prefix, *wine, *links, *windows_links, *state_dir, *state_file, *computers_file;
} Folder;

/* The Windows 2000 shell's NetHood under drive C:, relative, as its Shell
 * Folders key in the prefix's user.reg has it ("C:\\Documents and
 * Settings\\USER\\NetHood" when the prefix was made). */
static char *win2k_nethood(const char *prefix, const char *user)
{
    char *reg = g_build_filename(prefix, "user.reg", NULL), *text = NULL, *relative = NULL;
    if (g_file_get_contents(reg, &text, NULL, NULL)) {
        const char *at = strstr(text, "\n\"NetHood\"=\"C:\\\\");
        if (at) {
            at += strlen("\n\"NetHood\"=\"C:\\\\");
            GString *out = g_string_new(NULL);
            for (; *at && *at != '"' && *at != '\n'; at++) {
                if (at[0] == '\\' && at[1] == '\\')
                    at++;
                g_string_append_c(out, *at == '\\' ? '/' : *at);
            }
            relative = g_string_free(out, FALSE);
        }
    }
    g_free(text);
    g_free(reg);
    return relative ? relative : g_strdup_printf("Documents and Settings/%s/NetHood", user);
}

static void folder_init(Folder *f, const char *prefix, const char *wine, const char *user)
{
    char *relative = WIN2K ? win2k_nethood(prefix, user)
                           : g_strdup_printf("users/%s/AppData/Roaming/Microsoft/Windows/Network Shortcuts", user);
    f->prefix = g_strdup(prefix);
    f->wine = g_strdup(wine);
    f->links = g_build_filename(prefix, "drive_c", relative, NULL);
    char *backslashed = g_strdup(relative);
    for (char *p = backslashed; *p; p++)
        if (*p == '/')
            *p = '\\';
    f->windows_links = g_strconcat("C:\\", backslashed, NULL);
    f->state_dir = g_build_filename(prefix, STATE, NULL);
    f->state_file = g_build_filename(f->state_dir, "state.json", NULL);
    f->computers_file = g_build_filename(f->state_dir, "computers.txt", NULL);
    g_free(backslashed);
    g_free(relative);
}

/* The shortcuts made here: names in order, and their hashes. */
typedef struct {
    GPtrArray *names;
    GHashTable *hashes;
} Links;

static Links links_new(void)
{
    Links l = { g_ptr_array_new_with_free_func(g_free), g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free) };
    return l;
}

static void links_add(Links *l, const char *name, const char *hash)
{
    if (!g_hash_table_contains(l->hashes, name))
        g_ptr_array_add(l->names, g_strdup(name));
    g_hash_table_replace(l->hashes, g_strdup(name), g_strdup(hash));
}

static void links_free(Links *l)
{
    g_ptr_array_free(l->names, TRUE);
    g_hash_table_destroy(l->hashes);
}

static Links folder_load(const Folder *f)
{
    Links l = links_new();
    Json *state = json_read_file(f->state_file, NULL);
    Json *links = state ? json_get(state, "links") : NULL;
    for (guint i = 0; links && links->type == J_OBJECT && i < links->keys->len; i++) {
        const char *name = links->keys->pdata[i];
        Json *hash = links->items->pdata[i];
        if (!strchr(name, '/') && strcmp(name, ".") && strcmp(name, "..") && g_str_has_suffix(name, ".lnk"))
            links_add(&l, name, hash->type == J_STRING ? hash->string : "");
    }
    json_free(state);
    return l;
}

static void json_quote_utf8(GString *out, const char *text)
{
    g_string_append_c(out, '"');
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        if (*p >= 0x80)
            g_string_append_c(out, *p);
        else {
            char one[2] = { *p, 0 };
            GString *quoted = g_string_new(NULL);
            json_quote(quoted, one);
            g_string_append_len(out, quoted->str + 1, quoted->len - 2);
            g_string_free(quoted, TRUE);
        }
    }
    g_string_append_c(out, '"');
}

/* state.json as json.dumps(..., ensure_ascii=False, indent=1) wrote it. */
static void folder_save(const Folder *f, const Links *l)
{
    g_mkdir_with_parents(f->state_dir, 0777);
    GString *out = g_string_new("{\n \"links\": {");
    for (guint i = 0; i < l->names->len; i++) {
        g_string_append(out, i ? ",\n  " : "\n  ");
        json_quote_utf8(out, l->names->pdata[i]);
        g_string_append(out, ": ");
        json_quote_utf8(out, g_hash_table_lookup(l->hashes, l->names->pdata[i]));
    }
    g_string_append(out, l->names->len ? "\n }\n}\n" : "}\n}\n");
    char *temporary = g_build_filename(f->state_dir, "state.tmp", NULL);
    write_atomic(f->state_file, out->str, temporary);
    g_free(temporary);
    g_string_free(out, TRUE);
}

/* The list of computers, in one piece. */
static void folder_write_computers(const Folder *f, GPtrArray *found)
{
    if (!found || !found->len) {
        unlink(f->computers_file);
        return;
    }
    GString *text = g_string_new(NULL);
    for (guint i = 0; i < found->len; i++) {
        Computer *c = found->pdata[i];
        g_string_append_printf(text, "%s\t%s\n", c->name, c->comment);
    }
    g_mkdir_with_parents(f->state_dir, 0777);
    char *temporary = g_build_filename(f->state_dir, "computers.tmp", NULL);
    write_atomic(f->computers_file, text->str, temporary);
    g_free(temporary);
    g_string_free(text, TRUE);
}

static void unlink_link(const Folder *f, const char *name)
{
    char *path = g_build_filename(f->links, name, NULL);
    unlink(path);
    g_free(path);
}

static int folder_remove_all(const Folder *f)
{
    folder_write_computers(f, NULL);
    Links old = folder_load(f);
    for (guint i = 0; i < old.names->len; i++)
        unlink_link(f, old.names->pdata[i]);
    int count = old.names->len;
    if (count) {
        Links none = links_new();
        folder_save(f, &none);
        links_free(&none);
    }
    links_free(&old);
    return count;
}

static bool same_contents(const char *a, const char *b)
{
    char *x = NULL, *y = NULL;
    gsize nx, ny;
    bool same = g_file_get_contents(a, &x, &nx, NULL) && g_file_get_contents(b, &y, &ny, NULL) && nx == ny &&
                !memcmp(x, y, nx);
    g_free(x);
    g_free(y);
    return same;
}

/* What writes the shortcuts (WRITER). */
static void folder_install_writer(const Folder *f)
{
    const char *bridge_env = g_getenv("YESTERDESK_NT_BRIDGE");
    char *bridge = bridge_env && *bridge_env ? g_strdup(bridge_env)
                                             : g_build_filename(checkout_root(), ".local/bridge", NULL);
    g_mkdir_with_parents(f->state_dir, 0777);
    /* What the shortcuts to web pages and SSH of earlier versions started. */
    const char *old[] = { "linux-launch.exe", "iexplore.exe" };
    for (size_t i = 0; i < G_N_ELEMENTS(old); i++) {
        char *path = g_build_filename(f->state_dir, old[i], NULL);
        unlink(path);
        g_free(path);
    }
    char *source = g_build_filename(bridge, "linux-links.exe", NULL), *target = g_build_filename(f->state_dir, WRITER, NULL);
    if (!is_file(target) || !same_contents(source, target)) {
        char *data;
        gsize length;
        if (g_file_get_contents(source, &data, &length, NULL)) {
            char *temporary = g_strconcat(target, ".tmp", NULL);
            if (g_file_set_contents(temporary, data, length, NULL))
                rename(temporary, target);
            g_free(temporary);
            g_free(data);
        } else
            fprintf(stderr, "network-places: %s: %s\n", source, g_strerror(errno));
    }
    g_free(source);
    g_free(target);
    g_free(bridge);
}

/* {file name: entry}, without two of a name or one of the user's own; NAMES in order. */
static GPtrArray *folder_named(const Folder *f, GPtrArray *entries, const Links *old)
{
    GHashTable *ours = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    for (guint i = 0; i < old->names->len; i++)
        g_hash_table_add(ours, casefold(old->names->pdata[i]));
    GHashTable *used = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    GDir *dir = g_dir_open(f->links, 0, NULL);
    for (const char *name; dir && (name = g_dir_read_name(dir));) {
        char *folded = casefold(name);
        if (g_hash_table_contains(ours, folded))
            g_free(folded);
        else
            g_hash_table_add(used, folded);
    }
    if (dir)
        g_dir_close(dir);
    GPtrArray *names = g_ptr_array_new_with_free_func(g_free);
    for (guint i = 0; i < entries->len; i++) {
        Entry *e = entries->pdata[i];
        char *name = g_strdup_printf("%s.lnk", e->name);
        for (int number = 2;; number++) {
            char *folded = casefold(name);
            if (!g_hash_table_contains(used, folded)) {
                g_hash_table_add(used, folded);
                break;
            }
            g_free(folded);
            g_free(name);
            name = g_strdup_printf("%s (%d).lnk", e->name, number);
        }
        g_ptr_array_add(names, name);
    }
    g_hash_table_destroy(used);
    g_hash_table_destroy(ours);
    return names;
}

static char *folder_line(const Folder *f, const char *name, const Entry *e)
{
    GArray *points = code_points(e->description);
    GArray *kept = g_array_new(FALSE, FALSE, sizeof(gunichar));
    for (guint i = 0; i < points->len && kept->len < 250; i++) {
        gunichar c = g_array_index(points, gunichar, i);
        if (c == ' ' || !(category_c(c) || category_z(c)))
            g_array_append_val(kept, c);
    }
    char *description = from_points((gunichar *)kept->data, kept->len);
    g_array_free(kept, TRUE);
    g_array_free(points, TRUE);
    char *line = g_strdup_printf("%s\\%s\t%s\t\t\t%s|%d\t%s", f->windows_links, name, e->target, SHELL32,
                                 ICON_COMPUTER, description);
    g_free(description);
    return line;
}

typedef struct {
    bool done;
    GBytes *out;
    int status;
} Run;

static void ran(GObject *source, GAsyncResult *result, gpointer data)
{
    Run *r = data;
    g_subprocess_communicate_finish(G_SUBPROCESS(source), result, &r->out, NULL, NULL);
    r->done = true;
}

static gboolean time_out(gpointer cancel)
{
    g_cancellable_cancel(cancel);
    return G_SOURCE_REMOVE;
}

/* Run the writer with INPUT; the names (Windows paths) it wrote. */
static GHashTable *run_writer(const Folder *f, const char *input)
{
    GHashTable *done = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    char **env = g_get_environ();
    env = g_environ_setenv(env, "WINEPREFIX", f->prefix, TRUE);
    /* Saving a link would otherwise ask winemenubuilder to make a Linux menu entry. */
    const char *overrides = g_environ_getenv(env, "WINEDLLOVERRIDES");
    char *value = overrides && *overrides ? g_strconcat(overrides, ";winemenubuilder.exe=d", NULL)
                                          : g_strdup("winemenubuilder.exe=d");
    env = g_environ_setenv(env, "WINEDLLOVERRIDES", value, TRUE);
    g_free(value);
    env = g_environ_unsetenv(env, "WINEARCH");
    char *writer = g_build_filename(f->state_dir, WRITER, NULL);
    GSubprocessLauncher *launcher = g_subprocess_launcher_new(G_SUBPROCESS_FLAGS_STDIN_PIPE |
                                                              G_SUBPROCESS_FLAGS_STDOUT_PIPE |
                                                              G_SUBPROCESS_FLAGS_STDERR_MERGE);
    g_subprocess_launcher_set_environ(launcher, env);
    GError *error = NULL;
    GSubprocess *process = g_subprocess_launcher_spawn(launcher, &error, f->wine, writer, NULL);
    GString *log = g_string_new(NULL);
    int status = -1;
    if (!process) {
        g_string_append(log, error->message);
        g_error_free(error);
    } else {
        GCancellable *cancel = g_cancellable_new();
        guint timer = g_timeout_add_seconds(120, time_out, cancel);
        Run r = { 0 };
        GBytes *bytes = g_bytes_new(input, strlen(input));
        g_subprocess_communicate_async(process, bytes, cancel, ran, &r);
        g_bytes_unref(bytes);
        while (!r.done)
            g_main_context_iteration(NULL, TRUE);
        if (!g_cancellable_is_cancelled(cancel))
            g_source_remove(timer);
        else
            g_subprocess_force_exit(process);
        g_subprocess_wait(process, NULL, NULL);
        if (g_subprocess_get_if_exited(process))
            status = g_subprocess_get_exit_status(process);
        gsize size = 0;
        const char *data = r.out ? g_bytes_get_data(r.out, &size) : NULL;
        char *text = g_utf8_make_valid(data ? data : "", size);
        char **lines = g_strsplit(text, "\n", -1);
        for (char **l = lines; *l; l++) {
            g_strchomp(*l);
            if (g_str_has_prefix(*l, "ok "))
                g_hash_table_add(done, g_strdup(*l + 3));
        }
        g_strfreev(lines);
        size_t n = strlen(text);
        g_string_append(log, text + (n > 1000 ? n - 1000 : 0));
        g_free(text);
        if (r.out)
            g_bytes_unref(r.out);
        g_object_unref(cancel);
        g_object_unref(process);
    }
    g_hash_table_insert(done, g_strdup("\x01log"), g_string_free(log, FALSE));
    g_hash_table_insert(done, g_strdup("\x01status"), GINT_TO_POINTER(status + 1000));
    g_object_unref(launcher);
    g_free(writer);
    g_strfreev(env);
    return done;
}

/* Bring the shortcuts up to date; the numbers written and removed. */
static void folder_sync(const Folder *f, GPtrArray *entries, int *written, int *removed)
{
    Links old = folder_load(f);
    GPtrArray *names = folder_named(f, entries, &old);
    GPtrArray *lines = g_ptr_array_new_with_free_func(g_free), *hashes = g_ptr_array_new_with_free_func(g_free);
    GHashTable *wanted = g_hash_table_new(g_str_hash, g_str_equal);
    for (guint i = 0; i < names->len; i++) {
        char *line = folder_line(f, names->pdata[i], entries->pdata[i]);
        g_ptr_array_add(lines, line);
        g_ptr_array_add(hashes, g_compute_checksum_for_string(G_CHECKSUM_SHA256, line, -1));
        g_hash_table_add(wanted, names->pdata[i]);
    }
    *removed = 0;
    for (guint i = 0; i < old.names->len; i++)
        if (!g_hash_table_contains(wanted, old.names->pdata[i])) {
            unlink_link(f, old.names->pdata[i]);
            (*removed)++;
        }
    GArray *write = g_array_new(FALSE, FALSE, sizeof(guint));
    for (guint i = 0; i < names->len; i++) {
        char *path = g_build_filename(f->links, names->pdata[i], NULL);
        if (g_strcmp0(g_hash_table_lookup(old.hashes, names->pdata[i]), hashes->pdata[i]) ||
            !g_file_test(path, G_FILE_TEST_IS_REGULAR))
            g_array_append_val(write, i);
        g_free(path);
    }
    /* Listed before they are written, so that an interrupted write leaves none unlisted. */
    GHashTable *pending = g_hash_table_new(g_direct_hash, g_direct_equal);
    for (guint k = 0; k < write->len; k++)
        g_hash_table_add(pending, GUINT_TO_POINTER(g_array_index(write, guint, k) + 1));
    Links listed = links_new();
    for (guint i = 0; i < names->len; i++)
        links_add(&listed, names->pdata[i], g_hash_table_contains(pending, GUINT_TO_POINTER(i + 1)) ? "" : hashes->pdata[i]);
    folder_save(f, &listed);
    links_free(&listed);
    *written = 0;
    if (write->len) {
        folder_install_writer(f);
        GString *input = g_string_new(NULL);
        for (guint k = 0; k < write->len; k++)
            g_string_append_printf(input, "%s\n", (char *)lines->pdata[g_array_index(write, guint, k)]);
        GHashTable *done = run_writer(f, input->str);
        g_string_free(input, TRUE);
        Links saved = links_new();
        for (guint i = 0; i < names->len; i++) {
            char *windows = g_strdup_printf("%s\\%s", f->windows_links, (char *)names->pdata[i]);
            bool ok = !g_hash_table_contains(pending, GUINT_TO_POINTER(i + 1)) || g_hash_table_contains(done, windows);
            if (ok && g_hash_table_contains(pending, GUINT_TO_POINTER(i + 1)))
                (*written)++;
            links_add(&saved, names->pdata[i], ok ? hashes->pdata[i] : "");
            g_free(windows);
        }
        if (*written != (int)write->len)
            fprintf(stderr, "network-places: linux-links.exe wrote %d of %u %d %s\n", *written, write->len,
                    GPOINTER_TO_INT(g_hash_table_lookup(done, "\x01status")) - 1000,
                    (char *)g_hash_table_lookup(done, "\x01log"));
        g_free(g_hash_table_lookup(done, "\x01log"));
        g_hash_table_remove(done, "\x01log");
        folder_save(f, &saved);
        links_free(&saved);
        g_hash_table_destroy(done);
    }
    g_hash_table_destroy(pending);
    g_array_free(write, TRUE);
    g_hash_table_destroy(wanted);
    g_ptr_array_free(hashes, TRUE);
    g_ptr_array_free(lines, TRUE);
    g_ptr_array_free(names, TRUE);
    links_free(&old);
}

/* What network-places.c passes on ------------------------------------------------- */

static const char *json_string(const Json *object, const char *key)
{
    Json *v = json_get(object, key);
    return v && v->type == J_STRING ? v->string : NULL;
}

/* A computer of network-places.c's, or NULL. */
static Service *service_of_json(const Json *given)
{
    if (!given || given->type != J_OBJECT)
        return NULL;
    const char *name = json_string(given, "name"), *host = json_string(given, "host"), *ip = json_string(given, "ip");
    return name && host && ip ? service_new(name, host, ip) : NULL;
}

static Service *service_of_line(const char *line)
{
    Json *given = json_parse(line, NULL);
    Service *s = service_of_json(given);
    json_free(given);
    return s;
}

/* session.json's "network_places" object: the limit (grace is the watch's); -1
 * with a message for one that is not right. */
static long options(const char *text, const char **problem)
{
    Json *given = text && *text ? json_parse(text, NULL) : NULL;
    long limit = 30;
    *problem = NULL;
    if (text && *text && (!given || given->type != J_OBJECT))
        *problem = "network_places is not a JSON object";
    else if (given) {
        Json *l = json_get(given, "limit"), *g = json_get(given, "grace");
        if ((l && (l->type != J_NUMBER || l->number != (double)(long)l->number || l->number < 0)) ||
            (g && (g->type != J_NUMBER || g->number < 0)))
            *problem = "network_places \"limit\" and \"grace\" are numbers, 0 or more";
        else if (l)
            limit = (long)l->number;
    }
    json_free(given);
    return *problem ? -1 : limit;
}

/* Checks: the functions as JSON ------------------------------------------------------ */

/* TEXT as a JSON string of its code points (\\u escapes for all but printable
 * ASCII), lone surrogates and U+0000 included. */
static void quote_points(GString *out, const char *text)
{
    GArray *points = code_points(text);
    g_string_append_c(out, '"');
    for (guint i = 0; i < points->len; i++) {
        gunichar c = g_array_index(points, gunichar, i);
        if (c == '"' || c == '\\')
            g_string_append_printf(out, "\\%c", (char)c);
        else if (c >= 0x20 && c < 0x7f)
            g_string_append_c(out, (char)c);
        else if (c >= 0x10000)
            g_string_append_printf(out, "\\u%04x\\u%04x", 0xd800 + ((c - 0x10000) >> 10), 0xdc00 + ((c - 0x10000) & 0x3ff));
        else
            g_string_append_printf(out, "\\u%04x", c);
    }
    g_string_append_c(out, '"');
    g_array_free(points, TRUE);
}

static void dump_service(GString *out, const Service *s)
{
    if (!s) {
        g_string_append(out, "null");
        return;
    }
    g_string_append(out, "{\"ip\": ");
    quote_points(out, s->ip);
    g_string_append(out, ", \"host\": ");
    quote_points(out, s->host);
    g_string_append(out, ", \"name\": ");
    quote_points(out, s->name);
    g_string_append_c(out, '}');
}

static void dump_entries(GString *out, GPtrArray *entries)
{
    g_string_append_c(out, '[');
    for (guint i = 0; i < entries->len; i++) {
        Entry *e = entries->pdata[i];
        g_string_append(out, i ? ", {\"name\": " : "{\"name\": ");
        quote_points(out, e->name);
        g_string_append(out, ", \"target\": ");
        quote_points(out, e->target);
        g_string_append(out, ", \"description\": ");
        quote_points(out, e->description);
        g_string_append_c(out, '}');
    }
    g_string_append_c(out, ']');
}

static GPtrArray *services_of_list(const Json *list)
{
    GPtrArray *services = g_ptr_array_new_with_free_func((GDestroyNotify)service_free);
    for (guint i = 0; list && list->type == J_ARRAY && i < list->items->len; i++) {
        Service *s = service_of_json(list->items->pdata[i]);
        if (s)
            g_ptr_array_add(services, s);
    }
    return services;
}

static GPtrArray *entries_of_list(const Json *list)
{
    GPtrArray *entries = g_ptr_array_new_with_free_func((GDestroyNotify)entry_free);
    for (guint i = 0; list && list->type == J_ARRAY && i < list->items->len; i++) {
        Json *v = list->items->pdata[i];
        Entry *e = g_new0(Entry, 1);
        e->name = g_strdup(json_str(v, "name", ""));
        e->target = g_strdup(json_str(v, "target", ""));
        e->description = g_strdup(json_str(v, "description", ""));
        g_ptr_array_add(entries, e);
    }
    return entries;
}

static const Json *arg(const Json *args, guint i)
{
    return args && args->type == J_ARRAY && i < args->items->len ? args->items->pdata[i] : NULL;
}

static const char *arg_str(const Json *args, guint i)
{
    const Json *v = arg(args, i);
    return v && v->type == J_STRING ? v->string : NULL;
}

static long arg_long(const Json *args, guint i, long fallback)
{
    const Json *v = arg(args, i);
    return v && v->type == J_NUMBER ? (long)v->number : fallback;
}

static void check_call(const Json *call, GString *out)
{
    const char *f = json_str(call, "f", "");
    const Json *args = json_get(call, "a");
    if (!strcmp(f, "clean")) {
        char *result = clean(arg_str(args, 0) ? arg_str(args, 0) : "");
        quote_points(out, result);
        g_free(result);
    } else if (!strcmp(f, "address")) {
        char *result = address(arg_str(args, 0) ? arg_str(args, 0) : "");
        if (result)
            quote_points(out, result);
        else
            g_string_append(out, "null");
        g_free(result);
    } else if (!strcmp(f, "service")) {
        Service *s = service_of_line(arg_str(args, 0) ? arg_str(args, 0) : "");
        dump_service(out, s);
        service_free(s);
    } else if (!strcmp(f, "shortcuts")) {
        GPtrArray *services = services_of_list(arg(args, 0));
        GPtrArray *entries = shortcuts(services, arg_long(args, 1, 30));
        dump_entries(out, entries);
        g_ptr_array_free(entries, TRUE);
        g_ptr_array_free(services, TRUE);
    } else if (!strcmp(f, "computers")) {
        GPtrArray *services = services_of_list(arg(args, 0));
        GPtrArray *found = computers(services);
        g_string_append_c(out, '[');
        for (guint i = 0; i < found->len; i++) {
            Computer *c = found->pdata[i];
            g_string_append(out, i ? ", [" : "[");
            quote_points(out, c->name);
            g_string_append(out, ", ");
            quote_points(out, c->comment);
            g_string_append_c(out, ']');
        }
        g_string_append_c(out, ']');
        g_ptr_array_free(found, TRUE);
        g_ptr_array_free(services, TRUE);
    } else if (!strcmp(f, "options")) {
        const char *problem;
        long limit = options(arg_str(args, 0), &problem);
        if (problem) {
            g_string_append(out, "{\"error\": ");
            quote_points(out, problem);
            g_string_append_c(out, '}');
        } else
            g_string_append_printf(out, "%ld", limit);
    } else if (!strcmp(f, "folder")) {
        /* ["sync", PREFIX, WINE, ENTRIES] | ["remove_all", PREFIX] | ["write_computers", PREFIX, [[name, comment]]] */
        const char *what = arg_str(args, 0);
        Folder folder;
        folder_init(&folder, arg_str(args, 1) ? arg_str(args, 1) : "", arg_str(args, 2) ? arg_str(args, 2) : "wine",
                    g_get_user_name());
        if (!g_strcmp0(what, "sync")) {
            GPtrArray *entries = entries_of_list(arg(args, 3));
            int written, removed;
            folder_sync(&folder, entries, &written, &removed);
            g_string_append_printf(out, "[%d, %d]", written, removed);
            g_ptr_array_free(entries, TRUE);
        } else if (!g_strcmp0(what, "remove_all"))
            g_string_append_printf(out, "%d", folder_remove_all(&folder));
        else if (!g_strcmp0(what, "write_computers")) {
            GPtrArray *found = g_ptr_array_new_with_free_func((GDestroyNotify)computer_free);
            const Json *list = arg(args, 3);
            for (guint i = 0; list && list->type == J_ARRAY && i < list->items->len; i++) {
                Json *pair = list->items->pdata[i];
                Computer *c = g_new0(Computer, 1);
                c->name = g_strdup(arg_str(pair, 0) ? arg_str(pair, 0) : "");
                c->comment = g_strdup(arg_str(pair, 1) ? arg_str(pair, 1) : "");
                g_ptr_array_add(found, c);
            }
            folder_write_computers(&folder, found);
            g_ptr_array_free(found, TRUE);
            g_string_append(out, "null");
        } else
            g_string_append(out, "null");
    } else
        g_string_append(out, "null");
}

static int check(void)
{
    char *line = NULL;
    size_t size = 0;
    while (getline(&line, &size, stdin) > 0) {
        Json *call = json_parse(line, NULL);
        GString *out = g_string_new(NULL);
        if (call)
            check_call(call, out);
        else
            g_string_append(out, "null");
        printf("%s\n", out->str);
        fflush(stdout);
        g_string_free(out, TRUE);
        json_free(call);
    }
    free(line);
    return 0;
}

/* The program --------------------------------------------------------------------- */

static int usage(void)
{
    fputs("usage: network-shortcuts PREFIX [--wine WINE] [--options JSON] --write | --remove\n", stderr);
    return 2;
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "--check"))
        return check();
    const char *prefix_arg = NULL, *wine = g_getenv("WINE") ? g_getenv("WINE") : "wine", *options_text = NULL;
    int write_mode = 0, remove_mode = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--write"))
            write_mode++;
        else if (!strcmp(argv[i], "--remove"))
            remove_mode++;
        else if (!strcmp(argv[i], "--wine") && i + 1 < argc)
            wine = argv[++i];
        else if (g_str_has_prefix(argv[i], "--wine="))
            wine = argv[i] + 7;
        else if (!strcmp(argv[i], "--options") && i + 1 < argc)
            options_text = argv[++i];
        else if (g_str_has_prefix(argv[i], "--options="))
            options_text = argv[i] + 10;
        else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
            fputs("usage: network-shortcuts PREFIX [--wine WINE] [--options JSON] --write | --remove\n\n"
                  "Show the computers on the local network in XP's My Network Places: --write makes\n"
                  "the shortcuts of those on stdin, --remove removes the shortcuts made here.\n", stdout);
            return 0;
        } else if (argv[i][0] == '-' || prefix_arg)
            return usage();
        else
            prefix_arg = argv[i];
    }
    if (!prefix_arg || write_mode + remove_mode != 1)
        return usage();
    char *prefix = realpath(prefix_arg, NULL);
    if (!prefix) {
        fprintf(stderr, "network-shortcuts: %s: %s\n", prefix_arg, g_strerror(errno));
        return 1;
    }
    char *marker = g_build_filename(prefix, "xp-shell.json", NULL);
    if (!is_file(marker)) {
        g_free(marker);
        marker = g_build_filename(prefix, "win2k-shell.json", NULL);
        WIN2K = true;
        STATE = "drive_c/win2k/network-places";
    }
    if (!is_file(marker)) {
        fputs("Expected a dedicated XP or Windows 2000 prefix\n", stderr);
        return 1;
    }
    g_free(marker);
    const char *problem;
    long limit = options(options_text, &problem);   /* the grace period is the watch's */
    if (problem) {
        fprintf(stderr, "%s\n", problem);
        return 1;
    }
    Folder folder;
    folder_init(&folder, prefix, wine, g_get_user_name());
    if (remove_mode) {
        int removed = folder_remove_all(&folder);
        if (removed)
            printf("network-places: %d removed\n", removed);
        return 0;
    }
    GPtrArray *services = g_ptr_array_new_with_free_func((GDestroyNotify)service_free);
    char *line = NULL;
    size_t size = 0;
    while (getline(&line, &size, stdin) > 0) {
        Service *s = service_of_line(line);
        if (s)
            g_ptr_array_add(services, s);
    }
    free(line);
    GPtrArray *found = computers(services);
    folder_write_computers(&folder, found);
    g_ptr_array_free(found, TRUE);
    GPtrArray *entries = shortcuts(services, limit);
    int written, removed;
    folder_sync(&folder, entries, &written, &removed);
    if (written || removed)
        printf("network-places: %d written, %d removed\n", written, removed);
    fflush(stdout);
    g_ptr_array_free(entries, TRUE);
    g_ptr_array_free(services, TRUE);
    return 0;
}
