#include "stdio.h"

#include "sys/stat.h"
#include "stdarg.h"
#include "string.h"
#include "memory.h"

extern int open(const char *filename, const char *mode);
extern void close(int fd);
extern int read(void *buffer, size_t size, size_t count, int fd);
extern int stat(int fd, struct stat *stat_out);
extern size_t write(const void *in, size_t size, size_t nmemb, int fd);
extern int seek(int fd, int offset, FILE_SEEK_MODE whence);
extern int setpriv(const char *filename, const char *privilege);
extern int setprom(const char *filename, uint64_t promises);

extern void print(const char *msg);

int puts(const char *s) {
    print(s);
    return 0;
}

void prntnum(unsigned long n, int base, char sign, char *outbuf);

int vsprintf(char *out, const char *fmt, va_list arg_ptr) {
    const char *p;
    char *sval;
    char *integer;
    char *hexa;
    int cval, ival;

    char buffer[1024];
    int buffer_i = 0;

    for (p = fmt; *p; p++) {
        if (buffer_i >= 1022) {
            break;
        }

        if (*p != '%') {
            buffer[buffer_i++] = *p;
            continue;
        }

        switch(*++p) {
            case 'd':
                ival = va_arg(arg_ptr, int);
                integer = itoa(ival);
                while (*integer && buffer_i < 1022) {
                    buffer[buffer_i++] = *integer++;
                }
                
                break;

            case 's':
                sval = va_arg(arg_ptr, char *);
                while (*sval && buffer_i < 1022) {
                    buffer[buffer_i++] = *sval++;
                }

                break;

            case 'c':
                cval = va_arg(arg_ptr, int);
                buffer[buffer_i++] = (char)cval;
                break;

            case 'f':
                break;

            case 'x': {
                break;
            }

            default:
                buffer[buffer_i++] = *p;
                break;
        }
    }

    buffer[buffer_i] = '\0';

    memcpy(out, buffer, buffer_i + 1);

    return 0;
}

int sprintf(char *out, char *fmt, ...) {
    va_list args;
    va_start(args, fmt);

    vsprintf(out, fmt, args);

    va_end(args);
    return 0;
}

int snprintf(char *out, size_t len, char *fmt, ...) {
    char message[1024];

    va_list args;
    va_start(args, fmt);
    vsprintf(message, fmt, args);
    va_end(args);

    size_t written = strlen(message);

    if (len > 0) {
        size_t to_copy = (written < len - 1) ? written : len - 1;
        memcpy(out, message, to_copy);
        out[to_copy] = '\0';
    }

    return (int)written;
}

int printf(const char *fmt, ...) {
    char message[1024];

    va_list args;
    va_start(args, fmt);
    vsprintf(message, fmt, args);
    va_end(args);

    print(message);

    return 0;
}

char *itoa(int i) {
    int i2 = i;
    static char text[12];
    int textpos = 0;

    if (i == 0) {
        text[textpos++] = '0';
    }

    if (i < 0) {
        text[textpos++] = '-';
        i2 = -i;
    }

    while (i2) {
        text[textpos++] = '0' + (i2 % 10);
        i2 /= 10;
    }

    text[textpos] = '\0';

    int a = (text[0] == '-') ? 1 : 0;
    for (int b = textpos - 1; a < b; a++, b--) {
        char tmp = text[a];
        text[a] = text[b];
        text[b] = tmp;
    }

    return text;
}

int atoi(const char *str) {
    int res = 0;
    int i = 0;

    while (str[i] != '\0') {
        res = res * 10 + (str[i] - '0');
        i++;
    }

    return res;
}

void prntnum(unsigned long num, int base, char sign, char *outbuf)
{

    int i = 12;
    int j = 0;

    do{
        outbuf[i] = "0123456789ABCDEF"[num % base];
        i--;
        num = num/base;
    }while( num > 0);

    if(sign != ' '){
        outbuf[0] = sign;
        ++j;
    }

    while( ++i < 13){
       outbuf[j++] = outbuf[i];
    }

    outbuf[j] = 0;

}

int fopen(const char *filename, const char *mode) {
    return open(filename, mode);
}

void fclose(int fd) {
    close(fd);
}

int fread(void *buffer, size_t size, size_t count, int fd) {
    return read(buffer, size, count, fd);
}

int fstat(int fd, struct stat *buf) {
    return stat(fd, buf);
}

size_t fwrite(const void *in, size_t size, size_t nmemb, int fd) {
    return write(in, size, nmemb, fd);
}

int fseek(int fd, int offset, FILE_SEEK_MODE whence) {
    return seek(fd, offset, whence);
}

int fsetpriv(const char *filename, const char *privilege) {
    return setpriv(filename, privilege);
}

int fsetprom(const char *filename, uint64_t promises) {
    return setprom(filename, promises);
}

char *fgets(char *str, int size, int fd) {
    if (!str || size <= 1) {
        return 0;
    }

    int i = 0;
    while (i < size - 1) {
        char c;
        
        if (fread(&c, 1, 1, fd) != 1) {
            if (i == 0) {
                return 0;
            }

            break;
        }

        str[i++] = c;

        if (c == '\n') {
            break;
        }
    }

    str[i] = '\0';
    return str;
}