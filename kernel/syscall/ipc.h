#ifndef ISR80H_SOCKET_H
#define ISR80H_SOCKET_H

struct interrupt_frame;

void *isr80h_command36_init_ramfile(struct interrupt_frame *frame);

void *isr80h_command38_socket(struct interrupt_frame *frame);
void *isr80h_command39_bind(struct interrupt_frame *frame);
void *isr80h_command40_accept(struct interrupt_frame *frame);
void *isr80h_command41_connect(struct interrupt_frame *frame);
void *isr80h_command42_server(struct interrupt_frame *frame);

#endif