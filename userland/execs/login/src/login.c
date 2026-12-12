#include <stdlib.h>
#include <stdio.h>
#include <memory.h>
#include <string.h>
#include <promise.h>

void declarations(void) {
    promise(PROMISE_FB | PROMISE_INPUT | PROMISE_EXEC | PROMISE_FS);
}

struct user {
    char name[32];
    uint32_t uid;
    uint32_t gid;
    char home[MAX_PATH];

    struct user *next;
};

struct user *first_user = NULL;

int load_password(void) {
    int fd = fopen("@:/sys/password", "r");
    if (!fd) {
        return -1;
    }

    char line[256];
    while (fgets(line, sizeof(line), fd)) {
        struct user *new = malloc(sizeof(struct user));
        if (!new) {
            printf("Malloc failed\n");
            return -1;
        }

        new->next = NULL;

        char *token = strtok(line, ":");
        if (!token) {
            free(new);
            continue;
        }
        strncpy(new->name, token, sizeof(new->name) - 1);

        token = strtok(NULL, ":");
        if (!token) {
            free(new);
            continue;
        }
        new->uid = atoi(token);

        token = strtok(NULL, ":");
        if (!token) {
            free(new);
            continue;
        }
        new->gid = atoi(token);

        token = strtok(NULL, ":");
        if (!token) {
            free(new);
            continue;
        }
        strncpy(new->home, token, sizeof(new->home) - 1);

        if (!first_user) {
            first_user = new;
        } else {
            struct user *curr = first_user;
            while (curr) {
                if (curr->next) {
                    curr = curr->next;
                } else {
                    curr->next = new;
                    break;
                }
            }
        }
    }

    return 0;
}

int main(int argc, char **argv) {
    clear();

    if (load_password() < 0) {
        printf("Failed to load users\n");
    }

    printf("login: ");

    char name[32] = "";
    int name_i = 0;

    int c;
    while (1) {
        c = getkey();
        
        if (c) {
            if (c == '\n') {
                name[name_i] = '\0';

                struct user *curr = first_user;
                while (curr) {
                    if (strcmp(curr->name, name) == 0) {
                        struct process_credentials credentials = {0};
                        credentials.privilege = 3;
                        credentials.uid = curr->uid;
                        credentials.gid = curr->gid;
                        
                        fork("@:/execs/sh", &credentials);
                        
                        while (1) {}
                    }

                    curr = curr->next;
                }

                clear();
                memset(name, 0, sizeof(name));
                name_i = 0;
                printf("login: ");
            } else {
                if (name_i > 30) {
                    clear();
                    memset(name, 0, sizeof(name));
                    name_i = 0;
                    printf("login: ");
                }

                putchar(c);
                name[name_i] = c;
                name_i++;
            }
        }
    }
}