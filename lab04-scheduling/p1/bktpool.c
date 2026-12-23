#include "bktpool.h"

#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdlib.h>

struct task {
    unsigned int id;
    void (*func)(void *);
    void *arg;
    struct task *next;
};

enum worker_state { IDLE, RESERVED, ASSIGNED, DISPATCHED };

struct worker {
    pthread_t thread;
    unsigned int id;
    enum worker_state state;
    struct task *task;
};

static struct worker workers[MAX_WORKER];
static struct task *tasks;
static unsigned int next_task_id;
static unsigned int worker_count;
static unsigned int idle_queue[MAX_WORKER];
static unsigned int idle_head;
static unsigned int idle_count;
static unsigned int pending;
static bool stopping;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;

static void enqueue_idle(unsigned int id)
{
    unsigned int tail = (idle_head + idle_count) % MAX_WORKER;
    idle_queue[tail] = id;
    ++idle_count;
}

static void *worker_main(void *arg)
{
    struct worker *worker = arg;

    pthread_mutex_lock(&lock);
    for (;;) {
        while (worker->state != DISPATCHED && !stopping)
            pthread_cond_wait(&changed, &lock);
        if (worker->state != DISPATCHED)
            break;

        struct task *task = worker->task;
        pthread_mutex_unlock(&lock);
        task->func(task->arg);
        pthread_mutex_lock(&lock);

        worker->task = NULL;
        worker->state = IDLE;
        enqueue_idle(worker->id);
        --pending;
        pthread_cond_broadcast(&changed);
    }
    pthread_mutex_unlock(&lock);
    return NULL;
}

int bktpool_init(void)
{
    if (worker_count != 0) {
        errno = EALREADY;
        return -1;
    }

    for (unsigned int i = 0; i < MAX_WORKER; ++i) {
        workers[i] = (struct worker){ .id = i, .state = IDLE };
        int error = pthread_create(&workers[i].thread, NULL, worker_main, &workers[i]);
        if (error != 0) {
            bktpool_destroy();
            errno = error;
            return -1;
        }
        ++worker_count;
        enqueue_idle(i);
    }
    return 0;
}

int bktask_init(unsigned int *task_id, void (*func)(void *), void *arg)
{
    if (worker_count == 0 || task_id == NULL || func == NULL) {
        errno = EINVAL;
        return -1;
    }
    if (next_task_id == UINT_MAX) {
        errno = EOVERFLOW;
        return -1;
    }

    struct task *task = malloc(sizeof *task);
    if (task == NULL)
        return -1;
    *task = (struct task){ next_task_id++, func, arg, tasks };
    tasks = task;
    *task_id = task->id;
    return 0;
}

int bkwrk_get_worker(void)
{
    /* TODO Implement the scheduler to select the resource entity
     * The return value is the ID of the worker which is not currently
     * busy or wrkid_busy[1] == 0
     */
    pthread_mutex_lock(&lock);
    if (idle_count == 0) {
        pthread_mutex_unlock(&lock);
        errno = EAGAIN;
        return -1;
    }

    unsigned int id = idle_queue[idle_head];
    idle_head = (idle_head + 1) % MAX_WORKER;
    --idle_count;
    workers[id].state = RESERVED;
    pthread_mutex_unlock(&lock);
    return (int)id;
}

int bktask_assign_worker(unsigned int task_id, unsigned int worker_id)
{
    pthread_mutex_lock(&lock);
    if (worker_id >= worker_count || workers[worker_id].state != RESERVED) {
        pthread_mutex_unlock(&lock);
        errno = EINVAL;
        return -1;
    }

    struct task *task = tasks;
    while (task != NULL && task->id != task_id)
        task = task->next;
    if (task == NULL) {
        workers[worker_id].state = IDLE;
        enqueue_idle(worker_id);
        pthread_mutex_unlock(&lock);
        errno = EINVAL;
        return -1;
    }

    workers[worker_id].task = task;
    workers[worker_id].state = ASSIGNED;
    pthread_mutex_unlock(&lock);
    return 0;
}

int bkwrk_dispatch_worker(unsigned int worker_id)
{
    pthread_mutex_lock(&lock);
    if (worker_id >= worker_count || workers[worker_id].state != ASSIGNED) {
        pthread_mutex_unlock(&lock);
        errno = EINVAL;
        return -1;
    }

    workers[worker_id].state = DISPATCHED;
    ++pending;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);
    return 0;
}

void bktpool_wait(void)
{
    pthread_mutex_lock(&lock);
    while (pending != 0)
        pthread_cond_wait(&changed, &lock);
    pthread_mutex_unlock(&lock);
}

void bktpool_destroy(void)
{
    pthread_mutex_lock(&lock);
    stopping = true;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);

    for (unsigned int i = 0; i < worker_count; ++i)
        pthread_join(workers[i].thread, NULL);
    while (tasks != NULL) {
        struct task *next = tasks->next;
        free(tasks);
        tasks = next;
    }

    worker_count = 0;
    next_task_id = 0;
    idle_head = 0;
    idle_count = 0;
    stopping = false;
}
