#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "phantom.h"

bool phantom_config_load(PhantomState *state)
{
    FILE *file = fopen(PHANTOM_CONFIG_PATH, "r");
    if (!file)
        return false;

    char line[128];
    while (fgets(line, sizeof(line), file)) {
        if (strncmp(line, "enabled=", 8) != 0)
            continue;
        if (strchr("01tTyYfFnN", line[8]) && line[8] != '\0')
            state->enabled = strchr("1tTyY", line[8]) != NULL;
    }
    return fclose(file) == 0;
}

bool phantom_status_save(u64 tick, const char *status, unsigned slots)
{
    // The reader rejects incomplete snapshots and expires stale ones.
    FILE *file = fopen(PHANTOM_STATUS_PATH, "w");
    if (!file)
        return false;
    const int written = fprintf(file, "%s %" PRIu64 " %s %u end\n",
                                PHANTOM_BUILD, tick, status, slots);
    const int closed = fclose(file);
    return written >= 0 && closed == 0;
}
