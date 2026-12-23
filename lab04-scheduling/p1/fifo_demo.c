#include "bktpool.h"

#include <stdio.h>
#include <stdlib.h>

struct demo_task {
    unsigned int id;
    int worker_id;
    int value;
};

static void execute_task(void *arg)
{
    const struct demo_task *task = arg;
    printf("Worker %d completed task %u (value %d)\n",
           task->worker_id, task->id, task->value);
}

static int schedule(struct demo_task *task, int expected_worker)
{
    if (bktask_init(&task->id, execute_task, task) == -1)
        return -1;
    task->worker_id = bkwrk_get_worker();
    if (task->worker_id == -1)
        return -1;
    if (task->worker_id != expected_worker) {
        fprintf(stderr, "FIFO error: expected worker %d, got %d\n",
                expected_worker, task->worker_id);
        return -1;
    }

    unsigned int worker_id = (unsigned int)task->worker_id;
    if (bktask_assign_worker(task->id, worker_id) == -1)
        return -1;
    printf("FIFO selected worker %u for task %u\n", worker_id, task->id);
    return bkwrk_dispatch_worker(worker_id);
}

int main(int argc, char *argv[])
{
    if (argc != 1) {
        fprintf(stderr, "Usage: %s\n", argv[0]);
        return EXIT_FAILURE;
    }
    if (bktpool_init() == -1) {
        perror("bktpool_init");
        return EXIT_FAILURE;
    }

    struct demo_task tasks[] = {
        { .value = 1 }, { .value = 2 }, { .value = 5 }, { .value = 8 }
    };
    int status = EXIT_SUCCESS;
    for (int i = 0; i < 4; ++i) {
        if (i == 3) {
            bktpool_wait();
            puts("Workers 0-2 have returned to the tail of the idle queue.");
        }
        if (schedule(&tasks[i], i) == -1) {
            status = EXIT_FAILURE;
            break;
        }
    }
    bktpool_destroy();
    if (status == EXIT_SUCCESS)
        puts("All worker threads joined.");
    else
        fputs("Could not schedule a demo task.\n", stderr);
    return status;
}
