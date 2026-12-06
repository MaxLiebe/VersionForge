#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <dirent.h>
#include <sys/stat.h>
#include <switch.h>
#include "blacklist.h"

// sdb reads the launch blacklist from this system data and from the BCAT delivery cache
// of 010000000000102E, using whichever copy has the higher top-level "version".
#define BL_SYSTEM_DATA_ID 0x0400000000000828ULL
#define BL_BCAT_SAVE_ID   0x8000000000010005ULL
#define BL_FILE_NAME      "blacklist.json"
#define MOUNT_DATA        "vfbldata"
#define MOUNT_SAVE        "vfblsave"

typedef struct {
    long list_version;      // top-level "version", -1 if missing
    int record_count;       // records naming this application
    char type[48];          // "type" of the first matching record
    long required_version;  // its application.version, -1 if absent
} BlacklistSource;

static void join_path(char *out, size_t out_size, const char *dir, const char *name) {
    size_t n = strlen(dir);
    snprintf(out, out_size, "%s%s%s", dir, (n && dir[n - 1] == '/') ? "" : "/", name);
}

static bool is_dir(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static bool find_file(const char *dir, const char *name, char *out, size_t out_size, int depth) {
    if (depth > 6) return false;
    DIR *d = opendir(dir);
    if (!d) return false;

    bool found = false;
    struct dirent *ent;
    while (!found && (ent = readdir(d)) != NULL) {
        if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, "..")) continue;
        char path[FS_MAX_PATH];
        join_path(path, sizeof(path), dir, ent->d_name);
        if (is_dir(path)) {
            found = find_file(path, name, out, out_size, depth + 1);
        } else if (!strcmp(ent->d_name, name)) {
            snprintf(out, out_size, "%s", path);
            found = true;
        }
    }
    closedir(d);
    return found;
}

static char *read_text(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);

    char *buf = size >= 0 ? malloc(size + 1) : NULL;
    if (buf && fread(buf, 1, size, f) != (size_t)size) {
        free(buf);
        buf = NULL;
    }
    if (buf) buf[size] = '\0';
    fclose(f);
    return buf;
}

// Finds "key": within [s, end) and returns a pointer just past the colon.
static const char *find_key(const char *s, const char *end, const char *key) {
    char pattern[64];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    size_t plen = strlen(pattern);

    for (const char *p = s; p + plen <= end; p++) {
        if (memcmp(p, pattern, plen) != 0) continue;
        const char *q = p + plen;
        while (q < end && isspace((unsigned char)*q)) q++;
        if (q < end && *q == ':') return q + 1;
    }
    return NULL;
}

static bool read_number(const char *p, const char *end, long *out) {
    while (p < end && isspace((unsigned char)*p)) p++;
    if (p >= end || !(isdigit((unsigned char)*p) || *p == '-')) return false;
    *out = strtol(p, NULL, 0);
    return true;
}

static bool read_string(const char *p, const char *end, char *out, size_t out_size) {
    while (p < end && isspace((unsigned char)*p)) p++;
    if (p >= end || *p != '"') return false;
    p++;
    size_t n = 0;
    while (p < end && *p != '"' && n + 1 < out_size) out[n++] = *p++;
    out[n] = '\0';
    return true;
}

static void scan_record(const char *start, const char *end, BlacklistSource *out) {
    if (++out->record_count > 1) return;
    const char *v = find_key(start, end, "type");
    if (!v || !read_string(v, end, out->type, sizeof(out->type)))
        snprintf(out->type, sizeof(out->type), "unknown");

    const char *app = find_key(start, end, "application");
    const char *ver = app ? find_key(app, end, "version") : NULL;
    if (!ver || !read_number(ver, end, &out->required_version))
        out->required_version = -1;
}

// Walks the JSON once: reads the top-level "version" and every object inside "records".
static void parse_blacklist(const char *json, u64 application_id, BlacklistSource *out) {
    char id[24];
    snprintf(id, sizeof(id), "\"0x%016lx\"", application_id);
    size_t id_len = strlen(id);

    out->list_version = -1;
    const char *end = json + strlen(json);
    const char *record_start = NULL;
    int depth = 0;
    bool in_string = false;

    for (const char *p = json; p < end; p++) {
        if (in_string) {
            if (*p == '\\' && p + 1 < end) p++;
            else if (*p == '"') in_string = false;
            continue;
        }
        switch (*p) {
            case '"':
                if (depth == 1 && out->list_version < 0 && !strncmp(p, "\"version\"", 9)) {
                    const char *v = find_key(p, end, "version");
                    if (v) read_number(v, end, &out->list_version);
                }
                in_string = true;
                break;
            case '{':
            case '[':
                depth++;
                if (depth == 3 && *p == '{') record_start = p;
                break;
            case '}':
            case ']':
                if (depth == 3 && *p == '}' && record_start) {
                    for (const char *q = record_start; q + id_len <= p; q++) {
                        if (!strncasecmp(q, id, id_len)) {
                            scan_record(record_start, p + 1, out);
                            break;
                        }
                    }
                    record_start = NULL;
                }
                depth--;
                break;
        }
    }
}

static char *load_from(const char *root) {
    char path[FS_MAX_PATH];
    return find_file(root, BL_FILE_NAME, path, sizeof(path), 0) ? read_text(path) : NULL;
}

static char *load_system_copy(void) {
    if (R_FAILED(romfsMountFromDataArchive(BL_SYSTEM_DATA_ID, NcmStorageId_BuiltInSystem, MOUNT_DATA)))
        return NULL;
    char *json = load_from(MOUNT_DATA ":/");
    romfsUnmount(MOUNT_DATA);
    return json;
}

static char *load_bcat_copy(void) {
    FsSaveDataAttribute attr;
    memset(&attr, 0, sizeof(attr));
    attr.system_save_data_id = BL_BCAT_SAVE_ID;
    attr.save_data_type = FsSaveDataType_SystemBcat;

    FsFileSystem fs;
    if (R_FAILED(fsOpenReadOnlySaveDataFileSystem(&fs, FsSaveDataSpaceId_System, &attr)))
        return NULL;
    if (fsdevMountDevice(MOUNT_SAVE, fs) == -1) {
        fsFsClose(&fs);
        return NULL;
    }
    char *json = load_from(MOUNT_SAVE ":/");
    fsdevUnmountDevice(MOUNT_SAVE);
    return json;
}

static char *g_system_json, *g_bcat_json;

void blacklist_lookup(u64 application_id, BlacklistEntry *out) {
    static bool loaded = false;
    if (!loaded) {
        g_system_json = load_system_copy();
        g_bcat_json = load_bcat_copy();
        loaded = true;
    }

    memset(out, 0, sizeof(*out));
    out->required_version = -1;

    // The console uses whichever readable copy has the higher list version.
    BlacklistSource system = {0}, bcat = {0};
    const BlacklistSource *active = NULL;
    if (g_system_json) {
        parse_blacklist(g_system_json, application_id, &system);
        active = &system;
    }
    if (g_bcat_json) {
        parse_blacklist(g_bcat_json, application_id, &bcat);
        if (!active || bcat.list_version > active->list_version) active = &bcat;
    }
    if (!active) return;

    out->readable = true;
    out->listed = active->record_count > 0;
    if (out->listed) {
        out->required_version = active->required_version;
        snprintf(out->type, sizeof(out->type), "%s", active->type);
    }
}
