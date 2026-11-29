#ifndef STDLIB_H
#define STDLIB_H

#include "promise.h"
#include <stddef.h>

typedef unsigned char uint8_t;
typedef unsigned short uint16_t;
typedef unsigned int uint32_t;

void exit();

void *malloc(size_t size);
void free(void *ptr);

int promise(int promise);

int chwd(const char *path);
void get_cwd(char *buf, size_t size);

struct kernel_info;

struct command_argument {
    char argument[512];
    struct command_argument *next;
};

struct process_arguments {
    int argc;
    char **argv;
};

struct process {
    uint16_t id;
    uint8_t privilege;
    char filename[108];
};

struct process_credentials {
    uint32_t uid;
    uint32_t gid;
    uint8_t privilege;
};

struct command_argument *parse_command(const char *command, int max);
void process_get_arguments(struct process_arguments *arguments);

int system(const char *command, struct process_credentials *credentials);
int fork(const char *command, struct process_credentials *credentials);

int drop_privilege(uint8_t privilege);

void get_processes(void *out_ptr, uint16_t max);
void kill(uint16_t id);

uint32_t get_ticks_ms(void);

#endif