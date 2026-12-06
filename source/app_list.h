#pragma once

#include <switch.h>

#define MAX_APPS 256

typedef enum {
    LOOKUP_NS_STORAGE,
    LOOKUP_NS_V2,
    LOOKUP_NS_CACHE,
    LOOKUP_FS,
    LOOKUP_METHOD_COUNT,
} LookupMethod;

extern const char *const lookup_method_names[LOOKUP_METHOD_COUNT];

typedef struct {
    u64 application_id;
    char name[0x201];
    char display_version[0x10];
    bool has_update;
    bool name_found;
    Result lookup_rc[LOOKUP_METHOD_COUNT];
    u32 installed_version;     // raw version of the installed update, 0 for the base game
    u32 launch_required;       // console's launch-required version (0 if unknown)
    int backup_count;          // complete update backups on the SD card
} AppEntry;

typedef struct {
    AppEntry entries[MAX_APPS];
    s32 count;
} AppList;

Result app_list_init(void);
void app_list_exit(void);
// Lists every installed game, sorted by name.
Result app_list_get(AppList *out);
// Re-reads one game after its content changed.
void app_entry_refresh(AppEntry *e);

// True when the console's launch-required version is above what is installed.
static inline bool app_needs_launch_fix(const AppEntry *e) {
    return e->launch_required > e->installed_version;
}
