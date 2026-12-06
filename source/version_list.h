#pragma once

#include <switch.h>
#include "content.h"

// Nintendo's version list tells the console the newest update of every game; when it's newer
// than what's installed, the console offers that update ("A new update is available") when the
// game starts online. avm keeps the list and lets it be replaced through IVersionListImporter.

#define VERSION_LIST_BACKUP_PATH APP_DATA_PATH "/version_list_backup.bin"

// The game isn't in the version list, so there's no update notice to hide.
#define VERSION_LIST_RC_NOT_LISTED  MAKERESULT(Module_Libnx, 4100)
// The list came back empty or unreasonably large; it is never rewritten then.
#define VERSION_LIST_RC_BAD_LIST    MAKERESULT(Module_Libnx, 4101)
// The new list was written, but reading it back shows a different entry.
#define VERSION_LIST_RC_NOT_APPLIED MAKERESULT(Module_Libnx, 4102)

// Entries are keyed by the update's title ID, not the game's. avm must be initialized.
Result version_list_get(u64 application_id, AvmVersionListEntry *out);

// Rewrites the console's version list so this game's newest and required version are
// installed_version, which stops the update notice. Every other entry is pushed back unchanged,
// and the list as it was is first saved to VERSION_LIST_BACKUP_PATH. Initializes avm itself.
Result version_list_hide_update(u64 application_id, u32 installed_version);
