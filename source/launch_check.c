#include <string.h>
#include <switch.h>
#include "launch_check.h"

#define NS_CMD_PUSH_LAUNCH_VERSION 36

void launch_status_get(u64 application_id, LaunchStatus *out) {
    memset(out, 0, sizeof(*out));
    out->check_rc = nsCheckApplicationLaunchVersion(application_id);

    out->avm_rc = avmInitialize();
    if (R_FAILED(out->avm_rc)) {
        out->list_rc = out->launch_rc = out->avm_rc;
        return;
    }

    AvmVersionListEntry entry;
    memset(&entry, 0, sizeof(entry));
    out->list_rc = avmGetVersionListEntry(application_id, &entry);
    if (R_SUCCEEDED(out->list_rc)) {
        out->list_latest = entry.version;
        out->list_required = entry.required;
    }

    out->launch_rc = avmGetLaunchRequiredVersion(application_id, &out->launch_required);
    avmExit();
}

// IApplicationManagerInterface 36 PushLaunchVersion. The interface has to be opened
// per call on 3.0.0+, like the record commands in ns_record.c.
static Result ns_push_launch_version(u64 application_id, u32 version) {
    Service srv;
    Result rc = nsGetApplicationManagerInterface(&srv);
    if (R_FAILED(rc)) return rc;

    const struct {
        u32 version;
        u32 padding;
        u64 application_id;
    } in = { version, 0, application_id };
    rc = serviceDispatchIn(&srv, NS_CMD_PUSH_LAUNCH_VERSION, in);
    serviceClose(&srv);
    return rc;
}

Result launch_required_reset(u64 application_id, u32 *before, u32 *after) {
    *before = *after = 0;
    Result rc = avmInitialize();
    if (R_FAILED(rc)) return rc;

    avmGetLaunchRequiredVersion(application_id, before);

    rc = avmPushLaunchVersion(application_id, 0);
    if (R_SUCCEEDED(rc)) rc = ns_push_launch_version(application_id, 0);

    Result read_rc = avmGetLaunchRequiredVersion(application_id, after);
    avmExit();
    if (R_FAILED(rc)) return rc;
    return read_rc;
}
