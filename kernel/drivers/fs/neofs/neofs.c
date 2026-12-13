#include "neofs.h"

#include "../file.h"
#include "../../disk/disk_streamer.h"

#include "../../io/io.h"

#include "../../../include/stdint.h"
#include "../../../include/status.h"
#include "../../../include/util.h"
#include "../../../memory/kheap.h"

struct master_block {
    uint64_t magic;
    uint64_t block_size;
    uint64_t bitmap_meta_block;

    uint64_t first_block;
    uint64_t block_count;

    uint8_t uuid[16];
    char volume_name[11];
} __attribute__((packed));

struct meta_block {
    char filename[8];
    char ext[3];

    uint8_t is_dir;
    uint64_t size;

    uint64_t start;
    uint64_t next;
    uint64_t parent;

    // OS
    uint8_t required_privilege_read;
    uint8_t required_privilege_write;
    uint8_t required_privilege_execute;
    uint64_t required_promises;

    uint32_t owner_pid;
    uint32_t owner_uid;
    uint32_t owner_gid;

    uint8_t permissions_owner;
    uint8_t permissions_group;
    uint8_t permissions_other;
} __attribute__((packed));

struct block {
    uint64_t next;
} __attribute__((packed));

#define NEOFS_MAGIC 0x4E454F46

#define MAX_PATH 256

#define BLOCK_DATA_OFFSET sizeof(struct block)

#define BLOCK_STATUS_FREE 0x00
#define BLOCK_STATUS_USED 0x01

#define FLAG_X 0b00000001
#define FLAG_W 0b00000010
#define FLAG_R 0b00000100
#define FLAG_4 0b00001000
#define FLAG_5 0b00010000
#define FLAG_6 0b00100000
#define FLAG_7 0b01000000
#define FLAG_8 0b10000000


struct neofs_private {
    struct master_block master_block;

    uint64_t BLOCK_SIZE;
    uint64_t DATA_SIZE;

    struct disk_stream *stream;

    char volume_name[11];
};

struct neofs_file_descriptor {
    int meta_block;
    FILE_MODE mode;
    FILE_TYPE type;
    uint64_t pos;
};

int neofs_resolve(struct disk *disk);
int neofs_seek(struct disk *disk, void *private, uint64_t offset, FILE_SEEK_MODE seek_mode);
void *neofs_open(struct disk *disk, struct path_part *path, FILE_MODE mode);
int neofs_read(struct disk *disk, void *descriptor, uint64_t size, uint64_t nmemb, char *out_ptr);
int neofs_stat(struct disk *disk, void *private, struct file_stat *stat);
int neofs_vstat(struct disk *disk, struct path_part *path, struct file_stat *stat);
int neofs_write(struct disk *disk, void *private, uint64_t size, uint64_t nmemb, const char *in);
int neofs_remove(struct disk *disk, struct path_part *path);
int neofs_close(void *private);
struct dirent neofs_readdir(struct disk *disk, void *private);
int neofs_create(struct disk *disk, struct path_part *path);
int neofs_mkdir(struct disk *disk, struct path_part *path);
int neofs_chmod(struct disk *disk, struct path_part *path, uint8_t owner, uint8_t group, uint8_t other);

int neofs_volume_name(void *private, char *name_out, size_t max);
int neofs_volume_uuid(void *private, uuid_t *uuid_out);

int neofs_get_required_privilege(struct disk *disk, struct path_part *path, char *privilege_out);
int neofs_set_required_privilege(struct disk *disk, struct path_part *path, char *privilege);
int neofs_get_required_promises(struct disk *disk, struct path_part *path, uint64_t *promises_out);
int neofs_set_required_promises(struct disk *disk, struct path_part *path, uint64_t promises);

struct filesystem neofs = {
    .resolve = neofs_resolve,
    .open = neofs_open,
    .seek = neofs_seek,
    .read = neofs_read,
    .stat = neofs_stat,
    .vstat = neofs_vstat,
    .write = neofs_write,
    .remove = neofs_remove,
    .close = neofs_close,
    .readdir = neofs_readdir,
    .create = neofs_create,
    .mkdir = neofs_mkdir,
    .chmod = neofs_chmod,
    .volume_name = neofs_volume_name,
    .volume_uuid = neofs_volume_uuid,
    .file_required_privilege = neofs_get_required_privilege,
    .file_set_required_privilege = neofs_set_required_privilege,
    .file_required_promises = neofs_get_required_promises,
    .file_set_required_promises = neofs_set_required_promises,
};

int read_file(uint64_t file_meta_block_n, void *out, struct disk *disk);
int write_file(uint64_t file_meta_block_n, void *in, uint64_t total, struct disk *disk);

struct filesystem *neofs_init() {
    strcpy(neofs.name, "NEOFS");
    return &neofs;
}

static uint16_t get_mode_from_meta(struct meta_block *meta) {
    uint16_t mode = 0;

    if (meta->is_dir) {
        mode |= S_IFDIR;
    } else {
        mode |= S_IFREG;
    }

    if (meta->permissions_owner & FLAG_R) mode |= 0400;
    if (meta->permissions_owner & FLAG_W) mode |= 0200;
    if (meta->permissions_owner & FLAG_X) mode |= 0100;

    if (meta->permissions_group & FLAG_R) mode |= 0040;
    if (meta->permissions_group & FLAG_W) mode |= 0020;
    if (meta->permissions_group & FLAG_X) mode |= 0010;

    if (meta->permissions_other & FLAG_R) mode |= 0004;
    if (meta->permissions_other & FLAG_W) mode |= 0002;
    if (meta->permissions_other & FLAG_X) mode |= 0001;

    return mode;
}

static void neofs_init_private(struct disk *disk, struct neofs_private *private) {
    memset(private, 0, sizeof(struct neofs_private));
    private->stream = disk_streamer_new(disk->id);
}

static int block_is_valid(uint64_t block, struct disk *disk) {
    struct neofs_private *private = disk->fs_private;
    return block < private->master_block.block_count;
}

static int neofs_read_block(struct disk *disk, uint64_t block, uint64_t size, void *out) {
    if (!block_is_valid(block, disk))
        return -1;
        
    struct neofs_private *private = disk->fs_private;

    if (disk_streamer_seek(private->stream, block * private->BLOCK_SIZE) != ALL_OK) {
        return -ERROR_IO;
    }

    return disk_streamer_read(private->stream, out, size);
}

static int neofs_read_block_data(struct disk *disk, uint64_t block, uint64_t size, void *out) {
    if (!block_is_valid(block, disk))
        return -1;

    struct neofs_private *private = disk->fs_private;

    if (disk_streamer_seek(private->stream, (block * private->BLOCK_SIZE) + BLOCK_DATA_OFFSET) != ALL_OK) {
        return -ERROR_IO;
    }

    return disk_streamer_read(private->stream, out, size);
}

static int neofs_write_block(struct disk *disk, uint64_t block, uint64_t size, void *in) {
    if (!block_is_valid(block, disk))
        return -1;

    struct neofs_private *private = disk->fs_private;

    if (disk_streamer_seek(private->stream, block * private->BLOCK_SIZE) != ALL_OK) {
        return -ERROR_IO;
    }

    int res = disk_streamer_write(private->stream, in, size);

    return res;
}

static int get_master_block(struct master_block *out, struct disk *disk) {
    struct neofs_private *private = disk->fs_private;

    if (disk_streamer_seek(private->stream, 0) != ALL_OK) {
        return -ERROR_IO;
    }

    return disk_streamer_read(private->stream, out, sizeof(struct master_block));
}

static int get_meta_block(uint64_t block, struct meta_block *out, struct disk *disk) {
    if (!block_is_valid(block, disk))
        return -1;

    return neofs_read_block(disk, block, sizeof(struct meta_block), out);
}

static int get_block(uint64_t block, struct block *out, struct disk *disk) {
    if (!block_is_valid(block, disk))
        return -1;

    return neofs_read_block(disk, block, sizeof(struct block), out);
}

static int get_free_block(uint64_t start, struct disk *disk) {
    struct neofs_private *private = disk->fs_private;
    struct meta_block bitmap;
    if (get_meta_block(private->master_block.bitmap_meta_block, &bitmap, disk) < 0)
        return -1;

    unsigned char *buffer = kzalloc(bitmap.size);
    if (!buffer) {
        return -ERROR_NO_MEM;
    }
    read_file(private->master_block.bitmap_meta_block, buffer, disk);

    for (uint64_t bit = start; bit < private->master_block.block_count; bit++) {
        unsigned char mask = 1 << (bit % 8);
        if (!(buffer[bit / 8] & mask)) {
            kfree(buffer);
            if (!block_is_valid(bit, disk))
                return -1;

            return bit;
        }
    }

    kfree(buffer);

    return -1;
}

int set_block_on_bitmap(uint64_t block, kbool state, struct disk *disk) {
    if (!block_is_valid(block, disk))
        return -1;
        
    struct neofs_private *private = disk->fs_private;
    struct meta_block bitmap;
    if (get_meta_block(private->master_block.bitmap_meta_block, &bitmap, disk) < 0)
        return -1;

    unsigned char *buffer = kzalloc(bitmap.size);
    if (!buffer) {
        return -ERROR_NO_MEM;
    }
    read_file(private->master_block.bitmap_meta_block, buffer, disk);

    unsigned char mask = 1 << (block % 8);
    if (state) {
        buffer[block / 8] |= mask;
    } else {
        buffer[block / 8] &= ~mask;
    }

    write_file(private->master_block.bitmap_meta_block, buffer, bitmap.size, disk);

    kfree(buffer);

    return 0;
}

static uint64_t get_next_block(uint64_t block, struct disk *disk) {
    struct block read_block;
    if (get_block(block, &read_block, disk) < 0)
        return -1;

    return read_block.next;
}

static int remove_meta_block(uint64_t block, struct disk *disk) {
    struct meta_block empty_block;
    memset(&empty_block, 0, sizeof(empty_block));

    neofs_write_block(disk, block, sizeof(empty_block), &empty_block);
    set_block_on_bitmap(block, false, disk);
    return 0;
}

static int remove_block(uint64_t block, struct disk *disk) {
    struct block empty_block;
    memset(&empty_block, 0, sizeof(empty_block));

    neofs_write_block(disk, block, sizeof(empty_block), &empty_block);
    set_block_on_bitmap(block, false, disk);
    return 0;
}

int neofs_resolve(struct disk *disk) {
    int res = 0;
    struct neofs_private *private = kzalloc(sizeof(struct neofs_private));
    neofs_init_private(disk, private);

    disk->fs_private = private;
    disk->filesystem = &neofs;

    struct master_block master_block;
    if (get_master_block(&master_block, disk) < 0) {
        res = -1;
        goto out;
    }
    
    if (master_block.magic != NEOFS_MAGIC) {
        res = -ERROR_IO;
        goto out;
    }

    if (!master_block.block_count) {
        res = -ERROR_IO;
        goto out;
    }

    if (master_block.block_size < sizeof(struct meta_block)) {
        res = -ERROR_IO;
        goto out;
    }

    if (!master_block.block_size) {
        res = -ERROR_IO;
        goto out;
    }

    if (!master_block.first_block) {
        res = -ERROR_IO;
        goto out;
    }

    if (master_block.first_block > master_block.block_count) {
        res = -ERROR_IO;
        goto out;
    }

    private->master_block = master_block;
    private->BLOCK_SIZE = master_block.block_size;
    private->DATA_SIZE = master_block.block_size - sizeof(struct block);
    strcpy(private->volume_name, master_block.volume_name);

out:
    if (res < 0) {
        kfree(private);
        disk->fs_private = 0;
    }

    return res;
}

static int create_meta_block(uint64_t parent, kbool is_dir, const char *name, struct disk *disk) {
    int new_block_n = get_free_block(1, disk);
    if (new_block_n < 0) {
        return -1;
    }

    struct meta_block new_block;
    memset(new_block.filename, 0, sizeof(new_block.filename));
    memset(new_block.ext, 0, sizeof(new_block.ext));

    char buffer[strlen(name) + 1];
    strcpy(buffer, name);
    char *dot = strchr(buffer, '.');
    if (dot != 0) {
        *dot = '\0';

        char *ext = dot + 1;
        size_t ext_len = (strlen(ext) > sizeof(new_block.ext)) ? sizeof(new_block.ext) : strlen(ext);
        strncpy(new_block.ext, ext, ext_len);
    }

    char *filename = buffer;
    size_t filename_len = (strlen(filename) > sizeof(new_block.filename)) ? sizeof(new_block.filename) : strlen(filename);
    strncpy(new_block.filename, filename, filename_len);

    new_block.is_dir = is_dir;
    new_block.next = 0;
    new_block.parent = parent;
    new_block.size = 0;
    new_block.start = 0;
    new_block.permissions_owner = FLAG_R | FLAG_W;

    neofs_write_block(disk, new_block_n, sizeof(new_block), &new_block);

    struct meta_block parent_block;
    if (get_meta_block(parent, &parent_block, disk) < 0)
        return -1;
    
    if (!parent_block.start) {
        parent_block.start = new_block_n;
        neofs_write_block(disk, parent, sizeof(parent_block), &parent_block);
    } else {
        struct meta_block child_block;
        if (get_meta_block(parent_block.start, &child_block, disk) < 0)
            return -1;

        int prev_child_block_n = parent_block.start;
        while (child_block.next) {
            prev_child_block_n = child_block.next;
            if (get_meta_block(child_block.next, &child_block, disk) < 0)
                return -1;
        }

        if (get_meta_block(prev_child_block_n, &child_block, disk) < 0)
            return -1;

        child_block.next = new_block_n;
        neofs_write_block(disk, prev_child_block_n, sizeof(child_block), &child_block);
    }

    set_block_on_bitmap(new_block_n, true, disk);
    return new_block_n;
}

static int name_matches(struct meta_block *meta_block, const char *part) {
    char buffer[strlen(part) + 1];
    strcpy(buffer, part);

    char *dot = strchr(buffer, '.');
    if (dot != 0) {
        *dot = '\0';

        char *filename = buffer;
        char *ext = dot + 1;

        if (strncmp(filename, meta_block->filename, sizeof(meta_block->filename))) {
            return false;
        }
        if (strncmp(ext, meta_block->ext, sizeof(meta_block->ext))) {
            return false;
        }

        return true;
    } else {
        if (strncmp(buffer, meta_block->filename, sizeof(meta_block->filename))) {
            return false;
        }

        return true;
    }
}

int read_file(uint64_t file_meta_block_n, void *out, struct disk *disk) {
    struct neofs_private *private = disk->fs_private;
    
    struct meta_block file_meta_block;
    if (get_meta_block(file_meta_block_n, &file_meta_block, disk) < 0)
        return -1;

    int block = file_meta_block.start;
    size_t remaining = file_meta_block.size;
    int total_to_read = 0;

    while (block && remaining > 0) {
        size_t to_read = (remaining > private->DATA_SIZE) ? private->DATA_SIZE : remaining;
        char buffer[private->DATA_SIZE];
        int res = neofs_read_block_data(disk, block, sizeof(buffer), buffer);
        memcpy(out, buffer, to_read);

        out += to_read;
        remaining -= to_read;
        total_to_read += to_read;
        block = get_next_block(block, disk);;
    }

    return total_to_read;
}

int write_file(uint64_t file_meta_block_n, void *in, uint64_t total, struct disk *disk) {
    struct meta_block file_meta_block;
    if (get_meta_block(file_meta_block_n, &file_meta_block, disk) < 0)
        return -1;

    struct neofs_private *private = disk->fs_private;

    int block = file_meta_block.start;
    if (!block) {
        int new_block_n = get_free_block(1, disk);
        if (new_block_n < 0) {
            return -1;
        }

        struct block new_block;
        /*new_block.status = BLOCK_STATUS_USED;*/set_block_on_bitmap(new_block_n, true, disk);
        new_block.next = 0;
        neofs_write_block(disk, new_block_n, sizeof(new_block), &new_block);

        file_meta_block.start = new_block_n;
        neofs_write_block(disk, file_meta_block_n, sizeof(file_meta_block), &file_meta_block);
        block = file_meta_block.start;
    }

    int blocks_written = 0;

    int blocks_needed = total / private->DATA_SIZE;
    if (total % private->DATA_SIZE) {
        blocks_needed++;
    }

    int curr = block;
    int prev = curr;
    int blocks_allocated = 1;
    while (blocks_allocated < blocks_needed) {
        curr = get_next_block(curr, disk);
        if (!curr) {
            int new_block_n = get_free_block(1, disk);
            if (new_block_n < 0) {
                return -1;
            }

            struct block new_block;
            set_block_on_bitmap(new_block_n, true, disk);
            new_block.next = 0;
            neofs_write_block(disk, new_block_n, sizeof(new_block), &new_block);

            struct block prev_block;
            if (get_block(prev, &prev_block, disk) < 0)
                return -1;

            prev_block.next = new_block_n;
            curr = new_block_n;
            neofs_write_block(disk, prev, sizeof(prev_block), &prev_block);
        }

        prev = curr;
        blocks_allocated++;
    }

    size_t remaining = total;
    curr = block;
    while (curr) {
        char buffer[private->BLOCK_SIZE];
        struct block curr_block;
        if (get_block(curr, &curr_block, disk) < 0)
            return -1;

        memset(buffer, 0, sizeof(buffer));
        memcpy(&buffer, &curr_block, sizeof(curr_block));

        size_t to_copy = (remaining > private->DATA_SIZE) ? private->DATA_SIZE : remaining;
        memcpy(buffer + sizeof(curr_block), in, to_copy);
        neofs_write_block(disk, curr, private->BLOCK_SIZE, buffer);
        curr = curr_block.next;
        in += to_copy;
        remaining -= to_copy;
        blocks_written++;
    }

    file_meta_block.size = total;
    neofs_write_block(disk, file_meta_block_n, sizeof(file_meta_block), &file_meta_block);

    return total;
}

static int neofs_get_path_meta_block(struct path_part *path_part, kbool allow_creation, struct disk *disk) {
    int res = 0;

    struct master_block master_block;
    if (get_master_block(&master_block, disk) < 0)
        return -1;

    if (!path_part || !path_part->part) {
        return master_block.first_block;
    }
    
    struct meta_block root;
    if (get_meta_block(master_block.first_block, &root, disk) < 0)
        return -1;
    
    struct meta_block curr;
    struct meta_block dir;

    int dir_n = master_block.first_block; // Dir being searched
    int curr_n = root.start; // Inspected file in dir

    if (get_meta_block(master_block.first_block, &dir, disk) < 0)
        return -1;

    if (dir.start) {
        curr_n = dir.start;
        if (get_meta_block(curr_n, &curr, disk) < 0)
            return -1;
    }

    while (path_part->part) {
        kbool found = false;
        while (1) {
            if (!dir.start) {
                break;
            }

            if (name_matches(&curr, path_part->part)) {
                found = true;
                break;
            }

            if (!curr.next) {
                break;
            }

            curr_n = curr.next;
            if (get_meta_block(curr_n, &curr, disk) < 0)
                return -1;
        }

        if (found && path_part->next) {
            if (!curr.is_dir) {
                res = -1;
                goto out;
            }

            dir_n = curr_n; // Jump into new dir
            if (get_meta_block(dir_n, &dir, disk) < 0)
                return -1;

            curr_n = dir.start; // Start next search on first child in new dir
            if (curr_n) {
                if (get_meta_block(curr_n, &curr, disk) < 0)
                    return -1;
            }

            path_part = path_part->next; // Go to the next path_part
            continue;
        }

        if (found && !path_part->next) {
            res = curr_n; // File found
            goto out;
        }

        if (!found && path_part->next) {
            if (!allow_creation) {
                res = -1;
                goto out;
            }

            int new_dir = create_meta_block(dir_n, true, path_part->part, disk);
            
            dir_n = new_dir;
            if (get_meta_block(dir_n, &dir, disk) < 0)
                return -1;

            curr_n = dir.start;
            path_part = path_part->next;
            continue;
        }

        if (!found && !path_part->next) {
            if (!allow_creation) {
                res = -1;
                goto out;
            }

            int new_file = create_meta_block(dir_n, false, path_part->part, disk);
            res = new_file;
            goto out;
        }
    }

out:
    return res;
}

int neofs_get_required_privilege(struct disk *disk, struct path_part *path, char *privilege_out) {
    int res = 0;

    if (!privilege_out) {
        return -ERROR_INVALID_ARG;
    }

    int meta_block_n = neofs_get_path_meta_block(path, false, disk);
    if (meta_block_n < 0) {
        res = -ERROR_IO;
        goto out;
    }

    struct meta_block meta_block;
    if (get_meta_block(meta_block_n, &meta_block, disk) < 0) {
        res = -1;
        goto out;
    }

    privilege_out[0] = meta_block.required_privilege_read + '0';
    privilege_out[1] = meta_block.required_privilege_write + '0';
    privilege_out[2] = meta_block.required_privilege_execute + '0';
    privilege_out[3] = 0x00;

out:
    return res;
}

int neofs_set_required_privilege(struct disk *disk, struct path_part *path, char *privilege) {
    int res = 0;

    int meta_block_n = neofs_get_path_meta_block(path, false, disk);
    if (meta_block_n < 0) {
        res = -ERROR_IO;
        goto out;
    }

    struct meta_block meta_block;
    if (get_meta_block(meta_block_n, &meta_block, disk) < 0) {
        res = -1;
        goto out;
    }

    meta_block.required_privilege_read = privilege[0] - '0';
    meta_block.required_privilege_write = privilege[1] - '0';
    meta_block.required_privilege_execute = privilege[2] - '0';
    
    neofs_write_block(disk, meta_block_n, sizeof(meta_block), &meta_block);

out:
    return res;
}

int neofs_get_required_promises(struct disk *disk, struct path_part *path, uint64_t *promises_out) {
    int res = 0;

    int meta_block_n = neofs_get_path_meta_block(path, false, disk);
    if (meta_block_n < 0) {
        res = -ERROR_IO;
        goto out;
    }

    struct meta_block meta_block;
    if (get_meta_block(meta_block_n, &meta_block, disk) < 0) {
        res = -1;
        goto out;
    }

    *promises_out = meta_block.required_promises;

out:
    return res;
}

int neofs_set_required_promises(struct disk *disk, struct path_part *path, uint64_t promises) {
    int res = 0;

    int meta_block_n = neofs_get_path_meta_block(path, false, disk);
    if (meta_block_n < 0) {
        res = -ERROR_IO;
        goto out;
    }

    struct meta_block meta_block;
    if (get_meta_block(meta_block_n, &meta_block, disk) < 0) {
        res = -1;
        goto out;
    }

    meta_block.required_promises = promises;
    neofs_write_block(disk, meta_block_n, sizeof(meta_block), &meta_block);

out:
    return res;
}
   
int neofs_seek(struct disk *disk, void *private, uint64_t offset, FILE_SEEK_MODE seek_mode) {
    int res = 0;
    struct neofs_file_descriptor *desc = private;

    struct meta_block meta_block;
    if (get_meta_block(desc->meta_block, &meta_block, disk) < 0) {
        res = -1;
        goto out;
    }

    if (desc->mode == FILE_MODE_APPEND) {
        desc->pos = meta_block.size;
        goto out;
    }

    switch(seek_mode) {
        case SEEK_SET:
            desc->pos = offset;
            break;
        
        case SEEK_END:
            res = -ERROR_UNIMPL;
            break;

        case SEEK_CUR:
            desc->pos += offset;
            break;
        
        default:
            res = -ERROR_INVALID_ARG;
            break;
    }

out:
    return res;
}

void *neofs_open(struct disk *disk, struct path_part *path, FILE_MODE mode) {
    int err_code;
    struct neofs_file_descriptor *descriptor = 0;
    
    int meta_block_n = neofs_get_path_meta_block(path, (mode == FILE_MODE_WRITE || mode == FILE_MODE_READWRITE), disk);
    if (meta_block_n < 0) {
        err_code = -ERROR_IO;
        goto err_out;
    }

    descriptor = kzalloc(sizeof(struct neofs_file_descriptor));
    if (!descriptor) {
        err_code = -ERROR_NO_MEM;
        goto err_out;
    }

    descriptor->meta_block = meta_block_n;
    descriptor->mode = mode;
    descriptor->type = FILE_TYPE_FILE;

    struct meta_block meta_block;
    if (get_meta_block(meta_block_n, &meta_block, disk) < 0) {
        kfree(descriptor);
        return (void *)-1;
    }

    if (meta_block.is_dir) {
        descriptor->type = FILE_TYPE_DIR;
    }

    if (descriptor->mode == FILE_MODE_APPEND) {
        descriptor->pos = meta_block.size;
    } else {
        descriptor->pos = 0;
    }

    return descriptor;

err_out:
    if (descriptor) {
        kfree(descriptor);
    }

    return (void *)err_code;
}

int neofs_read(struct disk *disk, void *descriptor, uint64_t size, uint64_t nmemb, char *out_ptr) {
    struct neofs_file_descriptor *desc = descriptor;
    struct neofs_private *private = disk->fs_private;

    if (desc->mode != FILE_MODE_READ && desc->mode != FILE_MODE_READWRITE) {
        return -ERROR_INVALID_ARG;
    }

    struct meta_block meta_block;
    if (get_meta_block(desc->meta_block, &meta_block, disk) < 0)
        return -1;

    if (!(meta_block.permissions_owner & FLAG_R)) {
        return -ERROR_IO;
    }

    if (desc->pos >= meta_block.size) {
        return -ERROR_INVALID_ARG;
    }

    size_t remaining = meta_block.size - desc->pos;
    uint64_t requested = size * nmemb;
    if (requested > remaining) {
        requested = remaining;
    }

    uint64_t total_to_read = 0;

    int blocks_offset = desc->pos / private->DATA_SIZE;

    uint64_t block = meta_block.start;
    struct block temp;
    if (get_block(block, &temp, disk) < 0)
        return -1;
    
    int i = 0;
    while (i < blocks_offset) {
        block = temp.next;
        if (!block) {
            return -ERROR_IO;
        }

        if (get_block(temp.next, &temp, disk) < 0)
            return -1;

        i++;
    }

    kbool first = true;
    while (block && requested > 0) {    
        uint64_t offset;
        if (first) {
            offset = desc->pos % private->DATA_SIZE;
            first = false;
        } else {
            offset = 0;
        }

        uint64_t available = private->DATA_SIZE - offset;
        uint64_t size = requested < remaining ? requested : remaining;
        size_t to_read = (size > available) ? available : size;
        char buffer[private->DATA_SIZE];
        int res = neofs_read_block_data(disk, block, private->DATA_SIZE, buffer);
        if (res < 0) {
            return -ERROR_IO;
        }

        memcpy(out_ptr, buffer + offset, to_read);

        out_ptr += to_read;
        remaining -= to_read;
        requested -= to_read;
        total_to_read += to_read;
        block = get_next_block(block, disk);;
    }

    desc->pos += total_to_read;

    return total_to_read;
}

int neofs_stat(struct disk *disk, void *private, struct file_stat *stat) {
    struct neofs_file_descriptor *desc = private;
    struct meta_block meta_block;
    if (get_meta_block(desc->meta_block, &meta_block, disk) < 0)
        return -1;

    uint16_t mode = get_mode_from_meta(&meta_block);

    stat->uid = meta_block.owner_uid;
    stat->gid = meta_block.owner_gid;
    stat->mode = mode;
    stat->size = meta_block.size;

    return 0;
}

int neofs_vstat(struct disk *disk, struct path_part *path, struct file_stat *stat) {
    int meta_block_n = neofs_get_path_meta_block(path, false, disk);
    if (meta_block_n < 0) {
        return -ERROR_IO;
    }

    struct meta_block meta_block;
    if (get_meta_block(meta_block_n, &meta_block, disk) < 0)
        return -1;

    uint16_t mode = get_mode_from_meta(&meta_block);

    stat->uid = meta_block.owner_uid;
    stat->gid = meta_block.owner_gid;
    stat->mode = mode;
    stat->size = meta_block.size;

    return 0;
}

int neofs_write(struct disk *disk, void *descriptor, uint64_t size, uint64_t nmemb, const char *in) {
    struct neofs_private *private = disk->fs_private;
    uint64_t total = size * nmemb;

    struct neofs_file_descriptor *desc = descriptor;
    if (!(desc->mode == FILE_MODE_WRITE | desc->mode == FILE_MODE_APPEND | desc->mode == FILE_MODE_READWRITE)) {
        return -ERROR_INVALID_ARG;
    }
    
    struct meta_block file_meta_block;
    if (get_meta_block(desc->meta_block, &file_meta_block, disk) < 0)
        return -1;

    if (!(file_meta_block.permissions_owner & FLAG_W)) {
        return -ERROR_IO;
    }
    
    if (desc->mode == FILE_MODE_APPEND) {
        uint64_t buffer_size = file_meta_block.size + total;
        char *buffer = kzalloc(buffer_size);
        if (!buffer) {
            return -ERROR_NO_MEM;
        }
        
        read_file(desc->meta_block, buffer, disk);
        memcpy(buffer + file_meta_block.size, in, total);
        int res = write_file(desc->meta_block, buffer, buffer_size, disk);
        
        if (res >= 0) {
            desc->pos = res;
        }

        kfree(buffer);
        return res;
    } else {
        return write_file(desc->meta_block, in, total, disk);
    }
}

static int remove_file(uint64_t file_meta_block_n, struct disk *disk) {
    if (file_meta_block_n <= 1) {
        return -1;
    }

    struct meta_block file_meta_block;
    if (get_meta_block(file_meta_block_n, &file_meta_block, disk) < 0)
        return -1;

    struct meta_block parent;
    if (get_meta_block(file_meta_block.parent, &parent, disk) < 0)
        return -1;

    if (parent.start == file_meta_block_n) {
        parent.start = file_meta_block.next;
        neofs_write_block(disk, file_meta_block.parent, sizeof(parent), &parent);
    } else {
        struct meta_block child;
        int child_n = parent.start;
        if (get_meta_block(child_n, &child, disk) < 0)
            return -1;

        kbool found = false;
        while (1) {
            if (child.next == file_meta_block_n) {
                child.next = file_meta_block.next;
                neofs_write_block(disk, child_n, sizeof(child), &child);
                found = true;
                break;
            }

            if (!child.next) {
                break;
            }

            child_n = child.next;
            if (get_meta_block(child_n, &child, disk) < 0)
                return -1;
        }

        if (!found) {
            return -1;
        }
    }

    if (!file_meta_block.start) {
        remove_meta_block(file_meta_block_n, disk);
        return 0;
    }

    if (file_meta_block.is_dir) {
        struct meta_block child;
        int child_n = file_meta_block.start;
        if (get_meta_block(file_meta_block.start, &child, disk) < 0)
            return -1;

        while (child.next) {
            int next = child.next;
            remove_file(child_n, disk);
            if (get_meta_block(next, &child, disk) < 0)
                return -1;

            child_n = next;
        }

        remove_file(child_n, disk);

        remove_meta_block(file_meta_block_n, disk);
    } else {
        struct block block;
        int block_n = file_meta_block.start;
        if (get_block(file_meta_block.start, &block, disk) < 0)
            return -1;

        while (block.next) {
            int next = block.next;
            remove_block(block_n, disk);
            if (get_block(next, &block, disk) < 0)
                return -1;

            block_n = next;
        }

        remove_block(block_n, disk);

        remove_meta_block(file_meta_block_n, disk);
    }

    return 0;
}

int neofs_remove(struct disk *disk, struct path_part *path) {
    int file_meta_block_n = neofs_get_path_meta_block(path, false, disk);
    remove_file(file_meta_block_n, disk);
    return 0;
}

struct dirent neofs_readdir(struct disk *disk, void *private) {
    struct dirent dirent;
    memset(&dirent, 0, sizeof(dirent));

    struct neofs_file_descriptor *desc = private;
    if (desc->type != FILE_TYPE_DIR) {
        return dirent;
    }

    struct meta_block dir;
    if (get_meta_block(desc->meta_block, &dir, disk) < 0)
        return dirent;

    int i = 0;
    int curr = dir.start;
    kbool found = false;
    while (curr) {
        if (i == desc->pos) {
            found = true;
            break;
        }

        if (!curr) {
            break;
        }

        struct meta_block temp;
        if (get_meta_block(curr, &temp, disk) < 0)
            return dirent;

        curr = temp.next;

        i++;
    }

    if (!found) {
        return dirent;
    }

    struct meta_block child;
    if (get_meta_block(curr, &child, disk) < 0)
        return dirent;

    strncpy(dirent.name, child.filename, sizeof(dirent.name));

    if (child.is_dir) {
        dirent.type = DIRENT_TYPE_DIR;
    } else {
        if (child.permissions_owner & FLAG_X) {
            dirent.type = DIRENT_TYPE_EXEC;
        } else {
            dirent.type = DIRENT_TYPE_FILE;
        }
    }

    desc->pos++;

    return dirent;
}

int neofs_close(void *private) {
    struct neofs_file_descriptor *desc = private;
    kfree(desc);
    return 0;
}

int neofs_create(struct disk *disk, struct path_part *path) {
    struct path_part *tmp = path;
    while (tmp->next && tmp->next->next) {
        tmp = tmp->next;
    }

    if (!tmp->next) {
        struct master_block master;
        if (get_master_block(&master, disk) < 0) {
            return -ERROR_IO;
        }

        return create_meta_block(master.first_block, false, tmp->part, disk);
    }

    struct path_part *save = tmp->next;
    tmp->next = NULL;

    uint64_t parent = neofs_get_path_meta_block(path, false, disk);

    tmp->next = save;

    if (parent > 0 && block_is_valid(parent, disk)) {
        return create_meta_block(parent, false, save->part, disk);
    } else {
        return -ERROR_IO;
    }
}

int neofs_mkdir(struct disk *disk, struct path_part *path) {
    struct path_part *tmp = path;
    while (tmp->next && tmp->next->next) {
        tmp = tmp->next;
    }

    if (!tmp->next) {
        struct master_block master;
        if (get_master_block(&master, disk) < 0) {
            return -ERROR_IO;
        }
        
        int res = create_meta_block(master.first_block, true, tmp->part, disk);
        if (res > 0) {
            return 0;
        } else {
            return -ERROR_IO;
        }
    }

    struct path_part *save = tmp->next;
    tmp->next = NULL;

    uint64_t parent = neofs_get_path_meta_block(path, false, disk);

    tmp->next = save;

    if (parent > 0 && block_is_valid(parent, disk)) {
        int res = create_meta_block(parent, true, save->part, disk);
        if (res > 0) {
            return 0;
        } else {
            return -ERROR_IO;
        }
    } else {
        return -ERROR_IO;
    }
}

int neofs_chmod(struct disk *disk, struct path_part *path, uint8_t owner, uint8_t group, uint8_t other) {
    int meta_block_n = neofs_get_path_meta_block(path, false, disk);
    if (meta_block_n < 0) {
        return -ERROR_IO;
    }

    struct meta_block meta_block;
    get_meta_block(meta_block_n, &meta_block, disk);

    meta_block.permissions_owner = owner;
    meta_block.permissions_group = group;
    meta_block.permissions_other = other;

    neofs_write_block(disk, meta_block_n, sizeof(meta_block), &meta_block);
    return 0;
}

int neofs_volume_name(void *private, char *name_out, size_t max) {
    struct neofs_private *neofs_private = (struct neofs_private *)private;
    strncpy(name_out, neofs_private->volume_name, max - 1);
    name_out[max - 1] = '\0';
    return 0;
}

int neofs_volume_uuid(void *private, uuid_t *uuid_out) {
    struct neofs_private *neofs_private = (struct neofs_private *)private;
    memcpy(uuid_out, neofs_private->master_block.uuid, sizeof(uuid_t));
    return 0;
}