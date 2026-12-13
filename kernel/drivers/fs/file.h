/*
 *
 * Copyright (C) 2026 Daniel McCarthy <daniel@dragonzap.com>
  * This file is drerived from the PeachOS Kernel (github.com/nibblebits/PeachOS).
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * version 2 as published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License version 2 for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, see <https://www.gnu.org/licenses/>.
 * 
 * See NOTICE for the full list of GPL-derived files in this project.
 */

#ifndef FILE_H
#define FILE_H

#define S_IFMT 0170000
#define S_IFDIR 0040000
#define S_IFREG 0100000

#include "path_parser.h"
#include "../../include/stdint.h"

#define MAX_FILESYSTEMS 12
#define MAX_FILE_DESCRIPTORS 512

typedef unsigned int FILE_SEEK_MODE;
enum {
    SEEK_SET,
    SEEK_CUR,
    SEEK_END
};

typedef unsigned int FILE_MODE;
enum {
    FILE_MODE_INVALID,
    FILE_MODE_READ,
    FILE_MODE_WRITE,
    FILE_MODE_READWRITE,
    FILE_MODE_APPEND,
};

typedef unsigned int FILE_TYPE;
enum {
    FILE_TYPE_FILE,
    FILE_TYPE_DIR,
};

typedef unsigned int DIRENT_TYPE;
enum {
    DIRENT_TYPE_INVALID,
    DIRENT_TYPE_FILE,
    DIRENT_TYPE_DIR,
    DIRENT_TYPE_EXEC,
};

enum {
    FILE_STAT_RO = 0B00000001
};

typedef unsigned int FILE_STAT_FLAGS;

struct file_stat {
    uint32_t uid;
    uint32_t gid;

    uint16_t mode;

    uint64_t size;
};

struct dirent {
    DIRENT_TYPE type;
    char name[8];
};

struct disk;

typedef void *(*FS_OPEN_FUNCTION)(struct disk *disk, struct path_part *path, FILE_MODE mode);
typedef int (*FS_READ_FUNCTION)(struct disk *disk, void *private, uint64_t size, uint64_t nmemb, char *out);
typedef int (*FS_RESOLVE_FUNCTION)(struct disk *disk);
typedef int (*FS_SEEK_FUNCTION)(struct disk *disk, void *private, uint64_t offset, FILE_SEEK_MODE seek_mode);
typedef int (*FS_STAT_FUNCTION)(struct disk *disk, void *private, struct file_stat *stat);
typedef int (*FS_VSTAT_FUNCTION)(struct disk *disk, struct path_part *path, struct file_stat *stat);
typedef int (*FS_WRITE_FUNCTION)(struct disk *disk, void *private, uint64_t size, uint64_t nmemb, const char *in);
typedef int (*FS_REMOVE_FUNCTION)(struct disk *disk, struct path_part *path);
typedef int (*FS_CLOSE_FUNCTION)(void *private);
typedef struct dirent (*FS_READDIR_FUNCTION)(struct disk *disk, void *private);
typedef int (*FS_CREATE_FUNCTION)(struct disk *disk, struct path_part *path);
typedef int (*FS_MKDIR_FUNCTION)(struct disk *disk, struct path_part *path);
typedef int (*FS_CHMOD_FUNCTION)(struct disk *disk, struct path_part *path, uint8_t owner, uint8_t group, uint8_t other);
typedef int (*FS_VOLUME_NAME_FUNCTION)(void *private, char *name_out, size_t max);
typedef int (*FS_VOLUME_UUID_FUNCTION)(void *private, uuid_t *uuid_out);
typedef int (*FS_FILE_REQUIRED_PRIVILEGE)(struct disk *disk, struct path_part *path, char *privilege_out);
typedef int (*FS_FILE_SET_REQUIRED_PRIVILEGE)(struct disk *disk, struct path_part *path, char *privilege);
typedef int (*FS_FILE_REQUIRED_PROMISES)(struct disk *disk, struct path_part *path, uint64_t *promises_out);
typedef int (*FS_FILE_SET_REQUIRED_PROMISES)(struct disk *disk, struct path_part *path, uint64_t promises);

struct filesystem {
    FS_RESOLVE_FUNCTION resolve;
    FS_OPEN_FUNCTION open;
    FS_SEEK_FUNCTION seek;
    FS_READ_FUNCTION read;
    FS_STAT_FUNCTION stat;
    FS_VSTAT_FUNCTION vstat;
    FS_WRITE_FUNCTION write;
    FS_REMOVE_FUNCTION remove;
    FS_CLOSE_FUNCTION close;
    FS_READDIR_FUNCTION readdir;
    FS_CREATE_FUNCTION create;
    FS_MKDIR_FUNCTION mkdir;
    FS_CHMOD_FUNCTION chmod;
    FS_VOLUME_NAME_FUNCTION volume_name;
    FS_VOLUME_UUID_FUNCTION volume_uuid;

    FS_FILE_REQUIRED_PRIVILEGE file_required_privilege;
    FS_FILE_SET_REQUIRED_PRIVILEGE file_set_required_privilege;
    FS_FILE_REQUIRED_PROMISES file_required_promises;
    FS_FILE_SET_REQUIRED_PROMISES file_set_required_promises;

    char name[20];
};

struct file_descriptor_file {
    struct filesystem *filesystem;

    void *private;

    struct disk *disk;
};

struct file_descriptor {
    int index;
    kbool can_close;
    struct file_descriptor_file *open_file;
};

void fs_init();
void dev_init();

FILE_MODE file_get_mode_by_string(const char *str);

struct file_descriptor *file_get_descriptor(struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS], int fd);
struct file_descriptor_file *file_get_descriptor_file(struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS], int fd);

int open(const char *filename, const char *mode_str, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS]);
int addfd(struct file_descriptor_file *fd, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS]);
int seek(int fd, int offset, FILE_SEEK_MODE whence, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS]);
int read(void *ptr, uint32_t size, uint32_t nmemb, int fd, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS]);
int stat(int fd, struct file_stat *stat, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS]);
int vstat(const char *filename, struct file_stat *stat);
int write(const void *ptr, uint32_t size, uint32_t nmemb, int fd, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS]);
int close(int fd, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS]);
char *fgets(char *str, int size, int fd, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS]);
int create(const char *filename);
int mkdir(const char *filename);

int chmod(const char *filename, uint16_t mode);

int getpriv(const char *filename, char *privilege_out);
int setpriv(const char *filename, const char *privilege);
int getprom(const char *filename, uint64_t *promises_out);
int setprom(const char *filename, uint64_t promises);

int remove(const char *filename);

struct dirent readdir(int fd, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS]);

void fs_insert_filesystem(struct filesystem *filesystem);
struct filesystem *fs_resolve(struct disk *disk);

#endif