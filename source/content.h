#pragma once

#include <switch.h>

#define APP_DATA_PATH    "sdmc:/VersionForge"
#define BACKUP_BASE_PATH APP_DATA_PATH "/backups"

// Before 2.1.0 the data lived in /switch, where the folder showed up in the homebrew menu.
#define OLD_APP_DATA_PATH    "sdmc:/switch/VersionForge"
#define OLD_BACKUP_BASE_PATH OLD_APP_DATA_PATH "/backups"
#define MAX_CONTENT_INFOS 64
#define MAX_UPDATES 32
#define NCA_READ_BUFFER_SIZE (1024 * 1024)

typedef struct {
    NcmContentMetaKey key;
    NcmStorageId storage;
    char display_version[0x10];
} UpdateEntry;

typedef struct {
    UpdateEntry entries[MAX_UPDATES];
    s32 count;
} UpdateList;

static inline u64 patch_id_for(u64 application_id) {
    return application_id | 0x800;
}

// Labels the progress bars use; main.c finishes the same step lines with ui_step_done.
#define BACKUP_STEP_LABEL  "Saving the update to your SD card"
#define RESTORE_STEP_LABEL "Reinstalling the update"

// Returned by content_restore_update when the target storage is too full.
#define CONTENT_RC_NO_SPACE MAKERESULT(Module_Libnx, 4000)

// "3.0.3", or "update 7" when the update's own version string is unknown.
void format_version(const UpdateEntry *e, char *out, size_t out_size);
const char *storage_name(NcmStorageId storage);

Result content_init(void);
void content_exit(void);

Result content_get_latest_key(u64 id, NcmContentMetaKey *out_key, NcmStorageId *out_storage);
// Read-only lookup on the inserted game card. Game cards are never written to.
Result content_get_game_card_key(u64 application_id, NcmContentMetaKey *out_key);

// The game's name, kept next to its backups so it still shows once the update
// (which may be the only installed content, e.g. for game cards) is gone.
void content_save_name(u64 application_id, const char *name);
bool content_has_saved_name(u64 application_id);
bool content_load_name(u64 application_id, char *out, size_t out_size);
Result content_read_nacp(const NcmContentMetaKey *key, NcmStorageId storage, NacpStruct *out);

Result content_list_updates(u64 application_id, UpdateList *out);
Result content_update_size(const UpdateEntry *entry, u64 *out_bytes);
Result content_sd_free_space(u64 *out_bytes);
Result content_backup_update(u64 application_id, const UpdateEntry *entry);
Result content_delete_update(u64 application_id, const UpdateEntry *entry);
Result content_restore_update(u64 application_id, const UpdateEntry *backup);
Result content_list_backups(u64 application_id, UpdateList *out);

// Moves backups from OLD_BACKUP_BASE_PATH to BACKUP_BASE_PATH. Returns how many folders moved.
int content_migrate_backups(void);
