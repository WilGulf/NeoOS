#ifndef ISR80H_FS_H
#define ISR80H_FS_H

#include "../include/stdint.h"

struct process;
struct interrupt_frame;

kbool can_read(uint16_t file_mode, uint32_t file_owner, uint32_t file_group, struct process *process);
kbool can_write(uint16_t file_mode, uint32_t file_owner, uint32_t file_group, struct process *process);
kbool can_execute(uint16_t file_mode, uint32_t file_owner, uint32_t file_group, struct process *process);

void *isr80h_command18_open(struct interrupt_frame *frame);
void *isr80h_command19_close(struct interrupt_frame *frame);
void *isr80h_command20_read(struct interrupt_frame *frame);
void *isr80h_command21_stat(struct interrupt_frame *frame);
void *isr80h_command22_seek(struct interrupt_frame *frame);
void *isr80h_command27_write(struct interrupt_frame *frame);
void *isr80h_command26_remove(struct interrupt_frame *frame);
void *isr80h_command28_readdir(struct interrupt_frame *frame);
void *isr80h_command31_create(struct interrupt_frame *frame);
void *isr80h_command32_mkdir(struct interrupt_frame *frame);
void *isr80h_command35_chmod(struct interrupt_frame *frame);

void *isr80h_command33_setpriv(struct interrupt_frame *frame);
void *isr80h_command34_setprom(struct interrupt_frame *frame);
void *isr80h_command37_addfd(struct interrupt_frame *frame);

void *isr80h_command44_lstat(struct interrupt_frame *frame);

#endif