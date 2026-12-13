#ifndef DIRENT_H
#define DIRENT_H

#include "stdint.h"

enum {
    DIRENT_TYPE_INVALID,
    DIRENT_TYPE_REG,
    DIRENT_TYPE_DIR,
};

struct dirent {
    int d_type;
    char *d_name;
};

struct dirent *readdir(int fd);
int mkdir(const char *path);

#endif