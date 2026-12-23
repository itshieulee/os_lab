#include "common.h"
#include <sys/shm.h>
#define KEY 0x2452330
int main(void) {
    int id = shmget(KEY, 1000, IPC_CREAT | 0600);
    if (id < 0) die("shmget");
    char *mem = shmat(id, NULL, 0);
    if (mem == (void *)-1) die("shmat");
    printf("PID=%ld shmid=%d address=%p\n", (long)getpid(), id, (void *)mem);

    puts("Reader before writer:");
    printf("content=%.*s\n", 999, mem);
    puts("Run writer in terminal B, then press Enter here.");
    getchar();
    printf("content=%.*s\n", 999, mem);
    if (shmdt(mem) < 0) die("shmdt");
    if (shmctl(id, IPC_RMID, NULL) < 0) die("shmctl");
return 0;
}
