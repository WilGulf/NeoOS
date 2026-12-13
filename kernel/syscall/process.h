#ifndef ISR80H_PROCESS_H
#define ISR80H_PROCESS_H

#include "../include/config.h"
#include "../include/stdint.h"

struct process_public {
    uint16_t id;
    uint8_t privilege;
    char filename[MAX_PATH];
};

struct process_credentials {
    uint32_t uid;
    uint32_t gid;
    uint8_t privilege;
};

struct interrupt_frame;

void *isr80h_command0_exit(struct interrupt_frame *frame);
void *isr80h_command11_get_process_arguments(struct interrupt_frame *frame);
void *isr80h_command12_system(struct interrupt_frame *frame);
void *isr80h_command14_fork(struct interrupt_frame *frame);
void *isr80h_command16_get_processes(struct interrupt_frame *frame);
void *isr80h_command17_terminate_process(struct interrupt_frame *frame);
void *isr80h_command29_chwd(struct interrupt_frame *frame);
void *isr80h_command30_cwd(struct interrupt_frame *frame);
void *isr80h_command43_geteuid(struct interrupt_frame *frame);

#endif