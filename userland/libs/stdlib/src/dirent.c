#include "dirent.h"

#include "memory.h"

struct sys_dirent {
    DIRENT_TYPE type;
    char name[8];
};

extern int sys_readdir(int fd, struct sys_dirent *dirent);

struct dirent *readdir(int fd) {
    static struct sys_dirent sys_dirent;
    if (sys_readdir(fd, &sys_dirent) != 0) {
        return NULL;
    }

    static struct dirent dirent;
    dirent.d_type = sys_dirent.type;
    dirent.d_name = sys_dirent.name;
    
    return &dirent;
}