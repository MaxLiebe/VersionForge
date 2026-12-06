#pragma once

#include <switch.h>

typedef struct {
    Result check_rc;         // ns CheckApplicationLaunchVersion: 0 means the launch is allowed
    Result avm_rc;           // avm service init
    Result list_rc;
    u32 list_latest;         // newest version in Nintendo's version list
    u32 list_required;       // version the version list requires
    Result launch_rc;
    u32 launch_required;     // console-side launch-required version
} LaunchStatus;

void launch_status_get(u64 application_id, LaunchStatus *out);

// Pushes launch version 0 to avm and NS, the same sequence Goldleaf, DBI and
// reset-launch-version use. Fills before/after with the launch-required version.
Result launch_required_reset(u64 application_id, u32 *before, u32 *after);
