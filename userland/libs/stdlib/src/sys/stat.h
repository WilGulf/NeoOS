#ifndef SYS_STAT_H
#define SYS_STAT_H

#include "stdint.h"
#include "sys/types.h"

struct stat {
    uid_t st_uid;
    gid_t st_gid;

    mode_t st_mode;

    uint64_t st_size;
};

#define S_IRWXU 0000700
#define S_IRUSR 0000400
#define S_IWUSR 0000200
#define S_IXUSR 0000100

#define S_IRWXG 0000070
#define S_IRGRP 0000040
#define S_IWGRP 0000020
#define S_IXGRP 0000010

#define S_IRWXO 0000007
#define S_IROTH 0000004
#define S_IWOTH 0000002
#define S_IXOTH 0000001

#define S_IFREG 0100000
#define S_IFDIR 0040000

#define S_ISDIR(m) ((m & 0170000) == 0040000)
#define S_ISREG(m) ((m & 0170000) == 0100000)

int fstat(int fd, struct stat *buf);
int lstat(const char *path, struct stat *buf);

#endif