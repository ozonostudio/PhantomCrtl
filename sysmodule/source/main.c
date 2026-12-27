#include <inttypes.h>
#include <stdio.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>

#include "phantom.h"

// Size of the inner heap (adjust as necessary).
#define INNER_HEAP_SIZE 0x100000

#ifdef __cplusplus
extern "C" {
#endif

// Sysmodules should not use applet*.
u32 __nx_applet_type = AppletType_None;

// The module performs SD I/O on its main thread.
u32 __nx_fs_num_sessions = 1;

void __libnx_initheap(void)
{
    static u8 inner_heap[INNER_HEAP_SIZE];
    extern void* fake_heap_start;
    extern void* fake_heap_end;
    fake_heap_start = inner_heap;
    fake_heap_end   = inner_heap + sizeof(inner_heap);
}

static Result sm_rc, setsys_rc, firmware_rc, hid_rc, hiddbg_rc, fs_rc, mount_rc;

void __appInit(void)
{
    sm_rc = smInitialize();
    if (R_FAILED(sm_rc))
        return;

    setsys_rc = setsysInitialize();
    if (R_SUCCEEDED(setsys_rc)) {
        SetSysFirmwareVersion fw;
        firmware_rc = setsysGetFirmwareVersion(&fw);
        if (R_SUCCEEDED(firmware_rc))
            hosversionSet(MAKEHOSVERSION(fw.major, fw.minor, fw.micro));
        setsysExit();
    }

    hid_rc = hidInitialize();
    hiddbg_rc = hiddbgInitialize();
    fs_rc = fsInitialize();
    if (R_SUCCEEDED(fs_rc))
        mount_rc = fsdevMountSdmc();

    smExit();
}

void __appExit(void)
{
    if (R_FAILED(sm_rc))
        return;
    if (R_SUCCEEDED(fs_rc)) {
        if (R_SUCCEEDED(mount_rc))
            fsdevUnmountAll();
        fsExit();
    }
    if (R_SUCCEEDED(hiddbg_rc))
        hiddbgExit();
    if (R_SUCCEEDED(hid_rc))
        hidExit();
}

#ifdef __cplusplus
}
#endif

// ---------------------------------------------------------------------------
// PhantomCtrl runtime
// ---------------------------------------------------------------------------

static PhantomState g_state = {
    .enabled       = true,   // feed the virtual pad by default
    .virt_attached = false,
    .virt_handle   = 0,
};

static HiddbgHdlsSessionId g_hdls_session;
static alignas(0x1000) u8  g_hdls_workbuffer[PHANTOM_HDLS_WORKBUFFER_SIZE];
static void diagnostic_log(const char *line)
{
    static bool limit_reached;
    const char *path = "/config/phantomctrl/debug.log";
    if (R_SUCCEEDED(sm_rc) && R_SUCCEEDED(fs_rc) && R_SUCCEEDED(mount_rc)) {
        if (limit_reached)
            return;
        struct stat info;
        if (stat(path, &info) == 0 && info.st_size + (off_t)strlen(line) > 131072) {
            limit_reached = true;
            return;
        }
        FILE *file = fopen(path, "a");
        if (file) {
            int written = fputs(line, file);
            int closed = fclose(file);
            if (written != EOF && closed == 0)
                return;
        }
    }
    svcOutputDebugString(line, strlen(line));
}

// Build the device descriptor for our virtual controller: a Pro-Controller-style
// FullKey pad over Bluetooth, so games treat it like a real paired controller.
static void phantom_make_device_info(HiddbgHdlsDeviceInfo *info)
{
    memset(info, 0, sizeof(*info));
    info->deviceType        = HidDeviceType_FullKey15;
    info->npadInterfaceType = HidNpadInterfaceType_Bluetooth;
    info->singleColorBody    = 0xFF2D2D2D; // dark grey body
    info->singleColorButtons = 0xFFE6E6E6; // light buttons
    info->colorLeftGrip      = 0xFF2D2D2D;
    info->colorRightGrip     = 0xFF2D2D2D;
}

static Result phantom_attach_virtual(void)
{
    HiddbgHdlsDeviceInfo info;
    phantom_make_device_info(&info);

    HiddbgHdlsHandle handle = {0};
    Result rc = hiddbgAttachHdlsVirtualDevice(&handle, &info);
    if (R_SUCCEEDED(rc)) {
        g_state.virt_handle   = handle.handle;
        g_state.virt_attached = true;
    }
    return rc;
}

int main(void)
{
    char line[768];
    const u32 firmware = hosversionGet();
    snprintf(line, sizeof(line),
             "\n%s firmware=%u.%u.%u sm=0x%08x setsys=0x%08x firmware_query=0x%08x "
             "hid=0x%08x hiddbg=0x%08x fs=0x%08x mount_sd=0x%08x "
             "(skipped if prerequisite failed)\n",
             PHANTOM_BUILD, firmware >> 16, (firmware >> 8) & 255, firmware & 255,
             sm_rc, setsys_rc, firmware_rc, hid_rc, hiddbg_rc, fs_rc, mount_rc);
    const bool sd_ready = R_SUCCEEDED(sm_rc) && R_SUCCEEDED(fs_rc) && R_SUCCEEDED(mount_rc);
    if (sd_ready) {
        mkdir("/config", 0777);
        mkdir("/config/phantomctrl", 0777);
    }
    diagnostic_log(line);

    if (R_FAILED(sm_rc))
        return 1;

    const bool hid_ready = R_SUCCEEDED(hid_rc);
    const bool hdls_available = R_SUCCEEDED(hiddbg_rc);
    Result ids_rc = 0, styles_rc = 0, work_rc = 0, attach_rc = 0;
    u32 supported_styles = 0;
    if (hdls_available) {
        work_rc = hiddbgAttachHdlsWorkBuffer(&g_hdls_session, g_hdls_workbuffer,
                                             sizeof(g_hdls_workbuffer));
        snprintf(line, sizeof(line), "hiddbgAttachHdlsWorkBuffer=0x%08x\n", work_rc);
        diagnostic_log(line);
    }
    if (hid_ready) {
        // libnx's void wrapper may terminate on activation failure.
        diagnostic_log("hidInitializeNpad begin\n");
        hidInitializeNpad();
        const HidNpadIdType ids[] = { HidNpadIdType_Handheld, HidNpadIdType_No1 };
        ids_rc = hidSetSupportedNpadIdType(ids, sizeof(ids) / sizeof(ids[0]));
        styles_rc = hidGetSupportedNpadStyleSet(&supported_styles);
    }
    if (sd_ready)
        phantom_config_load(&g_state);
    if (hdls_available && R_SUCCEEDED(work_rc))
        attach_rc = phantom_attach_virtual();
    snprintf(line, sizeof(line),
             "npad_ready=%d ids_Handheld_No1=0x%08x get_supported_styles=0x%08x "
             "style_mask=0x%08x hdls_available=%d work_buffer=0x%08x attach=0x%08x "
             "handle=0x%016" PRIx64 "\n",
             hid_ready, ids_rc, styles_rc, supported_styles, hdls_available,
             work_rc, attach_rc, g_state.virt_handle);
    diagnostic_log(line);

    HiddbgHdlsHandle handle = { .handle = g_state.virt_handle };
    bool attached = g_state.virt_attached;
    bool detached_confirmed = false;
    bool publication_failed = false;
    u64 loops = 0, last_config = armGetSystemTick(), last_status = 0, last_log = 0;
    u64 last_sample = 0;
    bool has_sample = false;
    unsigned fresh = 0, input_changes = 0, empty = 0, sent = 0, send_failures = 0;
    HidNpadHandheldState previous = {0};
    Result first_send_error = 0, send_rc = 0, query_rc = 0;
    unsigned slots = 0;
    u32 styles[9] = {0};

    while (true) {
        ++loops;
        HidNpadHandheldState hh = {0};
        size_t n = hid_ready ? hidGetNpadStatesHandheld(HidNpadIdType_Handheld, &hh, 1) : 0;
        if (n > 0) {
            if (!has_sample || hh.sampling_number != last_sample)
                ++fresh;
            if (hh.buttons != previous.buttons ||
                hh.analog_stick_l.x != previous.analog_stick_l.x ||
                hh.analog_stick_l.y != previous.analog_stick_l.y ||
                hh.analog_stick_r.x != previous.analog_stick_r.x ||
                hh.analog_stick_r.y != previous.analog_stick_r.y)
                ++input_changes;
            last_sample = hh.sampling_number;
            has_sample = true;
            previous = hh;
        } else {
            ++empty;
        }

        // Keep main's forwarding behavior, including neutral input while disabled.
        if (g_state.virt_attached && !detached_confirmed) {
            HiddbgHdlsState state = { .battery_level = 4, .flags = 1 };
            if (g_state.enabled && n > 0) {
                state.buttons = hh.buttons & ~(HidNpadButton_StickLDown | HidNpadButton_StickLRight);
                state.analog_stick_l = hh.analog_stick_l;
                state.analog_stick_r = hh.analog_stick_r;
            }
            send_rc = hiddbgSetHdlsState(handle, &state);
            ++sent;
            if (R_FAILED(send_rc)) {
                if (send_failures == 0)
                    first_send_error = send_rc;
                ++send_failures;
            }
        }

        u64 now = armGetSystemTick();
        if (sd_ready && armTicksToNs(now - last_config) >= 200000000ULL) {
            last_config = now;
            const bool was_enabled = g_state.enabled;
            phantom_config_load(&g_state);
            if (!was_enabled && g_state.enabled && detached_confirmed) {
                attach_rc = phantom_attach_virtual();
                if (R_SUCCEEDED(attach_rc)) {
                    handle.handle = g_state.virt_handle;
                    detached_confirmed = false;
                    attached = false;
                }
                snprintf(line, sizeof(line), "manual_reattach=0x%08x handle=0x%016" PRIx64 "\n",
                         attach_rc, g_state.virt_handle);
                diagnostic_log(line);
                last_status = 0;
            }
        }
        const char *pending_status = NULL;
        if (last_status == 0 || armTicksToNs(now - last_status) >= 1000000000ULL) {
            last_status = now;
            if (g_state.virt_attached) {
                query_rc = hiddbgIsHdlsVirtualDeviceAttached(g_hdls_session, handle, &attached);
                if (R_SUCCEEDED(query_rc))
                    detached_confirmed = !attached;
            }
            slots = 0;
            if (hid_ready) {
                styles[0] = hidGetNpadStyleSet(HidNpadIdType_Handheld);
                for (int i = 0; i < 8; ++i) {
                    styles[i + 1] = hidGetNpadStyleSet((HidNpadIdType)(HidNpadIdType_No1 + i));
                    slots += styles[i + 1] != 0;
                }
            }
            const char *status = "Detached";
            if (!hid_ready || !hdls_available || R_FAILED(ids_rc) || R_FAILED(work_rc) ||
                R_FAILED(attach_rc) || R_FAILED(query_rc))
                status = "Error";
            else if (attached)
                status = send_failures ? "Error" : "Attached";

            pending_status = status;
        }

        if (last_log == 0 || armTicksToNs(now - last_log) >= 2000000000ULL) {
            last_log = now;
            snprintf(line, sizeof(line),
                     "tick=%" PRIu64 " loops=%" PRIu64 " enabled=%d handheld_n=%zu "
                     "sample=%" PRIu64 " attrs=0x%x fresh=%u empty=%u input_changes=%u "
                     "buttons=0x%" PRIx64 " sticks=%d,%d/%d,%d "
                     "attached=%d query=0x%08x sent=%u send_failures=%u "
                     "first_send_error=0x%08x last_send=0x%08x slots=%u "
                     "styles_hh_1to8=%x,%x,%x,%x,%x,%x,%x,%x,%x\n",
                     now, loops, g_state.enabled, n, hh.sampling_number, hh.attributes,
                     fresh, empty, input_changes, hh.buttons,
                     hh.analog_stick_l.x, hh.analog_stick_l.y,
                     hh.analog_stick_r.x, hh.analog_stick_r.y,
                     g_state.virt_attached && R_SUCCEEDED(query_rc) ? (int)attached : -1, query_rc,
                     sent, send_failures, first_send_error, send_rc, slots,
                     styles[0], styles[1], styles[2], styles[3], styles[4],
                     styles[5], styles[6], styles[7], styles[8]);
            diagnostic_log(line);
            fresh = empty = input_changes = sent = send_failures = 0;
            first_send_error = 0;
        }

        if (sd_ready && pending_status) {
            const bool saved = phantom_status_save(now, pending_status, slots);
            if (!saved && !publication_failed)
                diagnostic_log("status.ini publication failed\n");
            publication_failed = !saved;
        }

        svcSleepThread(PHANTOM_POLL_INTERVAL_NS);
    }
}
