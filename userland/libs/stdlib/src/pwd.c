#include "pwd.h"

#include "stdlib.h"
#include "stdio.h"
#include "string.h"

struct passwd *getpwuid(uid_t target_uid) {
    static struct passwd passwd;
    static char line[1024];

    int fd = fopen("/sys/password", "r");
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

        char *fields[7];
        char *start = line;
        
        int i = 0;
        while (i < 6) {
            char *colon = strchr(start, ':');
            if (!colon) {
                break;
            }

            *colon = '\0';
            fields[i++] = start;
            start = colon + 1;
        }

        if (i == 6) {
            fields[6] = start;

            if ((uid_t)atoi(fields[2]) == target_uid) {
                passwd.pw_name = fields[0];
                passwd.pw_passwd = fields[1];
                passwd.pw_uid = (uid_t)atoi(fields[2]);
                passwd.pw_gid = (gid_t)atoi(fields[3]);
                passwd.pw_gecos = fields[4];
                passwd.pw_dir = fields[5];
                passwd.pw_shell = fields[6];
                fclose(fd);
                return &passwd;
            }
        }
    }

    fclose(fd);
    return NULL;
}