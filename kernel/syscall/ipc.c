#include "fs.h"

#include "../drivers/io/io.h"
#include "../task/task.h"
#include "../drivers/fs/ramfs/ramfs.h"
#include "../drivers/fs/ramfs/sockfs.h"

void *isr80h_command36_init_ramfile(struct interrupt_frame *frame) {
    size_t size = (size_t)task_get_stack_item(task_current(), 0);
    if (!size) {
        return NULL;
    }

    char path[MAX_PATH];
    snprintf(path, sizeof(path), "%s/shm%d", task_current()->process->process_ramdir, ++(task_current()->process->num_shm));
    
    if (kernel_create_data_ramfile(path, size, "000", 0, 0000, true) < 0) {
        return NULL;
    }

    chmod(path, 0000);

    int fd = open(path, "w+", task_current()->process->process_file_descriptors);
    if (!fd) {
        remove(path);
        return NULL;
    }

    return (void *)fd;
}

void *isr80h_command38_socket(struct interrupt_frame *frame) {
    char path[MAX_PATH];
    snprintf(path, sizeof(path), "%s/socket%d", task_current()->process->process_ramdir, ++(task_current()->process->num_sockets));

    int res = create_socket(path);
    if (res < 0) {
        return NULL;
    }
    
    res = open(path, "w+", task_current()->process->process_file_descriptors);

    return (void *)res;
}

void *isr80h_command39_bind(struct interrupt_frame *frame) {
    int fd = (int)task_get_stack_item(task_current(), 0);

    void *user_space_msg_buffer = task_get_stack_item(task_current(), 1);
    char raw_filename[MAX_PATH];
    copy_string_from_task(task_current(), user_space_msg_buffer, raw_filename, sizeof(raw_filename));

    int res = bind_socket(raw_filename, task_current()->process->process_file_descriptors, fd);

    return (void *)res;
}

void *isr80h_command40_accept(struct interrupt_frame *frame) {
    int fd = (int)task_get_stack_item(task_current(), 0);

    char path[MAX_PATH];
    snprintf(path, sizeof(path), "%s/socket%d", task_current()->process->process_ramdir, ++(task_current()->process->num_sockets));

    int res = accept_socket(path, task_current()->process->process_file_descriptors, fd);

    if (res < 0) {
        return NULL;
    }

    res = open(path, "w+", task_current()->process->process_file_descriptors);
    return (void *)res;
}

void *isr80h_command41_connect(struct interrupt_frame *frame) {
    int fd = (int)task_get_stack_item(task_current(), 0);

    void *user_space_msg_buffer = task_get_stack_item(task_current(), 1);
    char raw_filename[MAX_PATH];
    copy_string_from_task(task_current(), user_space_msg_buffer, raw_filename, sizeof(raw_filename));

    int res = connect_socket(raw_filename, task_current()->process->process_file_descriptors, fd);

    if (res < 0) {
        res = -1;
    }
    
    return (void *)res;
}

void *isr80h_command42_server(struct interrupt_frame *frame) {
    int fd = (int)task_get_stack_item(task_current(), 0);
    int backlog = (int)task_get_stack_item(task_current(), 1);

    if (backlog <= 0) {
        return (void *)-1;
    }

    int res = socket_server(backlog, task_current()->process->process_file_descriptors, fd);
    
    return (void *)res;
}