#include "common.h"
int main(void) {
    setbuf(stdout, NULL);
    pid_t child = fork();
    if (child < 0) die("fork");
    printf("%s PID=%ld PPID=%ld\n", child ? "Parent" : "Child",
           (long)getpid(), (long)getppid());
    if (!child) {
        sleep(20);
        _exit(0);
    }
    reap(child);
    return 0;
}
