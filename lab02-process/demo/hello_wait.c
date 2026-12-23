#include "common.h"
int main(void) {
    printf("Hello world. PID=%ld PPID=%ld. Press Enter to exit.\n",
           (long)getpid(), (long)getppid());
    getchar();
    return 0;
}
