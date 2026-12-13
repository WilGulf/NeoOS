#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/types.h>
#include <pwd.h>

void declarations(void) {
    promise(PROMISE_FB | PROMISE_FS);
}

int main(void) {
    uid_t uid = geteuid();
    struct passwd *pw = getpwuid(uid);
    if (!pw) {
        return 1;
    }

    puts(pw->pw_name);
    return 0;
}