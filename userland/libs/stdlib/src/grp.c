#include "grp.h"

#include "stdlib.h"
#include "stdio.h"
#include "string.h"
#include "sys/types.h"

struct group *getgrgid(gid_t target_gid) {
    static struct group group;
    static char line[1024];

    int fd = fopen("/sys/group", "r");
    if (!fd) {
        return NULL;
    }

    while (fgets(line, sizeof(line), fd)) {
        char *nl = strchr(line, '\n');
        if (nl) {
            *nl = '\0';
        }

        if (!line[0] || line[0] == '#') {
            continue;
        }

        char *fields[4];
        char *start = line;

        int i = 0;
        while (i < 3) {
            char *colon = strchr(start, ':');
            if (!colon) {
                break;
            }

            *colon = '\0';
            fields[i++] = start;
            start = colon + 1;
        }

        if (i == 3) {
            fields[3] = start;

            if ((gid_t)atoi(fields[2]) == target_gid) {
                group.gr_name = fields[0];
                group.gr_passwd = fields[1];
                group.gr_gid = (gid_t)atoi(fields[2]);
                
                static char *members[64];
                i = 0;
                char *mem = fields[3];
                while (mem && *mem && i < 63) {
                    char *comma = strchr(mem, ',');
                    if (comma) {
                        *comma = '\0';
                    }

                    members[i++] = mem;

                    if (!comma) {
                        break;
                    }

                    
                    mem = comma + 1;
                }

                members[i] = NULL;
                group.gr_mem = members;

                fclose(fd);
                return &group;
            }
        }
    }

    fclose(fd);
    return NULL;
}