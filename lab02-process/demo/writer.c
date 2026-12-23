#include "common.h"
#include <sys/shm.h>
#define KEY 0x2452330
int main(void) {
    int id = shmget(KEY, 1000, IPC_CREAT | 0600);
    if (id < 0) die("shmget");
    char *mem = shmat(id, NULL, 0);
    if (mem == (void *)-1) die("shmat");
    printf("PID=%ld shmid=%d address=%p\n", (long)getpid(), id, (void *)mem);

    snprintf(mem, 1000, "hello world from writer");
    printf("content=%s\n", mem);
    if (shmdt(mem) < 0) die("shmdt");
return 0;
}
