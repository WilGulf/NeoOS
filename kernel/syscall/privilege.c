#include "privilege.h"

#include "promise.h"
#include "../include/util.h"
#include "../task/task.h"
#include "../task/process.h"
#include "../include/status.h"
#include "../drivers/io/io.h"

kbool check_allowed_with_privilege(struct process *process, uint8_t privilege) {
    if (process->privilege > privilege) {
        klogf("Process privilege not sufficient\n");
        klogf("Process Terminated\n");
        process_terminate(process);
        task_next();
        return 0;
    }
    
    return 1;
}

void privilege_insufficient(struct process *process) {
    if (!process) {
        return;
    }

    klogf("Process privilege not sufficient\n");
    klogf("Process Terminated\n");
    process_terminate(process);
    task_next();
}

void *isr80h_command2_drop_privilege(struct interrupt_frame *frame) {
    uint8_t privilege = (uint8_t)task_get_stack_item(task_current(), 0);
    if (privilege < task_current()->process->privilege) {
        process_terminate(task_current()->process);
        task_next();
        return 0;
    }
    
    task_current()->process->privilege = privilege;
}