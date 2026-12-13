#include "getopt.h"

#include "stdio.h"

int optind = 1;
int opterr = 1;
char *optarg = NULL;

int getopt(int argc, char **argv, const char *shortopts) {
    static char *nextchar = NULL;
    
    if (nextchar == NULL || *nextchar == '\0') {
        nextchar = NULL;
        
        if (optind >= argc) {
            return -1;
        }

        char *arg = argv[optind];

        if (arg[0] != '-' || arg[1] == '\0') {
            return -1;
        }

        if (arg[1] == '-' && arg[2] == '\0') {
            optind++;
            return -1;
        }

        nextchar = arg + 1;
    }

    char opt = *nextchar++;

    if (*nextchar == '\0') {
        nextchar = NULL;
        optind++;
    }

    for (int i = 0; shortopts[i]; i++) {
        if (shortopts[i] == opt) {
            return opt;
        }
    }

    return '?';
}