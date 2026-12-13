#include "process.h"
#include "promise.h"
#include "privilege.h"
#include "fs.h"

#include "../include/config.h"
#include "../include/status.h"
#include "../include/util.h"
#include "../task/task.h"
#include "../task/process.h"
#include "../kernel.h"
#include "../drivers/fs/file.h"
#include "../memory/kheap.h"

#include "../drivers/io/io.h"

void *isr80h_command0_exit(struct interrupt_frame *frame) {
    struct process *process = task_current()->process;
    process_terminate(process);
    task_next();
}

void *isr80h_command11_get_process_arguments(struct interrupt_frame *frame) {
    struct process *process = task_current()->process;
    struct process_arguments *arguments = task_virtual_address_to_physical(task_current(), task_get_stack_item(task_current(), 0));

    process_get_arguments(process, &arguments->argc, &arguments->argv);
    return 0;
}

void *isr80h_command12_system(struct interrupt_frame *frame) {
    check_process_promise(task_current()->process, PROMISE_EXEC);

    struct task *calling_task = task_current();
    struct command_argument *arguments = task_virtual_address_to_physical(task_current(), task_get_stack_item(task_current(), 0));
    if (!arguments || !strlen(arguments[0].argument)) {
        return ERROR(-ERROR_INVALID_ARG);
    }

    struct process_credentials *credentials = task_virtual_address_to_physical(task_current(), task_get_stack_item(task_current(), 1));
    if (!credentials) {
        struct process_credentials new;
        new.privilege = task_current()->process->privilege;
        new.uid = task_current()->process->uid;
        new.gid = task_current()->process->gid;
        credentials = &new;
    }

    if (credentials->privilege < task_current()->process->privilege) {
        privilege_insufficient(task_current()->process);
    }
    
    if (
        credentials->gid != task_current()->process->gid ||
        credentials->uid != task_current()->process->uid
    ) {
        if (task_current()->process->privilege > 1) {
            privilege_insufficient(task_current()->process);
        }
    }

    struct command_argument *root_command_argument = &arguments[0];
    const char *program_name = root_command_argument->argument;

    char path[MAX_PATH];
    if (get_full_path(task_current()->process->cwd, program_name, path, sizeof(path)) < 0) {
        return NULL;
    }

    struct file_stat stat;
    if (vstat(path, &stat) < 0) {
        return NULL;
    }

    if (!can_execute(stat.mode, stat.uid, stat.gid, task_current()->process)) {
        return NULL;
    }

    char privilege[4];
    if (getpriv(path, privilege) < 0) {
        return NULL;
    }

    if (task_current()->process->privilege > (privilege[2] - '0')) {
        privilege_insufficient(task_current()->process);
    }

    struct process *process = 0;
    int res = process_load_switch(path, &process);
    if (res < 0) {
        return ERROR(res);
    }

    strncpy(process->cwd, calling_task->process->cwd, sizeof(process->cwd) - 1);

    res = process_inject_arguments(process, root_command_argument);
    if (res < 0) {
        return ERROR(res);
    }

    process->privilege = credentials->privilege;
    process->uid = credentials->uid;
    process->gid = credentials->gid;

    task_list_remove(calling_task);
    process->task->parent = calling_task;
    task_switch(process->task);
    task_return(&process->task->registers);

    return 0;
}

void *isr80h_command14_fork(struct interrupt_frame *frame) {
    check_process_promise(task_current()->process, PROMISE_EXEC);

    struct command_argument *arguments = task_virtual_address_to_physical(task_current(), task_get_stack_item(task_current(), 0));
    if (!arguments || !strlen(arguments[0].argument)) {
        goto err_out;
    }

    struct process_credentials *credentials = task_virtual_address_to_physical(task_current(), task_get_stack_item(task_current(), 1));
    struct process_credentials *new_credentials = NULL;
    if (!credentials) {
        new_credentials = kzalloc(sizeof(struct process_credentials));
        if (!new_credentials) {
            goto err_out;
        }

        new_credentials->privilege = task_current()->process->privilege;
        new_credentials->uid = task_current()->process->uid;
        new_credentials->gid = task_current()->process->gid;
        credentials = new_credentials;
    }

    if (credentials->privilege < task_current()->process->privilege) {
        privilege_insufficient(task_current()->process);
    }
    
    if (
        credentials->gid != task_current()->process->gid ||
        credentials->uid != task_current()->process->uid
    ) {
        if (task_current()->process->privilege > 1) {
            privilege_insufficient(task_current()->process);
        }
    }

    struct command_argument *root_command_argument = &arguments[0];
    const char *program_name = root_command_argument->argument;

    char path[MAX_PATH];
    if (get_full_path(task_current()->process->cwd, program_name, path, sizeof(path)) < 0) {
        goto err_out;
    }

    struct file_stat stat;
    if (vstat(path, &stat) < 0) {
        goto err_out;
    }

    if (!can_execute(stat.mode, stat.uid, stat.gid, task_current()->process)) {
        goto err_out;
    }

    char privilege[4];
    if (getpriv(path, privilege) < 0) {
        goto err_out;
    }

    if (task_current()->process->privilege > (privilege[2] - '0')) {
        privilege_insufficient(task_current()->process);
    }

    struct process *process = 0;
    int res = process_load_switch(path, &process);
    if (res < 0) {
        goto err_out;
    }

    strncpy(process->cwd, task_current()->process->cwd, sizeof(process->cwd) - 1);

    res = process_inject_arguments(process, root_command_argument);
    if (res < 0) {
        goto err_out;
    }

    process->privilege = credentials->privilege;
    process->uid = credentials->uid;
    process->gid = credentials->gid;

    res = process->id;
    
    if (!task_current()->process->first_child) {
        task_current()->process->first_child = process;
    } else {
        struct process *child = task_current()->process->first_child;
        while (child->sibling_child) {
            child = child->sibling_child;
        }
        
        child->sibling_child = process;
    }

    task_switch(process->task);
    task_return(&process->task->registers);

    if (new_credentials) {
        kfree(new_credentials);
    }

    return (void *)res;

err_out:
    if (new_credentials) {
        kfree(new_credentials);
    }

    return NULL;
}

void *isr80h_command16_get_processes(struct interrupt_frame *frame) {
    void *out = task_get_stack_item(task_current(), 0);
    uint16_t max = (uint16_t)task_get_stack_item(task_current(), 1);

    struct process_public processes[max];
    memset(&processes, 0, sizeof(processes));
    int processes_found = 0;
    for (int i = 0; i < MAX_PROCESSES && processes_found < max; i++) {
        struct process *process = process_get(i);
        if (process != NULL) {
            strcpy(processes[processes_found].filename, process->filename);
            processes[processes_found].id = process->id;
            processes[processes_found].privilege = process->privilege;

            processes_found++;
        }
    }

    task_page();
    memcpy(out, processes, sizeof(processes));
    kernel_page();

    return 0;
}

void *isr80h_command17_terminate_process(struct interrupt_frame *frame) {
    check_process_promise(task_current()->process, PROMISE_KILL);

    uint16_t id = (uint16_t)task_get_stack_item(task_current(), 0);
    struct process *process = process_get(id);
    if (process != NULL) {
        if (process->privilege < task_current()->process->privilege) {
            kprintf("Process trying to killing higher privileged process\n");
            kprintf("Process terminated\n");
            process_terminate(task_current()->process);
            task_next();
            return 0;
        }

        process_terminate(process);
        task_next();
        return 0;
    }

    return 0;
}

void *isr80h_command29_chwd(struct interrupt_frame *frame) {
    struct process *process = task_current()->process;

    void *user_space_buffer = task_get_stack_item(task_current(), 0);
    char raw_path[MAX_PATH];
    copy_string_from_task(task_current(), user_space_buffer, raw_path, sizeof(raw_path));

    char clean_path[MAX_PATH];
    if (get_full_path(process->cwd, raw_path, clean_path, sizeof(clean_path)) < 0) {
        return (void *)-ERROR_IO;
    }

    int fd = open(clean_path, "r", kernel_file_descriptors);
    if (!fd) {
        return (void *)-ERROR_IO;
    }
    close(fd, kernel_file_descriptors);

    strncpy(process->cwd, clean_path, sizeof(process->cwd) - 1);

    return (void *)0;
}

void *isr80h_command30_cwd(struct interrupt_frame *frame) {
    void *out = task_get_stack_item(task_current(), 0);
    uint16_t size = (size_t)task_get_stack_item(task_current(), 1);
    struct process *process = task_current()->process;

    char cwd[MAX_PATH];
    strcpy(cwd, process->cwd);

    task_page();
    strncpy((char *)out, task_current()->process->cwd, size - 1);
    kernel_page();
    return 0;
}

void *isr80h_command43_geteuid(struct interrupt_frame *frame) {
    return (void *)task_current()->process->uid;
}