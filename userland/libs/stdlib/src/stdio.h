#ifndef STDIO_H
#define STDIO_H

#include "stdint.h"
#include "stdbool.h"
#include "stddef.h"
#include "va_list.h"

#define MAX_PATH 108

struct file_stat {
    uint32_t uid;
    uint32_t gid;

    uint16_t mode;

    uint64_t size;
};

typedef unsigned int FILE_SEEK_MODE;
enum {
    SEEK_SET,
    SEEK_CUR,
    SEEK_END,
};

char *itoa(int i);
int atoi(const char *str);

int printf(const char *fmt, ...);
int snprintf(char *out, size_t len, char *fmt, ...);
int sprintf(char *out, char *fmt, ...);
int vsprintf(char *out, const char *fmt, va_list arg_ptr);

void putchar(char c);
int getkey();
void clear();

int fopen(const char *filename, const char *mode);
void fclose(int fd);
int fread(void *buffer, size_t size, size_t count, int fd);
int fstat(int fd, struct file_stat *stat_out);
size_t fwrite(const void *in, size_t size, size_t nmemb, int fd);
int remove(const char *filename);
int create(const char *filename);
int fseek(int fd, int offset, FILE_SEEK_MODE whence);
int fsetpriv(const char *filename, const char *privilege);
int fsetprom(const char *filename, uint64_t promises);

int chmod(const char *filename, uint16_t mode);

char *fgets(char *str, int size, int fd);

void set_fb_cursor(bool enabled);

#endif