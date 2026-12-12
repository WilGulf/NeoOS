#ifndef ISR80H_PRIVILEGE_H
#define ISR80H_PRIVILEGE_H

#include "../include/stdint.h"
#include "../task/process.h"

kbool check_allowed_with_privilege(struct process *process, uint8_t privilege);
void privilege_insufficient(struct process *process);

struct interrupt_frame;

void *isr80h_command2_drop_privilege(struct interrupt_frame *frame);

#endif