#pragma once

#include <switch.h>

typedef struct {
    Result rc;              // 0 if the list was read
    long list_version;      // top-level "version", -1 if missing
    int record_count;       // records naming this application
    char type[48];          // "type" of the first matching record
    long required_version;  // its application.version, -1 if absent
} BlacklistSource;

typedef struct {
    BlacklistSource system;
    BlacklistSource bcat;
} BlacklistStatus;

void blacklist_check(u64 application_id, BlacklistStatus *out);
