#include <stdlib.h>
#include <stdio.h>
#include <dirent.h>
#include <getopt.h>
#include <string.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <pwd.h>
#include <grp.h>

void declarations(void) {
    promise(PROMISE_FB | PROMISE_FS);
}

void mode_string(mode_t mode, char *str) {
    if (S_ISDIR(mode)) {
        str[0] = 'd';
    } else {
        str[0] = '-';
    }

    str[1] = (mode & S_IRUSR) ? 'r' : '-';
    str[2] = (mode & S_IWUSR) ? 'w' : '-';
    str[3] = (mode & S_IXUSR) ? 'x' : '-';
    
    str[4] = (mode & S_IRGRP) ? 'r' : '-';
    str[5] = (mode & S_IWGRP) ? 'w' : '-';
    str[6] = (mode & S_IXGRP) ? 'x' : '-';
    
    str[7] = (mode & S_IROTH) ? 'r' : '-';
    str[8] = (mode & S_IWOTH) ? 'w' : '-';
    str[9] = (mode & S_IXOTH) ? 'x' : '-';

    str[10] = '\0';
}

void size_string(uint64_t size, char *str, size_t max) {
    const char *suffix[] = { "B", "KB", "MB", "GB", "TB" };
    size_t length = sizeof(suffix) / sizeof(suffix[0]);

    double bytes = (double)size;
    size_t i = 0;
    
    while (bytes >= 1024.0 && i < length - 1) {
        bytes /= 1024.0;
        i++;
    }

    snprintf(str, max, "%d %s", (int)bytes, suffix[i]);
}

void print_long(const char *name, struct stat *st, bool human_readable, bool is_dir) {
    char modes[11];
    mode_string(st->st_mode, modes);

    struct passwd *pw = getpwuid(st->st_uid);
    struct group *gr = getgrgid(st->st_gid);
    const char *user = pw ? pw->pw_name : "?";
    const char *group = gr ? gr->gr_name : "?";

    if (human_readable) {
        char size[12];
        size_string(st->st_size, size, sizeof(size));

        if (is_dir) {
            printf("%s %s %s %s \033[34m%s\033[0m\n", modes, user, group, size, name);
        } else if (strchr(modes, 'x')) {
            printf("%s %s %s %s \033[34m%s\033[0m\n", modes, user, group, size, name);
        } else {
            printf("%s %s %s %s %s\n", modes, user, group, size, name);
        }
    } else {
        if (is_dir) {
            printf("%s %s %s %d \033[34m%s\033[0m\n", modes, user, group, st->st_size, name);
        } else if (strchr(modes, 'x')) {
            printf("%s %s %s %d \033[32m%s\033[0m\n", modes, user, group, st->st_size, name);
        } else {
            printf("%s %s %s %d %s\n", modes, user, group, st->st_size, name);
        }
    }
}

int main(int argc, char **argv) {
    int opt;

    bool show_all = false;
    bool human_readable = false;
    bool long_format = false;

    while ((opt = getopt(argc, argv, "ahl")) != -1) {
        switch (opt) {
            case 'a':
                show_all = true;
                break;

            case 'h':
                human_readable = true;
                break;

            case 'l':
                long_format = true;
                break;

            default:
                printf("usage: %s [-ahl] [path]\n", argv[0]);
                return 1;
        }
    }

    const char *path = (optind < argc) ? argv[optind] : ".";

    int dir = fopen(path, "r");
    if (!dir) {
        printf("Failed to open dir\n");
        return 1;
    }

    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        if (!show_all && entry->d_name[0] == '.') {
            continue;
        }

        char fullpath[MAX_PATH];
        snprintf(fullpath, sizeof(fullpath), "%s/%s", path, entry->d_name);

        struct stat st;
        if (lstat(fullpath, &st) != 0) {
            continue;
        }

        if (long_format) {
            print_long(entry->d_name, &st, human_readable, (entry->d_type == DIRENT_TYPE_DIR));
        } else {
            if (entry->d_type == DIRENT_TYPE_DIR) {
                printf("\033[34m%s\033[0m\n", entry->d_name);
            } else if (
                st.st_mode & S_IXUSR ||
                st.st_mode & S_IXGRP ||
                st.st_mode & S_IXOTH
            ) {
                printf("\033[32m%s\033[0m\n", entry->d_name);
            } else {
                printf("%s\n", entry->d_name);
            }
        }
    }

    fclose(dir);
    return 0;
}