#ifndef GETOPT_H
#define GETOPT_H

extern char *optarg;
extern int optind;
extern int opterr;

#define no_argument 0
#define required_argument 1
#define optional_argument 2

int getopt(int argc, char **argv, const char *shortopts);

#endif