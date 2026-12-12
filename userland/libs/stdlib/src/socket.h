#ifndef SOCKET_H
#define SOCKET_H

#include "stddef.h"

int init_ramfile(size_t size);
int socket();
int bind(int fd, const char *path);
int accept(int fd);
int connect(int fd, const char *path);
int server(int fd, int backlog);

#endif