#ifndef FORK_WORKER_H
#define FORK_WORKER_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

struct fork_worker {
    pid_t pid;
    int command_fd;
    int result_fd;
};

int fork_worker_start(struct fork_worker workers[], size_t index);
int fork_worker_submit(const struct fork_worker *worker, uint32_t value);
int fork_worker_receive(const struct fork_worker *worker, uint64_t *result);
int fork_worker_stop(struct fork_worker *worker);

#endif
