#include "ramfs.h"
#include "sockfs.h"

#include "../file.h"
#include "../../../include/stdint.h"
#include "../../../include/status.h"
#include "../../../memory/kheap.h"
#include "../../../kernel.h"

struct socket_buffer {
    char *data;
    size_t capacity;
    size_t head;
    size_t tail;
    size_t len;
};

struct socket_connection {
    struct socket_buffer buffer_ab;
    struct socket_buffer buffer_ba;
    uint32_t references;

    //ONLY USED BY SERVER QUEUE
    struct socket_connection *next;
};

struct socket_server {
    //CONNECTION QUEUE
    struct socket_connection *socket_connection_head;
    struct socket_connection *socket_connection_tail;
    size_t socket_connection_count;
    
    //SERVER MAX CONNECTIONS IN QUEUE
    size_t backlog;
};

struct socket_endpoint {
    struct socket_connection *connection;
    kbool is_a;
};

struct socket {
    struct ramfs_file *file;

    //IF ENDPOINT
    struct socket_endpoint *endpoint;

    //IF SERVER
    struct socket_server *server;
};

int init_buffer(struct socket_buffer *buffer, size_t capacity) {
    buffer->data = kzalloc(capacity);
    if (!buffer->data) {
        return -ERROR_NO_MEM;
    }

    buffer->capacity = capacity;
    buffer->head = 0;
    buffer->tail = 0;
    buffer->len = 0;

    return 0;
}

struct socket_endpoint *create_endpoint_with_connection(void) {
    struct socket_endpoint *endpoint = kzalloc(sizeof(struct socket_endpoint));
    if (!endpoint) {
        return NULL;
    }

    endpoint->is_a = true;

    endpoint->connection = kzalloc(sizeof(struct socket_connection));
    if (!endpoint->connection) {
        goto clean;
    }

    if (init_buffer(&endpoint->connection->buffer_ab, SOCKET_BUFFER_SIZE) < 0) {
        goto clean;
    }
    
    if (init_buffer(&endpoint->connection->buffer_ba, SOCKET_BUFFER_SIZE) < 0) {
        goto clean;
    }

    return endpoint;

clean:
    if (endpoint->connection) {
        if (endpoint->connection->buffer_ab.data) {
            kfree(endpoint->connection->buffer_ab.data);
        }

        if (endpoint->connection->buffer_ba.data) {
            kfree(endpoint->connection->buffer_ba.data);
        }

        kfree(endpoint->connection);
    }

    kfree(endpoint);
    return NULL;
}

int socket_buffer_read(struct socket_buffer *buffer, char *out, size_t len) {
    if (len > buffer->len) {
        len = buffer->len;
    }

    int i = 0;
    for (; i < len; i++) {
        out[i] = buffer->data[buffer->head];
        buffer->head = (buffer->head + 1) % buffer->capacity;
        buffer->len--;
    }

    return i;
}

int socket_buffer_write(struct socket_buffer *buffer, char *in, size_t len) {
    size_t free = buffer->capacity - buffer->len;

    if (len > free) {
        len = free;
    }

    int i = 0;
    for (; i < len; i++) {
        buffer->data[buffer->tail] = in[i];
        buffer->tail = (buffer->tail + 1) % buffer->capacity;
        buffer->len++;
    }

    return i;
}

int socket_on_read(void *private, uint64_t offset, uint64_t size, uint64_t nmemb, char *out) {
    struct socket *socket = (struct socket *)private;
    if (!socket->endpoint) {
        return 0;
    }

    (void)offset;
    size_t len = size * nmemb;

    if (socket->endpoint->is_a) {
        //SOCKET A
        return socket_buffer_read(&socket->endpoint->connection->buffer_ba, out, len);
    } else {
        //SOCKET B
        return socket_buffer_read(&socket->endpoint->connection->buffer_ab, out, len);
    }
}

int socket_on_write(void *private, uint64_t offset, uint64_t size, uint64_t nmemb, const char *in) {
    struct socket *socket = (struct socket *)private;
    if (!socket->endpoint) {
        return 0;
    }

    (void)offset;
    size_t len = size * nmemb;

    if (socket->endpoint->is_a) {
        //SOCKET A
        return socket_buffer_write(&socket->endpoint->connection->buffer_ab, in, len);
    } else {
        //SOCKET B
        return socket_buffer_write(&socket->endpoint->connection->buffer_ba, in, len);
    }
}

int socket_on_close(void *private) {
    
}

int socket_on_open(void *private) {

}

void socket_cleanup(void *private) {
    struct socket *socket = (struct socket *)private;
    if (socket->endpoint) {
        kfree(socket->endpoint);
    }

    if (socket->server) {
        kfree(socket->server);
    }
}

int cannot_open(void *private) {
    (void)private;
    return -1;
}

int create_socket(const char *path) {    
    struct socket *socket = kzalloc(sizeof(struct socket));
    if (!socket) {
        return -ERROR_NO_MEM;
    }

    int res = kernel_create_function_ramfile(
        path,
        socket,
        0,
        FUNCTION_TYPE_STREAM,
        socket_cleanup,
        NULL,
        socket_on_close,
        socket_on_read,
        socket_on_write,
        "000",
        1,
        0000,
        true
    );

    return res;
}

int bind_socket(const char *path, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS], int fd) {
    struct file_descriptor_file *file = file_get_descriptor_file(file_descriptors, fd);
    if (!file) {
        return -1;
    }

    struct ramfs_file_descriptor *desc = file->private;
    if (!desc) {
        return -1;
    }

    struct ramfs_file *ramfile = desc->file;
    if (!ramfile) {
        return -1;
    }

    struct socket *socket = (struct socket *)ramfile->private;
    if (!socket) {
        return -1;
    }

    if (socket->endpoint) {
        return -1;
    }

    int res = kernel_create_function_ramfile(
        path,
        socket,
        0,
        FUNCTION_TYPE_STREAM,
        NULL,
        NULL,
        NULL,
        NULL,
        NULL,
        "000",
        0,
        0000,
        false
    );

    return res;
}

struct socket *get_socket_from_fd(struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS], int fd) {
    struct file_descriptor_file *file = file_get_descriptor_file(file_descriptors, fd);
    if (!file) {
        return NULL;
    }

    struct ramfs_file_descriptor *desc = file->private;
    if (!desc) {
        return NULL;
    }

    struct ramfs_file *ramfile = desc->file;
    if (!ramfile) {
        return NULL;
    }

    struct socket *socket = ramfile->private;
    if (!socket) {
        return NULL;
    }

    return socket;
}

int connect_socket(const char *path, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS], int fd) {
    int server_fd = open(path, "w+", kernel_file_descriptors);
    if (!server_fd) {
        return -1;
    }
    
    struct socket *server = get_socket_from_fd(kernel_file_descriptors, server_fd);
    close(server_fd, kernel_file_descriptors);

    struct socket *client = get_socket_from_fd(file_descriptors, fd);

    if (!server || !client) {
        return -1;
    }

    if (!server->server) {
        return -1;
    }

    if (server->server->socket_connection_count >= server->server->backlog) {
        return -1;
    }

    if (client->server || client->endpoint) {
        return -1;
    }

    client->endpoint = create_endpoint_with_connection();
    if (!client->endpoint) {
        return -ERROR_NO_MEM;
    }

    client->endpoint->is_a = true;
    
    if (server->server->socket_connection_tail) {
        server->server->socket_connection_tail->next = client->endpoint->connection;
    } else {
        server->server->socket_connection_head = client->endpoint->connection;
    }

    server->server->socket_connection_tail = client->endpoint->connection;
    server->server->socket_connection_count++;

    return ALL_OK;
}

int accept_socket(const char *path, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS], int fd) {
    struct socket *socket = get_socket_from_fd(file_descriptors, fd);
    if (!socket->server) {
        return -1;
    }

    if (!socket->server->socket_connection_head) {
        return 0;
    }

    struct socket_connection *node = socket->server->socket_connection_head;
    struct socket_connection *connection = node;
    socket->server->socket_connection_head = node->next;

    if (!socket->server->socket_connection_head) {
        socket->server->socket_connection_tail = NULL;
    }

    socket->server->socket_connection_count--;
    
    if (create_socket(path) < 0) {
        return -ERROR_NO_MEM;
    }

    int socket_endpoint_fd = open(path, "w+", kernel_file_descriptors);
    if (!socket_endpoint_fd) {
        return -1;
    }

    struct socket *socket_endpoint = get_socket_from_fd(kernel_file_descriptors, socket_endpoint_fd);
    close(socket_endpoint_fd, kernel_file_descriptors);

    if (!socket_endpoint) {
        return -1;
    }

    socket_endpoint->endpoint = kzalloc(sizeof(struct socket_endpoint));
    if (!socket_endpoint->endpoint) {
        return -ERROR_NO_MEM;
    }

    socket_endpoint->endpoint->is_a = false;
    socket_endpoint->endpoint->connection = connection;
    
    return ALL_OK;
}

int socket_server(int backlog, struct file_descriptor *file_descriptors[MAX_FILE_DESCRIPTORS], int fd) {
    struct socket *socket = get_socket_from_fd(file_descriptors, fd);
    if (socket->server || socket->endpoint) {
        return -1;
    }
    
    socket->server = kzalloc(sizeof(struct socket_server));
    if (!socket->server) {
        return -ERROR_NO_MEM;
    }

    socket->server->backlog = backlog;
    return 0;
}