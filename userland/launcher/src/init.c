#include <stdlib.h>
#include <stdio.h>
#include <dirent.h>
#include <string.h>
#include <va_list.h>

void declarations(void) {
    promise(PROMISE_EXEC | PROMISE_FB | PROMISE_FS);
}

int logf(const char *fmt, ...) {
    va_list args;

    char message[1024];

    uint32_t ms = get_ticks_ms();
    int sec = ms / 1000;
    int sec_ms = ms % 1000;

    va_start(args, fmt);

    vsprintf(message, fmt, args);

    va_end(args);

    printf(
        "[ LAUNCHER ] [%d.%d] %s",
        sec,
        sec_ms,
        message
    );

    return 0;
}

int main(int argc, char **argv) {
    logf("BOOTING\n");

    chmod("@:/", 0444);
    fsetpriv("@:/", "311");

    drop_privilege(1);

    char services_path[] = "@:/sys/services";

    int services = fopen(services_path, "r");
    if (!services) {
        logf("Failed to open service list\n");
    }

    struct dirent *entry = readdir(services);
    if (!entry) {
        logf("No services\n");
    }

    while (entry) {
        char full_path[MAX_PATH];
        snprintf(full_path, sizeof(full_path), "%s/%s", services_path, entry->d_name);

        int service = fopen(full_path, "r");
        if (!service) {
            logf("Failed to open %s\n", full_path);
            entry = readdir(services);
            continue;
        }

        char line[256];
        while (fgets(line, sizeof(line), service)) {
            if (strncmp(line, "exec=", 5) == 0) {
                fork(line + 5, NULL);
            }
        }
        
        entry = readdir(services);
    }

    while (1) {}
}