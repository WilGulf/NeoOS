#include "ramfs.h"

#include "../file.h"
#include "../../disk/disk.h"
#include "../../io/io.h"
#include "../../../include/stdint.h"
#include "../../../include/status.h"
#include "../../../include/util.h"
#include "../../../memory/kheap.h"
#include "../../../syscall/promise.h"

int ramfs_resolve(struct disk *disk);
void *ramfs_open(struct disk *disk, struct path_part *path, FILE_MODE mode);
int ramfs_read(struct disk *disk, void *descriptor, uint64_t size, uint64_t nmemb, char *out_ptr);
int ramfs_stat(struct disk *disk, void *descriptor, struct file_stat *stat);
int ramfs_vstat(struct disk *disk, struct path_part *path, struct file_stat *stat);
int ramfs_seek(struct disk *disk, void *descriptor, uint64_t offset, FILE_SEEK_MODE seek_mode);
int ramfs_write(struct disk *disk, void *private, uint64_t size, uint64_t nmemb, const char *in);
int ramfs_remove(struct disk *disk, struct path_part *path);
int ramfs_close(void *private);
struct dirent ramfs_readdir(struct disk *disk, void *private);
int ramfs_create(struct disk *disk, struct path_part *path);
int ramfs_mkdir(struct disk *disk, struct path_part *path);
int ramfs_chmod(struct disk *disk, struct path_part *path, uint8_t owner, uint8_t group, uint8_t other);

int ramfs_volume_name(void *private, char *name_out, size_t max);
int ramfs_volume_uuid(void *private, uuid_t *uuid_out);

int ramfs_get_file_privilege(struct disk *disk, struct path_part *path, char *privilege_out);
int ramfs_set_file_privilege(struct disk *disk, struct path_part *path, char *privilege);
int ramfs_get_file_promise_needs(struct disk *disk, struct path_part *path, uint64_t *promises_out);
int ramfs_set_file_promise_needs(struct disk *disk, struct path_part *path, uint64_t promises);

struct filesystem ramfs = {
    .resolve = ramfs_resolve,
    .open = ramfs_open,
    .seek = ramfs_seek,
    .read = ramfs_read,
    .stat = ramfs_stat,
    .vstat = ramfs_vstat,
    .write = ramfs_write,
    .remove = ramfs_remove,
    .close = ramfs_close,
    .readdir = ramfs_readdir,
    .create = ramfs_create,
    .mkdir = ramfs_mkdir,
    .chmod = ramfs_chmod,
    .volume_name = ramfs_volume_name,
    .volume_uuid = ramfs_volume_uuid,
    .file_required_privilege = ramfs_get_file_privilege,
    .file_set_required_privilege = ramfs_set_file_privilege,
    .file_required_promises = ramfs_get_file_promise_needs,
    .file_set_required_promises = ramfs_set_file_promise_needs,
};

static struct ramfs_file *ramfs_root;

int ramfs_resolve(struct disk *disk) {
    (void)disk;
    return -ERROR_FS_NOT_US;
}

struct filesystem *ramfs_init() {
    ramfs_root = kzalloc(sizeof(struct ramfs_file));
    strcpy(ramfs_root->name, "root\0");
    
    ramfs_root->type = RAMFILE_TYPE_DIR;
    ramfs_root->privilege_requirement_read = 3;
    ramfs_root->privilege_requirement_write = 1;
    ramfs_root->privilege_requirement_execute = 3;
    ramfs_root->permissions_owner = RAMFS_FLAG_R | RAMFS_FLAG_W | RAMFS_FLAG_X;
    ramfs_root->permissions_group = RAMFS_FLAG_R;
    ramfs_root->permissions_other = RAMFS_FLAG_R;
    ramfs_root->promise_requirement = 0;
    
    strcpy(ramfs.name, "RAMFS");
    return &ramfs;
}

static uint16_t get_mode_from_file(struct ramfs_file *file) {
    uint16_t mode = 0;

    if (file->type == RAMFILE_TYPE_DIR) {
        mode |= S_IFDIR;
    } else {
        mode |= S_IFREG;
    }

    if (file->permissions_owner & RAMFS_FLAG_R) mode |= 0400;
    if (file->permissions_owner & RAMFS_FLAG_W) mode |= 0200;
    if (file->permissions_owner & RAMFS_FLAG_X) mode |= 0100;

    if (file->permissions_group & RAMFS_FLAG_R) mode |= 0040;
    if (file->permissions_group & RAMFS_FLAG_W) mode |= 0020;
    if (file->permissions_group & RAMFS_FLAG_X) mode |= 0010;

    if (file->permissions_other & RAMFS_FLAG_R) mode |= 0004;
    if (file->permissions_other & RAMFS_FLAG_W) mode |= 0002;
    if (file->permissions_other & RAMFS_FLAG_X) mode |= 0001;

    return mode;
}

struct ramfs_file *ramfs_create_file(struct path_part *path) {
    kbool changed = false;

    struct ramfs_file *current = ramfs_root;
    
    while (path && path->part) {
        if (current->type != RAMFILE_TYPE_DIR) {
            return NULL;
        }

        struct ramfs_file *last_sibling = NULL;
        struct ramfs_file *child = current->first_child;
        while (child && strncmp(child->name, path->part, RAMFS_MAX_NAME) != 0) {
            last_sibling = child;
            child = child->sibling;
        }

        if (!child) {
            changed = true;
            if (path->next) {
                return NULL;
            } else {
                struct ramfs_file *new_file = kzalloc(sizeof(struct ramfs_file));
                if (!new_file) {
                    return NULL;
                }

                strncpy(new_file->name, path->part, RAMFS_MAX_NAME);
                new_file->type = RAMFILE_TYPE_INVALID;

                if (last_sibling) {
                    last_sibling->sibling = new_file;
                } else {
                    current->first_child = new_file;
                }

                child = new_file;
            }
        }

        current = child;
        path = path->next;
    }

    if (!changed) {
        return NULL;
    }

    return current;
}

static struct ramfs_file *ramfs_lookup(struct path_part *path) {
    if (!path || !path->part) {
        return ramfs_root;
    }

    struct ramfs_file *current = ramfs_root;
    while (path && path->part) {
        if (current->type != RAMFILE_TYPE_DIR) {
            return NULL;
        }

        struct ramfs_file *child = current->first_child;
        while (child && strncmp(child->name, path->part, RAMFS_MAX_NAME) != 0) {
            child = child->sibling;
        }

        if (!child) {
            return NULL;
        }

        current = child;
        path = path->next;
    }

    return current;
}

static struct ramfs_file *ramfs_lookup_parent(struct path_part *path) {
    struct ramfs_file *parent = NULL;
    struct ramfs_file *current = ramfs_root;

    while (path && path->part) {
        if (current->type != RAMFILE_TYPE_DIR) {
            return NULL;
        }

        struct ramfs_file *child = current->first_child;
        while (child && strncmp(child->name, path->part, RAMFS_MAX_NAME) != 0) {
            child = child->sibling;
        }

        if (!child) {
            return NULL;
        }

        parent = current;
        current = child;
        path = path->next;
    }

    return parent;
}

static int ramfs_remove_file(struct ramfs_file *file) {
    if (!file) {
        return -ERROR_INVALID_ARG;
    }

    if (file->type == RAMFILE_TYPE_DATA) {
        if (file->data) {
            kfree(file->data);
        }

        kfree(file);

        return ALL_OK;
    } else if (file->type == RAMFILE_TYPE_FUNCTIONS) {
        if (file->remove) {
            file->remove(file->private);
        }
        
        kfree(file);
        return ALL_OK;
    } else if (file->type == RAMFILE_TYPE_DIR) {
        struct ramfs_file *child = file->first_child;
        
        while (child) {
            struct ramfs_file *sibling = child->sibling;
            ramfs_remove_file(child);
            child = sibling;
        }

        kfree(file);
    }

    return -ERROR_IO;
}

int kernel_create_function_ramfile(
    const char *path,
    void *priv,
    size_t size,
    FUNCTION_TYPE type,
    FUNCTION_RAMFILE_REMOVE remove_function,
    FUNCTION_RAMFILE_OPEN open_function,
    FUNCTION_RAMFILE_CLOSE close_function,
    FUNCTION_RAMFILE_READ read_function,
    FUNCTION_RAMFILE_WRITE write_function,
    char *privilege_req,
    uint64_t promise_req,
    uint16_t mode,
    kbool hidden
) {
    struct path_root *root_path = parse_path(path);
    if (!root_path || root_path->drive_id != 'D') {
        path_parser_free(root_path);
        return -ERROR_INVALID_ARG;
    }

    struct ramfs_file *file = ramfs_create_file(root_path->first);
    
    path_parser_free(root_path);
    
    if (!file) {
        return -ERROR_IO;
    }

    file->hidden = hidden;
    file->type = RAMFILE_TYPE_FUNCTIONS;
    file->function_type = type;
    file->private = priv;
    file->size = size;
    file->remove = remove_function;
    file->open = open_function;
    file->close = close_function;
    file->read = read_function;
    file->write = write_function;
    file->privilege_requirement_read = privilege_req[0] - '0';
    file->privilege_requirement_write = privilege_req[1] - '0';
    file->privilege_requirement_execute = privilege_req[2] - '0';
    file->promise_requirement = promise_req;

    uint8_t owner = (mode >> 6) & 7;
    uint8_t group = (mode >> 3) & 7;
    uint8_t other = mode & 7;

    file->permissions_owner = owner;
    file->permissions_group = group;
    file->permissions_other = other;
    
    return ALL_OK;
}

int kernel_create_data_ramfile(const char *path, size_t filesize, char *privilege_req, uint64_t promise_req, uint16_t mode, kbool hidden) {
    struct path_root *root_path = parse_path(path);
    if (!root_path || root_path->drive_id != 'D') {
        path_parser_free(root_path);
        return -ERROR_INVALID_ARG;
    }

    struct ramfs_file *file = ramfs_create_file(root_path->first);
    
    path_parser_free(root_path);
    
    if (!file) {
        return -ERROR_IO;
    }

    file->hidden = hidden;
    file->type = RAMFILE_TYPE_DATA;
    
    file->size = filesize;
    file->data = kzalloc(filesize);
    if (!file->data) {
        return -ERROR_NO_MEM;
    }

    file->privilege_requirement_read = privilege_req[0] - '0';
    file->privilege_requirement_write = privilege_req[1] - '0';
    file->privilege_requirement_execute = privilege_req[2] - '0';
    file->promise_requirement = promise_req;

    uint8_t owner = (mode >> 6) & 7;
    uint8_t group = (mode >> 3) & 7;
    uint8_t other = mode & 7;

    file->permissions_owner = owner;
    file->permissions_group = group;
    file->permissions_other = other;
    
    return ALL_OK;    
}

void *kernel_get_data_ramfile_data(const char *path, size_t *size_out) {
    struct path_root *root_path = parse_path(path);
    if (!root_path || root_path->drive_id != 'D') {
        path_parser_free(root_path);
        return NULL;
    }

    struct ramfs_file *file = ramfs_lookup(root_path->first);
    
    path_parser_free(root_path);

    if (file && file->type == RAMFILE_TYPE_DATA && file->data) {
        if (size_out) {
            *size_out = file->size;
        }

        return file->data;
    }

    return NULL;
}

int ramfs_get_file_privilege(struct disk *disk, struct path_part *path, char *privilege_out) {
    (void)disk;

    struct ramfs_file *file = ramfs_lookup(path);
    if (!file) {
        return -ERROR_IO;
    }

    privilege_out[0] = file->privilege_requirement_read + '0';
    privilege_out[1] = file->privilege_requirement_write + '0';
    privilege_out[2] = file->privilege_requirement_execute + '0';
    privilege_out[3] = 0x00;

    return 0;
}

int ramfs_set_file_privilege(struct disk *disk, struct path_part *path, char *privilege) {
    (void)disk;

    struct ramfs_file *file = ramfs_lookup(path);
    if (!file) {
        return -ERROR_IO;
    }

    file->privilege_requirement_read = privilege[0] - '0';
    file->privilege_requirement_write = privilege[1] - '0';
    file->privilege_requirement_execute = privilege[2] - '0';

    return 0;
}

int ramfs_get_file_promise_needs(struct disk *disk, struct path_part *path, uint64_t *promises_out) {
    (void)disk;

    struct ramfs_file *file = ramfs_lookup(path);
    if (!file) {
        return -ERROR_IO;
    }

    *promises_out = file->promise_requirement;
    return 0;
}

int ramfs_set_file_promise_needs(struct disk *disk, struct path_part *path, uint64_t promises) {
    (void)disk;

    struct ramfs_file *file = ramfs_lookup(path);
    if (!file) {
        return -ERROR_IO;
    }

    file->promise_requirement = promises;
    return 0;
}

static int ramfs_free_file_descriptor(struct ramfs_file_descriptor *descriptor) {
    kfree(descriptor);
    return 0;
}

void *ramfs_open(struct disk *disk, struct path_part *path, FILE_MODE mode) {
    (void)disk;

    struct ramfs_file *file = ramfs_lookup(path);
    if (!file) {
        return (void *)-ERROR_BAD_PATH;
    }

    struct ramfs_file_descriptor *desc = kzalloc(sizeof(struct ramfs_file_descriptor));
    if (!desc) {
        return NULL;
    }

    if (file->type == RAMFILE_TYPE_FUNCTIONS && file->open) {
        if (file->open(file->private) < 0) {
            kfree(desc);
            return (void *)-ERROR_IO;
        }
    }

    if (mode == FILE_MODE_APPEND) {
        kfree(desc);
        return NULL;
    }

    desc->file = file;
    desc->mode = mode;
    desc->pos = 0;

    return desc;
}

int ramfs_read(struct disk *disk, void *descriptor, uint64_t size, uint64_t nmemb, char *out_ptr) {
    (void)disk;
    struct ramfs_file_descriptor *desc = (struct ramfs_file_descriptor *)descriptor;
    if (desc->mode != FILE_MODE_READ && desc->mode != FILE_MODE_READWRITE) {
        return -ERROR_IO;
    }
    
    struct ramfs_file *file = desc->file;
    if (!file) {
        return -ERROR_IO;
    }

    if (file->type == RAMFILE_TYPE_DATA) {
        if (!file->data) {
            return -ERROR_IO;
        }

        uint64_t to_read = size * nmemb;
        if (to_read > (file->size - desc->pos)) {
            to_read = (file->size - desc->pos);
        }

        memcpy(out_ptr, file->data + desc->pos, to_read);
        desc->pos += to_read;

        return to_read;
    } else if (file->type == RAMFILE_TYPE_FUNCTIONS) {
        if (!file->read) {
            return -ERROR_IO;
        }

        uint64_t to_read = size * nmemb;

        if (file->function_type == FUNCTION_TYPE_FILE) {
            if (desc->pos >= file->size) {
                return 0;
            }

            if (to_read > (file->size - desc->pos)) {
                to_read = (file->size - desc->pos);
            }   
        }

        int res = file->read(file->private, desc->pos, 1, to_read, out_ptr);
        
        if (res > 0 && file->function_type == FUNCTION_TYPE_FILE) {
            desc->pos += res;
        }

        return res;
    } else {
        return -ERROR_IO;
    }
}

int ramfs_stat(struct disk *disk, void *descriptor, struct file_stat *stat) {
    (void)disk;
    struct ramfs_file_descriptor *desc = (struct ramfs_file_descriptor *)descriptor;
    
    struct ramfs_file *file = desc->file;
    if (!file) {
        return -ERROR_IO;
    }

    uint16_t mode = get_mode_from_file(file);

    stat->uid = file->owner_uid;
    stat->gid = file->owner_gid;
    stat->mode = mode;
    stat->size = file->size;

    return ALL_OK;
}

int ramfs_vstat(struct disk *disk, struct path_part *path, struct file_stat *stat) {
    (void)disk;

    struct ramfs_file *file = ramfs_lookup(path);
    if (!file) {
        return -ERROR_IO;
    }

    uint16_t mode = get_mode_from_file(file);

    stat->uid = file->owner_uid;
    stat->gid = file->owner_gid;
    stat->mode = mode;
    stat->size = file->size;

    return ALL_OK;
}

int ramfs_seek(struct disk *disk, void *descriptor, uint64_t offset, FILE_SEEK_MODE seek_mode) {
    (void)disk;

    struct ramfs_file_descriptor *desc = (struct ramfs_file_descriptor *)descriptor;
    if (!desc->file) {
        return -ERROR_IO;
    }

    struct ramfs_file *file = desc->file;
    if (file->type == RAMFILE_TYPE_FUNCTIONS && file->function_type == FUNCTION_TYPE_STREAM) {
        return -ERROR_IO;
    }

    if (seek_mode == SEEK_SET) {
        desc->pos = offset;
        return ALL_OK;
    }

    if (seek_mode == SEEK_CUR) {
        desc->pos += offset;
        return ALL_OK;
    }

    if (seek_mode == SEEK_END) {
        desc->pos = (desc->file->size + offset);
        return ALL_OK;
    }

    return -ERROR_INVALID_ARG;
}

int ramfs_write(struct disk *disk, void *descriptor, uint64_t size, uint64_t nmemb, const char *in) {
    (void)disk;
    struct ramfs_file_descriptor *desc = (struct ramfs_file_descriptor *)descriptor;
    
    struct ramfs_file *file = desc->file;
    if (!file) {
        return -ERROR_IO;
    }

    if (file->type == RAMFILE_TYPE_DATA) {
        if (!file->data) {
            return -ERROR_IO;
        }

        uint64_t to_write = size * nmemb;
        if (to_write > (file->size - desc->pos)) {
            to_write = (file->size - desc->pos);
        }

        memcpy(file->data + desc->pos, in, to_write);
        desc->pos += to_write;

        return to_write;
    } else if (file->type == RAMFILE_TYPE_FUNCTIONS) {
        if (!file->write) {
            return -ERROR_IO;
        }

        uint64_t to_write = size * nmemb;

        if (file->function_type == FUNCTION_TYPE_FILE) {
            if (desc->pos >= file->size) {
                return 0;
            }

            if (to_write > (file->size - desc->pos)) {
                to_write = (file->size - desc->pos);
            }
        }

        int res = file->write(file->private, desc->pos, 1, to_write, in);

        if (res > 0 && file->function_type == FUNCTION_TYPE_FILE) {
            desc->pos += res;
        }

        return res;
    } else {
        return -ERROR_IO;
    }
}

int ramfs_remove(struct disk *disk, struct path_part *path) {
    (void)disk;

    struct ramfs_file *file = ramfs_lookup(path);
    if (!file) {
        return -ERROR_IO;
    }

    struct ramfs_file *parent = ramfs_lookup_parent(path);
    if (!parent) {
        return -ERROR_IO;
    }
    
    struct ramfs_file *child = parent->first_child;
    if (child == file) {
        parent->first_child = file->sibling;
        ramfs_remove_file(file);
        return ALL_OK;
    }

    while (child) {
        if (child->sibling == file) {
            child->sibling = file->sibling;
        }

        child = child->sibling;
    }

    ramfs_remove_file(file);
    return ALL_OK;
}

int ramfs_close(void *descriptor) {
    struct ramfs_file_descriptor *desc = (struct ramfs_file_descriptor *)descriptor;
    if (!desc) {
        return -ERROR_IO;
    }

    struct ramfs_file *file = desc->file;
    if (!file) {
        return -ERROR_IO;
    }

    ramfs_free_file_descriptor(descriptor);
    
    if (file->type == RAMFILE_TYPE_FUNCTIONS && file->close) {
        file->close(file->private);
    }

    return ALL_OK;
}

int ramfs_volume_name(void *private, char *name_out, size_t max) {
    (void)private;
    strncpy(name_out, "RAMFS", max);
    return 0;
}

int ramfs_volume_uuid(void *private, uuid_t *uuid_out) {
    (void)private;
    memset(uuid_out, 0, sizeof(uuid_t));
    return 0;
}

struct dirent ramfs_readdir(struct disk *disk, void *private) {
    (void)disk;

    struct dirent dirent;
    memset(&dirent, 0, sizeof(dirent));

    struct ramfs_file_descriptor *desc = (struct ramfs_file_descriptor *)private;

    struct ramfs_file *dir = desc->file;
    if (!dir || dir->type != RAMFILE_TYPE_DIR) {
        return dirent;
    }

    int i = 0;
    kbool found = false;
    struct ramfs_file *current = dir->first_child;
    while (current) {
        if (current->hidden) {
            continue;
        }
        
        if (i == desc->pos) {
            found = true;
            break;
        }

        current = current->sibling;
        i++;
    }

    if (!found) {
        return dirent;
    }

    strncpy(dirent.name, current->name, sizeof(dirent.name));

    if (current->type == RAMFILE_TYPE_DIR) {
        dirent.type = DIRENT_TYPE_DIR;
    } else {
        dirent.type = DIRENT_TYPE_FILE;
    }

    desc->pos++;

    return dirent;
}

int ramfs_create(struct disk *disk, struct path_part *path) {
    (void)disk;
    (void)path;
    return -ERROR_IO;
}

int ramfs_mkdir(struct disk *disk, struct path_part *path) {
    (void)disk;
    
    struct ramfs_file *new_dir = ramfs_create_file(path);
    if (!new_dir) {
        return -ERROR_IO;
    }

    new_dir->type = RAMFILE_TYPE_DIR;

    return 0;
}

int ramfs_chmod(struct disk *disk, struct path_part *path, uint8_t owner, uint8_t group, uint8_t other) {
    (void)disk;
    
    struct ramfs_file *file = ramfs_lookup(path);
    if (!file) {
        return -ERROR_BAD_PATH;
    }

    file->permissions_owner = owner;
    file->permissions_group = group;
    file->permissions_other = other;

    return 0;
}