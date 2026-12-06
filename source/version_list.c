#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <switch.h>
#include "version_list.h"

#define LIST_START_CAPACITY 16384
#define LIST_MAX_CAPACITY   (1u << 20)   // 16 MB of entries; the real list is far smaller

Result version_list_get(u64 application_id, AvmVersionListEntry *out) {
    memset(out, 0, sizeof(*out));
    return avmGetVersionListEntry(patch_id_for(application_id), out);
}

// Reads the whole list, growing the buffer until it holds every entry.
static Result read_list(AvmVersionListEntry **out_entries, u32 *out_count) {
    *out_entries = NULL;
    *out_count = 0;

    for (u32 cap = LIST_START_CAPACITY; cap <= LIST_MAX_CAPACITY; cap *= 2) {
        AvmVersionListEntry *entries = calloc(cap, sizeof(*entries));
        if (!entries) return MAKERESULT(Module_Libnx, LibnxError_OutOfMemory);

        u32 count = 0;
        Result rc = avmListVersionList(entries, cap, &count);
        if (R_FAILED(rc)) {
            free(entries);
            return rc;
        }
        if (count < cap) {
            if (count == 0) {
                free(entries);
                return VERSION_LIST_RC_BAD_LIST;
            }
            *out_entries = entries;
            *out_count = count;
            return 0;
        }
        free(entries);  // possibly cut off; try again with more room
    }
    return VERSION_LIST_RC_BAD_LIST;
}

static Result save_backup(const AvmVersionListEntry *entries, u32 count) {
    mkdir(APP_DATA_PATH, 0755);
    FILE *f = fopen(VERSION_LIST_BACKUP_PATH, "wb");
    if (!f) return MAKERESULT(Module_Libnx, LibnxError_IoError);
    size_t written = fwrite(entries, sizeof(*entries), count, f);
    fclose(f);
    return written == count ? 0 : MAKERESULT(Module_Libnx, LibnxError_IoError);
}

// The importer stores this with the list. "Now" keeps the console from treating our list as
// older than the one it last downloaded; the next list Nintendo publishes still replaces it.
static bool current_time(u64 *out) {
    if (R_SUCCEEDED(timeGetCurrentTime(TimeType_NetworkSystemClock, out)) && *out) return true;
    return R_SUCCEEDED(timeGetCurrentTime(TimeType_UserSystemClock, out)) && *out;
}

static Result import_list(const AvmVersionListEntry *entries, u32 count) {
    AvmVersionListImporter importer;
    Result rc = avmGetVersionListImporter(&importer);
    if (R_FAILED(rc)) return rc;

    u64 now = 0;
    if (current_time(&now)) rc = avmVersionListImporterSetTimestamp(&importer, now);
    if (R_SUCCEEDED(rc)) rc = avmVersionListImporterSetData(&importer, entries, count);
    if (R_SUCCEEDED(rc)) rc = avmVersionListImporterFlush(&importer);
    avmVersionListImporterClose(&importer);
    return rc;
}

Result version_list_hide_update(u64 application_id, u32 installed_version) {
    Result rc = avmInitialize();
    if (R_FAILED(rc)) return rc;

    AvmVersionListEntry *entries = NULL;
    u32 count = 0;
    rc = read_list(&entries, &count);

    AvmVersionListEntry *entry = NULL;
    u64 patch_id = patch_id_for(application_id);
    for (u32 i = 0; R_SUCCEEDED(rc) && i < count; i++) {
        if (entries[i].application_id == patch_id) {
            entry = &entries[i];
            break;
        }
    }
    if (R_SUCCEEDED(rc) && !entry) rc = VERSION_LIST_RC_NOT_LISTED;

    // Nothing is rewritten unless the untouched list is safely on the SD card first.
    if (R_SUCCEEDED(rc)) rc = save_backup(entries, count);

    if (R_SUCCEEDED(rc)) {
        entry->version = installed_version;
        if (entry->required > installed_version) entry->required = installed_version;
        rc = import_list(entries, count);
    }

    if (R_SUCCEEDED(rc)) {
        AvmVersionListEntry check;
        Result read_rc = version_list_get(application_id, &check);
        if (R_FAILED(read_rc)) rc = read_rc;
        else if (check.version > installed_version) rc = VERSION_LIST_RC_NOT_APPLIED;
    }

    free(entries);
    avmExit();
    return rc;
}
