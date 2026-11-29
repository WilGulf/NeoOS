#ifndef INCLUDE_IO_H
#define INCLUDE_IO_H

#include "../../include/stdint.h"
#include "../../include/va_list.h"

void outb(uint16_t port, uint8_t data);
void outw(uint16_t port, uint16_t data);
void outl(uint16_t port, uint32_t data);

uint8_t inb(uint16_t port);
uint16_t inw(uint16_t port);
uint16_t inl(uint16_t port);

#define IA32_EFER 0xC0000080
#define IA32_STAR 0xC0000081
#define IA32_LSTAR 0xC0000082
#define IA32_FMASK 0xC0000084

uint64_t rdmsr(uint32_t msr);
void wrmsr(uint32_t msr, uint64_t value);

void putc(char c);

int klogf(const char *fmt, ...);
int kprintf(const char *fmt, ...);
int snprintf(char *out, size_t len, char *fmt, ...);
int sprintf(char *out, char *fmt, ...);
int vsprintf(char *out, const char *fmt, va_list arg_ptr);

#endif