#pragma once

#include <switch.h>

Result nsrec_remove_key(u64 application_id, const NcmContentMetaKey *key);
Result nsrec_add_key(u64 application_id, const NcmContentMetaKey *key, NcmStorageId storage);
