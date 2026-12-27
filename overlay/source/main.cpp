#define TESLA_INIT_IMPL

#include <exception_wrap.hpp>
#include <tesla.hpp>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>

#define PHANTOM_CONFIG_PATH "/config/phantomctrl/config.ini"

static constexpr const char *STATUS_PATH = "/config/phantomctrl/status.ini";
static constexpr u64 PHANTOM_PROGRAM_ID = 0x0100000000504843ULL;

static bool g_pmshellReady = false;

static bool isModuleRunning() {
    u64 pid = 0;
    return R_SUCCEEDED(pmdmntGetProcessId(&pid, PHANTOM_PROGRAM_ID)) && pid != 0;
}

static bool loadEnabled() {
    FILE *file = fopen(PHANTOM_CONFIG_PATH, "r");
    if (!file)
        return true;
    bool enabled = true;
    char line[128];
    while (fgets(line, sizeof(line), file)) {
        if (strncmp(line, "enabled=", 8) == 0 && line[8] != '\0')
            enabled = strchr("1tTyY", line[8]) != nullptr;
    }
    fclose(file);
    return enabled;
}

static bool saveEnabled(bool enabled) {
    // The folder may not exist yet if the sysmodule has never started.
    mkdir("/config", 0777);
    mkdir("/config/phantomctrl", 0777);
    FILE *file = fopen(PHANTOM_CONFIG_PATH, "w");
    if (!file)
        return false;
    const int written = fprintf(file, "enabled=%d\n", enabled);
    const int closed = fclose(file);
    return written >= 0 && closed == 0;
}

static bool loadStatus(char (&status)[16], unsigned &slots) {
    FILE *file = fopen(STATUS_PATH, "r");
    if (!file)
        return false;
    char line[128];
    bool complete = fgets(line, sizeof(line), file) && fgetc(file) == EOF && !ferror(file);
    fclose(file);
    if (!complete)
        return false;

    u64 tick = 0;
    int end = 0;
    if (sscanf(line, "v1.0.3-diagnostic %" SCNu64 " %15s %u end%n",
               &tick, status, &slots, &end) != 3 ||
        end == 0 || strcmp(line + end, "\n") != 0 || slots > 8)
        return false;
    const u64 now = armGetSystemTick();
    return tick <= now && armTicksToNs(now - tick) < 4000000000ULL &&
           (!strcmp(status, "Attached") || !strcmp(status, "Detached") || !strcmp(status, "Error"));
}

class PhantomCtrlMenu : public tsl::Gui {
private:
    tsl::elm::ListItem* m_toggleItem;
    tsl::elm::ListItem* m_statusItem;
    tsl::elm::ListItem* m_slotsItem;
    tsl::elm::ListItem* m_launchItem;
    bool m_enabled = true;
    bool m_writeError = false;
    u64 m_lastPoll = 0;

public:
    PhantomCtrlMenu() : m_toggleItem(nullptr), m_statusItem(nullptr), m_slotsItem(nullptr), m_launchItem(nullptr) {}

    virtual tsl::elm::Element* createUI() override {
        auto *list = new tsl::elm::List();

        list->addItem(new tsl::elm::CategoryHeader("PhantomCtrl"));

        m_enabled = loadEnabled();
        m_toggleItem = new tsl::elm::ListItem("Enabled");
        m_toggleItem->setValue(m_enabled ? "ON" : "OFF");
        m_toggleItem->setClickListener([this](u64 keys) {
            if (keys & KEY_A) {
                m_writeError = !saveEnabled(!m_enabled);
                if (!m_writeError)
                    m_enabled = !m_enabled;
                m_lastPoll = 0;
                m_toggleItem->setValue(m_enabled ? "ON" : "OFF");
                return true;
            }
            return false;
        });
        list->addItem(m_toggleItem);

        m_statusItem = new tsl::elm::ListItem("Status");
        list->addItem(m_statusItem);

        m_slotsItem = new tsl::elm::ListItem("Observed slots");
        list->addItem(m_slotsItem);

        // Launch through pm directly and show the raw result code.
        m_launchItem = new tsl::elm::ListItem("Start module");
        m_launchItem->setClickListener([this](u64 keys) {
            if (!(keys & KEY_A))
                return false;
            char value[32];
            if (!g_pmshellReady) {
                snprintf(value, sizeof(value), "pm:shell unavailable");
            } else if (isModuleRunning()) {
                snprintf(value, sizeof(value), "Already running");
            } else {
                const NcmProgramLocation location = { .program_id = PHANTOM_PROGRAM_ID,
                                                      .storageID = NcmStorageId_None };
                u64 pid = 0;
                const Result rc = pmshellLaunchProgram(0, &location, &pid);
                if (R_SUCCEEDED(rc))
                    snprintf(value, sizeof(value), "OK pid %" PRIu64, pid);
                else
                    snprintf(value, sizeof(value), "0x%08x %04u-%04u", rc,
                             2000 + R_MODULE(rc), R_DESCRIPTION(rc));
            }
            m_launchItem->setValue(value);
            m_lastPoll = 0;
            return true;
        });
        list->addItem(m_launchItem);
        update();

        auto *rootFrame = new tsl::elm::HeaderOverlayFrame(97);
        rootFrame->setContent(list);

        return rootFrame;
    }

    virtual void update() override {
        const u64 now = armGetSystemTick();
        if (m_lastPoll != 0 && armTicksToNs(now - m_lastPoll) < 250000000ULL)
            return;
        m_lastPoll = now;
        char status[16];
        unsigned slots = 0;
        if (loadStatus(status, slots)) {
            m_statusItem->setValue(m_writeError ? "Config error" : status);
            m_slotsItem->setValue(std::to_string(slots));
        } else {
            // Tell apart "no process" from "process alive but not reporting".
            m_statusItem->setValue(m_writeError ? "Config error" :
                                   isModuleRunning() ? "Running, no data" : "Not running");
            m_slotsItem->setValue("-");
        }
    }

    virtual bool handleInput(u64 keysDown, u64 keysHeld, const HidTouchState &touchPos, HidAnalogStickState joyStickPosLeft, HidAnalogStickState joyStickPosRight) override {
        if (keysDown & KEY_B) {
            tsl::goBack();
            return true;
        }
        return false;
    }
};

class PhantomCtrlOverlay : public tsl::Overlay {
public:
    virtual void initServices() override {
        g_pmshellReady = R_SUCCEEDED(pmshellInitialize());
    }

    virtual void exitServices() override {
        if (g_pmshellReady)
            pmshellExit();
    }

    virtual std::unique_ptr<tsl::Gui> loadInitialGui() override {
        return initially<PhantomCtrlMenu>();
    }

    virtual void onShow() override {}
    virtual void onHide() override {}
};

int main(int argc, char **argv) {
    return tsl::loop<PhantomCtrlOverlay>(argc, argv);
}