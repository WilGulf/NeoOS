#include "fs.h"
#include "promise.h"
#include "privilege.h"

#include "../include/config.h"
#include "../include/util.h"
#include "../include/status.h"
#include "../task/task.h"
#include "../task/process.h"
#include "../drivers/fs/file.h"
#include "../drivers/io/io.h"
#include "../drivers/fs/path_parser.h"
#include "../kernel.h"

void *isr80h_command18_fopen(struct interrupt_frame *frame) {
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

    uint8_t req_priv = 0;
    if (fgetpriv(filename, &req_priv) < 0) {
        return NULL;
    }

    if (task_current()->process->privilege > req_priv) {
        privilege_insufficient(task_current()->process);
    }

    uint64_t req_prom = 0;
    if (fgetprom(filename, &req_prom) < 0) {
        return NULL;
    }

    if ((req_prom & task_current()->process->promises) != req_prom) {
        promise_broken(task_current()->process);
    }

    char mode[8];
    copy_string_from_task(task_current(), user_space_mode_buffer, mode, sizeof(mode));

    fd = fopen(filename, mode, task_current()->process->process_file_descriptors);

    return (void *)fd;
}

void *isr80h_command19_fclose(struct interrupt_frame *frame) {
    int fd = (int)task_get_stack_item(task_current(), 0);
    fclose(fd, task_current()->process->process_file_descriptors);
    return 0;
}

void *isr80h_command20_fread(struct interrupt_frame *frame) {
    void *out = task_get_stack_item(task_current(), 0);
    size_t size = (size_t)task_get_stack_item(task_current(), 1);
    size_t count = (size_t)task_get_stack_item(task_current(), 2);
    int fd = (int)task_get_stack_item(task_current(), 3);
    
    task_page();
    int res = fread(out, size, count, fd, task_current()->process->process_file_descriptors);
    kernel_page();
    return (void *)res;
}

void *isr80h_command21_fstat(struct interrupt_frame *frame) {
    int fd = (int)task_get_stack_item(task_current(), 0);
    void *out = task_get_stack_item(task_current(), 1);
    task_page();
    fstat(fd, out, task_current()->process->process_file_descriptors);
    kernel_page();
    return (void *)0;
}

void *isr80h_command22_fseek(struct interrupt_frame *frame) {
    int fd = (int)task_get_stack_item(task_current(), 0);
    int offset = (int)task_get_stack_item(task_current(), 1);
    int mode = (int)task_get_stack_item(task_current(), 2);
    task_page();
    fseek(fd, offset, mode, task_current()->process->process_file_descriptors);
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

    uint8_t req_priv = 0;
    if (fgetpriv(filename, &req_priv) < 0) {
        return NULL;
    }

    if (task_current()->process->privilege > req_priv) {
        privilege_insufficient(task_current()->process);
    }

    uint64_t req_prom = 0;
    if (fgetprom(filename, &req_prom) < 0) {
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

void *isr80h_command27_fwrite(struct interrupt_frame *frame) {
    void *in = task_get_stack_item(task_current(), 0);
    size_t size = (size_t)task_get_stack_item(task_current(), 1);
    size_t count = (size_t)task_get_stack_item(task_current(), 2);
    int fd = (int)task_get_stack_item(task_current(), 3);
    
    task_page();
    int res = fwrite(in, size, count, fd, task_current()->process->process_file_descriptors);
    kernel_page();
    return (void *)res;
}

void *isr80h_command28_readdir(struct interrupt_frame *frame) {
    int fd = (int)task_get_stack_item(task_current(), 0);
    void *out = task_get_stack_item(task_current(), 1);

    struct dirent dirent = readdir(fd, task_current()->process->process_file_descriptors);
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

    uint8_t req_priv = 0;
    if (fgetpriv(parent_dir, &req_priv) < 0) {
        return (void *)-ERROR_IO;
    }

    if (task_current()->process->privilege > req_priv) {
        privilege_insufficient(task_current()->process);
    }

    uint64_t req_prom = 0;
    if (fgetprom(parent_dir, &req_prom) < 0) {
        return (void *)-ERROR_IO;
    }

    if ((req_prom & task_current()->process->promises) != req_prom) {
        promise_broken(task_current()->process);
    }

    int res = create(filename);

    if (res == 0) {
        fsetpriv(filename, task_current()->process->privilege);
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

    uint8_t req_priv = 0;
    if (fgetpriv(parent_dir, &req_priv) < 0) {
        return NULL;
    }

    if (task_current()->process->privilege > req_priv) {
        privilege_insufficient(task_current()->process);
    }

    uint64_t req_prom = 0;
    if (fgetprom(parent_dir, &req_prom) < 0) {
        return NULL;
    }

    if ((req_prom & task_current()->process->promises) != req_prom) {
        promise_broken(task_current()->process);
    }

    int res = mkdir(dirpath);

    if (res == 0) {
        fsetpriv(dirpath, task_current()->process->privilege);
    }

    return (void *)res;
}

void *isr80h_command33_fsetpriv(struct interrupt_frame *frame) {
    check_process_promise(task_current()->process, PROMISE_FS);

    void *user_space_path_buffer = task_get_stack_item(task_current(), 0);
    uint8_t new_privilege = (uint8_t)task_get_stack_item(task_current(), 1);

    if (new_privilege < task_current()->process->privilege) {
        privilege_insufficient(task_current()->process);
    }

    char raw_filename[MAX_PATH];
    copy_string_from_task(task_current(), user_space_path_buffer, raw_filename, sizeof(raw_filename));

    char filename[MAX_PATH];
    if (get_full_path(task_current()->process->cwd, raw_filename, filename, sizeof(filename)) < 0) {
        return NULL;
    }

    uint8_t req_priv = 0;
    if (fgetpriv(filename, &req_priv) < 0) {
        return NULL;
    }

    if (task_current()->process->privilege > req_priv) {
        privilege_insufficient(task_current()->process);
    }

    return (void *)fsetpriv(filename, new_privilege);
}

void *isr80h_command34_fsetprom(struct interrupt_frame *frame) {
    check_process_promise(task_current()->process, PROMISE_FS);

    void *user_space_path_buffer = task_get_stack_item(task_current(), 0);
    uint64_t new_promises = (uint64_t)task_get_stack_item(task_current(), 1);

    char raw_filename[MAX_PATH];
    copy_string_from_task(task_current(), user_space_path_buffer, raw_filename, sizeof(raw_filename));

    char filename[MAX_PATH];
    if (get_full_path(task_current()->process->cwd, raw_filename, filename, sizeof(filename)) < 0) {
        return NULL;
    }

    uint8_t req_priv = 0;
    if (fgetpriv(filename, &req_priv) < 0) {
        return NULL;
    }

    if (task_current()->process->privilege > req_priv) {
        privilege_insufficient(task_current()->process);
    }

    return (void *)fsetprom(filename, new_promises);
}