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

#include "file.h"
#include "ramfs/ramfs.h"
#include "neofs/neofs.h"
#include "../disk/disk.h"

#include "../../kernel.h"
#include "../io/io.h"
#include "../../include/util.h"
#include "../../include/status.h"
#include "../../memory/kheap.h"


struct filesystem *filesystems[MAX_FILESYSTEMS];

static struct filesystem **fs_get_free_filesystem() {
    int i = 0;
    for (; i < MAX_FILESYSTEMS; i++) {
        if (filesystems[i] == 0) {
            return &filesystems[i];
        }
    }

    return 0;
}

void fs_insert_filesystem(struct filesystem *filesystem) {
    struct filesystem **fs;
    fs = fs_get_free_filesystem();
    if (!fs) {
        kprintf("Could not insert filesystem\n");
        while (1) {}
    }

    *fs = filesystem;
}

static void fs_static_load() {
    fs_insert_filesystem(neofs_init());
    fs_insert_filesystem(ramfs_init());
}

void fs_init() {
    memset(filesystems, 0, sizeof(filesystems));
    fs_static_load();
}

static int file_free_descriptor(struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS], struct file_descriptor *desc) {
    for (int i = 0; i < MAX_FILE_DESCRIPTORS; i++) {
        if (file_descriptors[i] == desc) {
            if (desc->open_file && desc->can_close) {
                kfree(desc->open_file);
            }

            kfree(desc);
            file_descriptors[i] = NULL;
            return 0;
        }
    }
    
    return -ERROR_IO;
}

static int file_new_descriptor(struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS], struct file_descriptor **desc_out) {
    int res = -ERROR_NO_MEM;
    for (int i = 0; i < MAX_FILE_DESCRIPTORS; i++) {
        if (file_descriptors[i] == 0) {
            struct file_descriptor *desc = kzalloc(sizeof(struct file_descriptor));
            if (!desc) {
                return -ERROR_NO_MEM;
            }

            desc->index = i + 1;
            file_descriptors[i] = desc;
            *desc_out = desc;
            res = 0;
            break;
        }
    }

    return res;
}

struct file_descriptor *file_get_descriptor(struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS], int fd) {
    if (fd <= 0 || fd > MAX_FILE_DESCRIPTORS) {
        return 0;
    }

    int i = fd - 1;
    return file_descriptors[i];
}

struct file_descriptor_file *file_get_descriptor_file(struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS], int fd) {
    if (fd <= 0 || fd > MAX_FILE_DESCRIPTORS) {
        return 0;
    }

    int i = fd - 1;
    return file_descriptors[i]->open_file;
}

struct filesystem *fs_resolve(struct disk *disk) {
    struct filesystem *fs = 0;
    for (int i = 0; i < MAX_FILESYSTEMS; i++) {
        if (filesystems[i] && filesystems[i]->resolve(disk) == 0) {
            fs = filesystems[i];
            break;
        }
    }

    return fs;
}

FILE_MODE file_get_mode_by_string(const char *str) {
    FILE_MODE mode = FILE_MODE_INVALID;

    if (strncmp(str, "r", 1) == 0) {
        mode = FILE_MODE_READ;
    } else if (strncmp(str, "w+", 2) == 0) {
        mode = FILE_MODE_READWRITE;
    } else if (strncmp(str, "w", 1) == 0) {
        mode = FILE_MODE_WRITE;
    } else if (strncmp(str, "a", 1) == 0) {
        mode = FILE_MODE_APPEND;
    }

    return mode;
}

int open(const char *filename, const char *mode_str, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS]) {    
    int res = 0;
    struct disk *disk = 0;
    FILE_MODE mode = FILE_MODE_INVALID;
    void *descriptor_private_data = 0;
    struct file_descriptor *desc = 0;
    struct file_descriptor_file *desc_of = kzalloc(sizeof(struct file_descriptor_file));
    if (!desc_of) {
        res = -ERROR_NO_MEM;
        goto out;
    }

    struct path_root *root_path = parse_path(filename);
    if (!root_path) {
        res = -ERROR_INVALID_ARG;
        goto out;
    }

    disk = disk_get(root_path->drive_id);
    if (!disk) {
        res = -ERROR_IO;
        goto out;
    }

    if (!disk->filesystem) {
        res = -ERROR_IO;
        goto out;
    }

    mode = file_get_mode_by_string(mode_str);
    if (mode == FILE_MODE_INVALID) {
        res = -ERROR_INVALID_ARG;
        goto out;
    }

    descriptor_private_data = disk->filesystem->open(disk, root_path->first, mode);
    if (!descriptor_private_data) {
        goto out;
    }

    if (ISERR(descriptor_private_data)) {
        res = ERROR_I(descriptor_private_data);
        descriptor_private_data = NULL;
        goto out;
    }

    res = file_new_descriptor(file_descriptors, &desc);
    if (res < 0) {
        goto out;
    }

    desc_of->filesystem = disk->filesystem;
    desc_of->private = descriptor_private_data;
    desc_of->disk = disk;
    desc->open_file = desc_of;
    desc->can_close = true;
    res = desc->index;

out:
    if (root_path) {
        path_parser_free(root_path);
        root_path = NULL;
    }

    if (res < 0) {
        if (descriptor_private_data && disk) {
            disk->filesystem->close(descriptor_private_data);
            descriptor_private_data = NULL;
        }

        if (desc_of) {
            kfree(desc_of);
            desc_of = NULL;
        }
        
        if (desc) {
            file_free_descriptor(file_descriptors, desc);
            desc = NULL;
        }

        return 0;
    }

    return res;
}

int addfd(struct file_descriptor_file *fd, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS]) {
    int res = 0;
    struct file_descriptor *desc = 0;

    res = file_new_descriptor(file_descriptors, &desc);
    if (res < 0) {
        goto out;
    }

    desc->open_file = fd;
    desc->can_close = false;
    res = desc->index;

out:
    if (res < 0) {
        if (desc) {
            file_free_descriptor(file_descriptors, desc);
            desc = NULL;
        }

        return 0;
    }

    return res;
}

int seek(int fd, int offset, FILE_SEEK_MODE whence, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS]) {
    int res = 0;
    struct file_descriptor *desc = file_get_descriptor(file_descriptors, fd);
    if (!desc) {
        res = -ERROR_IO;
        goto out;
    }

    res = desc->open_file->filesystem->seek(desc->open_file->disk, desc->open_file->private, offset, whence);
out:
    return res;
}
 
int read(void *ptr, uint32_t size, uint32_t nmemb, int fd, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS]) {
    int res = 0;
    if (size == 0 || nmemb == 0 || fd < 1) {
        res = -ERROR_INVALID_ARG;
        goto out;
    }

    struct file_descriptor *desc = file_get_descriptor(file_descriptors, fd);
    if (!desc) {
        res = -ERROR_INVALID_ARG;
        goto out;
    }

    res = desc->open_file->filesystem->read(desc->open_file->disk, desc->open_file->private, size, nmemb, (char *)ptr);
out:
    return res;
}

int stat(int fd, struct file_stat *stat, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS]) {
    int res = 0;
    struct file_descriptor *desc = file_get_descriptor(file_descriptors, fd);
    if (!desc) {
        res = -ERROR_IO;
        goto out;
    }

    res = desc->open_file->filesystem->stat(desc->open_file->disk, desc->open_file->private, stat);
out:
    return res;
}

int vstat(const char *filename, struct file_stat *stat) {
    struct disk *disk = 0;

    struct path_root *root_path = parse_path(filename);
    if (!root_path) {
        return -ERROR_INVALID_ARG;
    }

    disk = disk_get(root_path->drive_id);
    if (!disk) {
        path_parser_free(root_path);
        return -ERROR_IO;
    }

    if (!disk->filesystem) {
        path_parser_free(root_path);
        return -ERROR_IO;
    }
    
    int res = disk->filesystem->vstat(disk, root_path->first, stat);

    path_parser_free(root_path);

    return res;
}

int write(const void *ptr, uint32_t size, uint32_t nmemb, int fd, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS]) {
    int res = 0;
    if (size == 0 || nmemb == 0 || fd <= 0) {
        kprintf("no arg wrong\n");
        res = -ERROR_INVALID_ARG;
        goto out;
    }

    struct file_descriptor *desc = file_get_descriptor(file_descriptors, fd);
    if (!desc) {
        kprintf("no file desc\n");
        res = -ERROR_INVALID_ARG;
        goto out;
    }

    res = desc->open_file->filesystem->write(desc->open_file->disk, desc->open_file->private, size, nmemb, ptr);

out:
    return res;
}

int remove(const char *filename) {
    int res = 0;
    struct disk *disk = 0;

    struct path_root *root_path = parse_path(filename);
    if (!root_path) {
        return -ERROR_INVALID_ARG;
    }

    if (!root_path->first) {
        path_parser_free(root_path);
        return -ERROR_INVALID_ARG;
    }

    disk = disk_get(root_path->drive_id);
    if (!disk) {
        path_parser_free(root_path);
        return -ERROR_IO;
    }

    if (!disk->filesystem) {
        path_parser_free(root_path);
        return -ERROR_IO;
    }
    
    res = disk->filesystem->remove(disk, root_path->first);

    path_parser_free(root_path);
    return res;
}

int close(int fd, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS]) {
    int res = 0;
    struct file_descriptor *desc = file_get_descriptor(file_descriptors, fd);
    if (!desc) {
        res = -ERROR_IO;
        goto out;
    }

    if (desc->can_close) {
        res = desc->open_file->filesystem->close(desc->open_file->private);
        desc->open_file->private = NULL;
    }

    file_free_descriptor(file_descriptors, desc);
out:
    return res;
}

struct dirent readdir(int fd, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS]) {
    struct dirent dirent;
    dirent.name[0] = 0x00;
    dirent.type = 0;

    struct file_descriptor *desc = file_get_descriptor(file_descriptors, fd);
    if (!desc) {
        return dirent;
    }

    dirent = desc->open_file->filesystem->readdir(desc->open_file->disk, desc->open_file->private);
    return dirent;
}

char *fgets(char *str, int size, int fd, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS]) {
    if (!str || size <= 1) {
        return 0;
    }

    int i = 0;
    while (i < size - 1) {
        char c;
        
        if (read(&c, 1, 1, fd, file_descriptors) != 1) {
            if (i == 0) {
                return 0;
            }

            break;
        }

        str[i++] = c;

        if (c == '\n') {
            break;
        }
    }

    str[i] = '\0';
    return str;
}

int create(const char *filename) {
    int res = 0;
    struct disk *disk = 0;

    struct path_root *root_path = parse_path(filename);
    if (!root_path) {
        return -ERROR_INVALID_ARG;
    }

    if (!root_path->first) {
        path_parser_free(root_path);
        return -ERROR_INVALID_ARG;
    }

    disk = disk_get(root_path->drive_id);
    if (!disk) {
        path_parser_free(root_path);
        return -ERROR_IO;
    }

    if (!disk->filesystem) {
        path_parser_free(root_path);
        return -ERROR_IO;
    }
    
    res = disk->filesystem->create(disk, root_path->first);

    path_parser_free(root_path);
    return res;
}

int mkdir(const char *filename) {
    int res = 0;
    struct disk *disk = 0;

    struct path_root *root_path = parse_path(filename);
    if (!root_path) {
        return -ERROR_INVALID_ARG;
    }

    if (!root_path->first) {
        path_parser_free(root_path);
        return -ERROR_INVALID_ARG;
    }

    disk = disk_get(root_path->drive_id);
    if (!disk) {
        path_parser_free(root_path);
        return -ERROR_IO;
    }

    if (!disk->filesystem) {
        path_parser_free(root_path);
        return -ERROR_IO;
    }
    
    res = disk->filesystem->mkdir(disk, root_path->first);

    path_parser_free(root_path);
    return res;
}

int getpriv(const char *filename, char *privilege_out) {
    struct disk *disk = NULL;

    struct path_root *root_path = parse_path(filename);
    if (!root_path) {
        return -ERROR_INVALID_ARG;
    }

    disk = disk_get(root_path->drive_id);
    if (!disk) {
        path_parser_free(root_path);
        return -ERROR_IO;
    }

    if (!disk->filesystem) {
        path_parser_free(root_path);
        return -ERROR_IO;
    }
    
    int res = disk->filesystem->file_required_privilege(disk, root_path->first, privilege_out);

    path_parser_free(root_path);
    return res;
}

int setpriv(const char *filename, const char *privilege) {
    struct disk *disk = NULL;

    struct path_root *root_path = parse_path(filename);
    if (!root_path) {
        return -ERROR_INVALID_ARG;
    }

    disk = disk_get(root_path->drive_id);
    if (!disk) {
        path_parser_free(root_path);
        return -ERROR_IO;
    }

    if (!disk->filesystem) {
        path_parser_free(root_path);
        return -ERROR_IO;
    }
    
    int res = disk->filesystem->file_set_required_privilege(disk, root_path->first, privilege);

    path_parser_free(root_path);
    return res;
}

int getprom(const char *filename, uint64_t *promises_out) {
    struct disk *disk = NULL;

    struct path_root *root_path = parse_path(filename);
    if (!root_path) {
        return -ERROR_INVALID_ARG;
    }

    disk = disk_get(root_path->drive_id);
    if (!disk) {
        path_parser_free(root_path);
        return -ERROR_IO;
    }

    if (!disk->filesystem) {
        path_parser_free(root_path);
        return -ERROR_IO;
    }
    
    int res = disk->filesystem->file_required_promises(disk, root_path->first, promises_out);

    path_parser_free(root_path);
    return res;
}

int setprom(const char *filename, uint64_t promises) {
    struct disk *disk = NULL;

    struct path_root *root_path = parse_path(filename);
    if (!root_path) {
        return -ERROR_INVALID_ARG;
    }

    disk = disk_get(root_path->drive_id);
    if (!disk) {
        path_parser_free(root_path);
        return -ERROR_IO;
    }

    if (!disk->filesystem) {
        path_parser_free(root_path);
        return -ERROR_IO;
    }
    
    int res = disk->filesystem->file_set_required_promises(disk, root_path->first, promises);

    path_parser_free(root_path);
    return res;
}

int chmod(const char *filename, uint16_t mode) {
    struct disk *disk = NULL;

    struct path_root *root_path = parse_path(filename);
    if (!root_path) {
        path_parser_free(root_path);
        return -ERROR_INVALID_ARG;
    }

    disk = disk_get(root_path->drive_id);
    if (!disk) {
        path_parser_free(root_path);
        return -ERROR_IO;
    }

    if (!disk->filesystem) {
        path_parser_free(root_path);
        return -ERROR_IO;
    }

    uint8_t owner = (mode >> 6) & 7;
    uint8_t group = (mode >> 3) & 7;
    uint8_t other = mode & 7;
    
    int res = disk->filesystem->chmod(disk, root_path->first, owner, group, other);

    path_parser_free(root_path);
    return res;
}