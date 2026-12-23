#include "common.h"
#include <stdint.h>
int glo_init_data = 99;
int glo_noninit_data;
static void func(void) {
    int local_data = 10;
    int *heap = malloc(1024 * sizeof *heap);
    if (!heap) die("malloc");
    heap[0] = 123;
    printf("PID=%ld\ndata=%p\nbss=%p\ntext=0x%lx\nstack=%p\nheap=%p\n",
           (long)getpid(), (void *)&glo_init_data, (void *)&glo_noninit_data,
           (unsigned long)(uintptr_t)&func, (void *)&local_data, (void *)heap);
    puts("Press Enter after inspecting /proc/PID/maps");
    getchar();
    free(heap);
}
int main(void) { func(); return 0; }
