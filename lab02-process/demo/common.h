#ifndef LAB_COMMON_H
#define LAB_COMMON_H
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
static inline void die(const char *s) { perror(s); exit(EXIT_FAILURE); }
static inline void reap(pid_t pid) {
    int status;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) die("waitpid");
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status)) {
        fprintf(stderr, "Child failed\n"); exit(EXIT_FAILURE);
    }
}
#endif
