#ifndef SOCKFS_H
#define SOCKFS_H

#define SOCKET_BUFFER_SIZE 4096

#include "../file.h"

int create_socket(const char *path);
int bind_socket(const char *path, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS], int fd);
int connect_socket(const char *path, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS], int fd);
int accept_socket(const char *path, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS], int fd);
int socket_server(int backlog, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS], int fd);

#endif