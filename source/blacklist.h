#pragma once

#include <switch.h>

// One game's entry in the launch blacklist the console currently uses.
typedef struct {
    bool readable;          // false if neither copy of the blacklist could be read
    bool listed;            // the game has an entry
    long required_version;  // raw version the entry requires, -1 if it names none
    char type[48];          // the entry's "type"
} BlacklistEntry;

// Reads the blacklist on first use and keeps it for the rest of the run.
void blacklist_lookup(u64 application_id, BlacklistEntry *out);

// True when the entry stops this installed version from starting.
static inline bool blacklist_blocks(const BlacklistEntry *e, u32 installed_version) {
    if (!e->listed) return false;
    return e->required_version < 0 || (u64)e->required_version > installed_version;
}
