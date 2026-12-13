#include "fs.h"
#include "promise.h"
#include "privilege.h"

#include "../include/config.h"
#include "../include/stdint.h"
#include "../include/util.h"
#include "../include/status.h"
#include "../task/task.h"
#include "../task/process.h"
#include "../drivers/fs/file.h"
#include "../drivers/io/io.h"
#include "../drivers/fs/path_parser.h"
#include "../kernel.h"
#include "../memory/kheap.h"

kbool can_read(uint16_t file_mode, uint32_t file_owner, uint32_t file_group, struct process *process) {
    if (process->uid == 0) {
        return true;
    }

    uint8_t owner = (file_mode >> 6) & 7;
    uint8_t group = (file_mode >> 3) & 7;
    uint8_t other = file_mode & 7;

    if (file_owner == process->uid) {
        return (owner & 0b100) != 0;
    }

    if (file_group == process->gid) {
        return (group & 0b100) != 0;
    }

    return (other & 0b100) != 0;
}

kbool can_write(uint16_t file_mode, uint32_t file_owner, uint32_t file_group, struct process *process) {
    if (process->uid == 0) {
        return true;
    }

    uint8_t owner = (file_mode >> 6) & 7;
    uint8_t group = (file_mode >> 3) & 7;
    uint8_t other = file_mode & 7;

    if (file_owner == process->uid) {
        return (owner & 0b010) != 0;
    }

    if (file_group == process->gid) {
        return (group & 0b010) != 0;
    }

    return (other & 0b010) != 0;
}

kbool can_execute(uint16_t file_mode, uint32_t file_owner, uint32_t file_group, struct process *process) {
    if (process->uid == 0) {
        return true;
    }
    
    uint8_t owner = (file_mode >> 6) & 7;
    uint8_t group = (file_mode >> 3) & 7;
    uint8_t other = file_mode & 7;

    if (file_owner == process->uid) {
        return (owner & 0b001) != 0;
    }

    if (file_group == process->gid) {
        return (group & 0b001) != 0;
    }

    return (other & 0b001) != 0;
}

void *isr80h_command18_open(struct interrupt_frame *frame) {
    check_process_promise(task_current()->process, PROMISE_FS);

    int fd = 0;
    void *user_space_path_buffer = task_get_stack_item(task_current(), 0);
    void *user_space_mode_buffer = task_get_stack_item(task_current(), 1);
    char raw_filename[MAX_PATH];
    copy_string_from_task(task_current(), user_space_path_buffer, raw_filename, sizeof(raw_filename));

    char filename[MAX_PATH];
    if (get_full_path(task_current()->process->cwd, raw_filename, filename, sizeof(filename)) < 0) {
        return NULL;
    }

    char mode_str[8];
    copy_string_from_task(task_current(), user_space_mode_buffer, mode_str, sizeof(mode_str));

    FILE_MODE mode = file_get_mode_by_string(mode_str);
    if (!mode) {
        return NULL;
    }

    char privilege[4];
    if (getpriv(filename, privilege) < 0) {
        return NULL;
    }

    struct file_stat stat;
    if (vstat(filename, &stat) < 0) {
        return NULL;
    }

    kbool can_open = false;
    switch (mode) {
        case FILE_MODE_READ:
            if (task_current()->process->privilege <= (privilege[0] - '0') && can_read(stat.mode, stat.uid, stat.gid, task_current()->process))
                can_open = true;
            break;

        case FILE_MODE_WRITE:
            if (task_current()->process->privilege <= (privilege[1] - '0') && can_write(stat.mode, stat.uid, stat.gid, task_current()->process))
                can_open = true;
            break;

        case FILE_MODE_APPEND:
            if (task_current()->process->privilege <= (privilege[1] - '0') && can_write(stat.mode, stat.uid, stat.gid, task_current()->process))
                can_open = true;
            break;

        case FILE_MODE_READWRITE:
            if (
                task_current()->process->privilege <= (privilege[0] - '0') &&
                task_current()->process->privilege <= (privilege[1] - '0') &&
                can_read(stat.mode, stat.uid, stat.gid, task_current()->process) &&
                can_write(stat.mode, stat.uid, stat.gid, task_current()->process)
            ) {
                can_open = true;
            }
            break;
    }

    if (!can_open) {
        privilege_insufficient(task_current()->process);
    }

    uint64_t req_prom = 0;
    if (getprom(filename, &req_prom) < 0) {
        return NULL;
    }

    if ((req_prom & task_current()->process->promises) != req_prom) {
        promise_broken(task_current()->process);
    }

    fd = open(filename, mode_str, task_current()->process->process_file_descriptors);

    return (void *)fd;
}

void *isr80h_command19_close(struct interrupt_frame *frame) {
    int fd = (int)task_get_stack_item(task_current(), 0);
    close(fd, task_current()->process->process_file_descriptors);
    return 0;
}

void *isr80h_command20_read(struct interrupt_frame *frame) {
    void *out = task_get_stack_item(task_current(), 0);
    size_t size = (size_t)task_get_stack_item(task_current(), 1);
    size_t count = (size_t)task_get_stack_item(task_current(), 2);
    int fd = (int)task_get_stack_item(task_current(), 3);
    
    task_page();
    int res = read(out, size, count, fd, task_current()->process->process_file_descriptors);
    kernel_page();
    return (void *)res;
}

void *isr80h_command21_stat(struct interrupt_frame *frame) {
    int fd = (int)task_get_stack_item(task_current(), 0);
    void *out = task_get_stack_item(task_current(), 1);
    task_page();
    stat(fd, out, task_current()->process->process_file_descriptors);
    kernel_page();
    return (void *)0;
}

void *isr80h_command22_seek(struct interrupt_frame *frame) {
    int fd = (int)task_get_stack_item(task_current(), 0);
    int offset = (int)task_get_stack_item(task_current(), 1);
    int mode = (int)task_get_stack_item(task_current(), 2);
    task_page();
    seek(fd, offset, mode, task_current()->process->process_file_descriptors);
    kernel_page();
    return (void *)0;
}

void *isr80h_command26_remove(struct interrupt_frame *frame) {
    check_process_promise(task_current()->process, PROMISE_FS);

    void *user_space_msg_buffer = task_get_stack_item(task_current(), 0);
    char raw_filename[MAX_PATH];
    copy_string_from_task(task_current(), user_space_msg_buffer, raw_filename, sizeof(raw_filename));

    char filename[MAX_PATH];
    if (get_full_path(task_current()->process->cwd, raw_filename, filename, sizeof(filename)) < 0) {
        return (void *)-ERROR_IO;
    }

    char privilege[4];
    if (getpriv(filename, privilege) < 0) {
        return NULL;
    }

    if (task_current()->process->privilege > (privilege[1] - '0')) {
        privilege_insufficient(task_current()->process);
    }

    uint64_t req_prom = 0;
    if (getprom(filename, &req_prom) < 0) {
        return NULL;
    }

    if ((req_prom & task_current()->process->promises) != req_prom) {
        promise_broken(task_current()->process);
    }

    int res;
    if (filename) {
        res = remove(filename);
    }

    return (void *)res;
}

void *isr80h_command27_write(struct interrupt_frame *frame) {
    void *in = task_get_stack_item(task_current(), 0);
    size_t size = (size_t)task_get_stack_item(task_current(), 1);
    size_t count = (size_t)task_get_stack_item(task_current(), 2);
    int fd = (int)task_get_stack_item(task_current(), 3);
    
    task_page();
    int res = write(in, size, count, fd, task_current()->process->process_file_descriptors);
    kernel_page();

    return (void *)res;
}

void *isr80h_command28_readdir(struct interrupt_frame *frame) {
    int fd = (int)task_get_stack_item(task_current(), 0);
    void *out = task_get_stack_item(task_current(), 1);

    struct dirent dirent = readdir(fd, task_current()->process->process_file_descriptors);
    if (dirent.type == DIRENT_TYPE_INVALID) {
        return (void *)1;
    }
    if (!dirent.name[0]) {
        return (void *)2;
    }
    
    task_page();
    memcpy(out, &dirent, sizeof(dirent));
    kernel_page();

    return (void *)0;
}

void *isr80h_command31_create(struct interrupt_frame *frame) {
    check_process_promise(task_current()->process, PROMISE_FS);

    void *user_space_path_buffer = task_get_stack_item(task_current(), 0);
    char raw_filename[MAX_PATH];
    copy_string_from_task(task_current(), user_space_path_buffer, raw_filename, sizeof(raw_filename));

    char filename[MAX_PATH];
    if (get_full_path(task_current()->process->cwd, raw_filename, filename, sizeof(filename)) < 0) {
        return (void *)-ERROR_IO;
    }

    char parent_dir[MAX_PATH];
    strncpy(parent_dir, filename, sizeof(parent_dir));
    char *last_slash = strrchr(parent_dir, '/');
    if (last_slash) {
        last_slash = '\0';
    } else {
        return (void *)-ERROR_IO;
    }

    char privilege[4];
    if (getpriv(parent_dir, privilege) < 0) {
        return (void *)-ERROR_IO;
    }

    if (task_current()->process->privilege > (privilege[1] - '0')) {
        privilege_insufficient(task_current()->process);
    }

    uint64_t req_prom = 0;
    if (getprom(parent_dir, &req_prom) < 0) {
        return (void *)-ERROR_IO;
    }

    if ((req_prom & task_current()->process->promises) != req_prom) {
        promise_broken(task_current()->process);
    }

    int res = create(filename);

    char new_privilege[4];
    memset(new_privilege, (char)(task_current()->process->privilege + '0'), sizeof(new_privilege));
    
    if (res == 0) {
        setpriv(filename, new_privilege);
    }

    return (void *)res;
}

void *isr80h_command32_mkdir(struct interrupt_frame *frame) {
    check_process_promise(task_current()->process, PROMISE_FS);

    void *user_space_path_buffer = task_get_stack_item(task_current(), 0);
    char raw_dirpath[MAX_PATH];
    copy_string_from_task(task_current(), user_space_path_buffer, raw_dirpath, sizeof(raw_dirpath));

    char dirpath[MAX_PATH];
    if (get_full_path(task_current()->process->cwd, raw_dirpath, dirpath, sizeof(dirpath)) < 0) {
        return (void *)-ERROR_IO;
    }

    char parent_dir[MAX_PATH];
    strncpy(parent_dir, dirpath, sizeof(parent_dir));
    char *last_slash = strrchr(parent_dir, '/');
    if (last_slash) {
        last_slash = '\0';
    } else {
        return (void *)-ERROR_IO;
    }

    char privilege[4];
    if (getpriv(parent_dir, privilege) < 0) {
        return NULL;
    }

    if (task_current()->process->privilege > (privilege[1] - '0')) {
        privilege_insufficient(task_current()->process);
    }

    uint64_t req_prom = 0;
    if (getprom(parent_dir, &req_prom) < 0) {
        return NULL;
    }

    if ((req_prom & task_current()->process->promises) != req_prom) {
        promise_broken(task_current()->process);
    }

    int res = mkdir(dirpath);

    char new_privilege[4];
    memset(new_privilege, (char)(task_current()->process->privilege + '0'), sizeof(new_privilege));

    if (res == 0) {
        setpriv(dirpath, new_privilege);
    }

    return (void *)res;
}

void *isr80h_command33_setpriv(struct interrupt_frame *frame) {
    check_process_promise(task_current()->process, PROMISE_FS);

    if (task_current()->process->privilege != 0) {
        privilege_insufficient(task_current()->process);
    }

    void *user_space_path_buffer = task_get_stack_item(task_current(), 0);
    void *user_space_privilege_buffer = task_get_stack_item(task_current(), 1);

    char privilege[4];
    copy_string_from_task(task_current(), user_space_privilege_buffer, privilege, 3);

    char raw_filename[MAX_PATH];
    copy_string_from_task(task_current(), user_space_path_buffer, raw_filename, sizeof(raw_filename));

    char filename[MAX_PATH];
    if (get_full_path(task_current()->process->cwd, raw_filename, filename, sizeof(filename)) < 0) {
        return NULL;
    }

    return (void *)setpriv(filename, privilege);
}

void *isr80h_command34_setprom(struct interrupt_frame *frame) {
    check_process_promise(task_current()->process, PROMISE_FS);

    void *user_space_path_buffer = task_get_stack_item(task_current(), 0);
    uint64_t new_promises = (uint64_t)task_get_stack_item(task_current(), 1);

    char raw_filename[MAX_PATH];
    copy_string_from_task(task_current(), user_space_path_buffer, raw_filename, sizeof(raw_filename));

    char filename[MAX_PATH];
    if (get_full_path(task_current()->process->cwd, raw_filename, filename, sizeof(filename)) < 0) {
        return NULL;
    }

    return (void *)setprom(filename, new_promises);
}

void *isr80h_command35_chmod(struct interrupt_frame *frame) {
    check_process_promise(task_current()->process, PROMISE_FS);

    void *user_space_path_buffer = task_get_stack_item(task_current(), 0);
    uint16_t mode = (uint16_t)task_get_stack_item(task_current(), 1);

    char raw_filename[MAX_PATH];
    copy_string_from_task(task_current(), user_space_path_buffer, raw_filename, sizeof(raw_filename));

    char filename[MAX_PATH];
    if (get_full_path(task_current()->process->cwd, raw_filename, filename, sizeof(filename)) < 0) {
        return NULL;
    }

    struct file_stat stat;
    if (vstat(filename, &stat) < 0) {
        return NULL;
    }

    if (
        stat.uid == task_current()->process->uid ||
        stat.uid == task_current()->process->uid ||
        task_current()->process->uid == 0
    ) {
        return (void *)chmod(filename, mode);
    }

    return (void *)-ERROR_IO;
}

void *isr80h_command37_addfd(struct interrupt_frame *frame) {
    void *fd = task_get_stack_item(task_current(), 0);
    if (!fd) {
        return NULL;
    }

    int res = addfd(fd, task_current()->process->process_file_descriptors);

    return (void *)res;
}

void *isr80h_command44_lstat(struct interrupt_frame *frame) {
    check_process_promise(task_current()->process, PROMISE_FS);
    
    void *user_space_path_buffer = task_get_stack_item(task_current(), 0);
    char raw_filename[MAX_PATH];
    copy_string_from_task(task_current(), user_space_path_buffer, raw_filename, sizeof(raw_filename));

    char filename[MAX_PATH];
    if (get_full_path(task_current()->process->cwd, raw_filename, filename, sizeof(filename)) < 0) {
        return NULL;
    }
    
    struct file_stat stat;
    if (vstat(filename, &stat) < 0) {
        return (void *)-1;
    }

    void *out = task_get_stack_item(task_current(), 1);
    task_page();
    memcpy(out, &stat, sizeof(stat));
    kernel_page();
    return (void *)0;
}