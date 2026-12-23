#include "fork_worker.h"

#include <inttypes.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>

enum { WORKER_COUNT = 2 };

static int run_round(const struct fork_worker workers[], const uint32_t jobs[])
{
    for (size_t i = 0; i < WORKER_COUNT; ++i) {
        if (fork_worker_submit(&workers[i], jobs[i]) == -1) {
            perror("fork_worker_submit");
            return -1;
        }
        printf("Assigned %" PRIu32 " to worker PID %jd\n",
               jobs[i], (intmax_t)workers[i].pid);
    }
    for (size_t i = 0; i < WORKER_COUNT; ++i) {
        uint64_t result;
        if (fork_worker_receive(&workers[i], &result) == -1) {
            perror("fork_worker_receive");
            return -1;
        }
        printf("Worker PID %jd returned %" PRIu64 "\n", (intmax_t)workers[i].pid, result);
        if (result != (uint64_t)jobs[i] * jobs[i]) {
            fputs("Incorrect worker result.\n", stderr);
            return -1;
        }
    }
    return 0;
}

int main(int argc, char *argv[])
{
    if (argc != 1) {
        fprintf(stderr, "Usage: %s\n", argv[0]);
        return EXIT_FAILURE;
    }

    struct sigaction action = { .sa_handler = SIG_IGN };
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGPIPE, &action, NULL) == -1) {
        perror("sigaction");
        return EXIT_FAILURE;
    }

    struct fork_worker workers[WORKER_COUNT];
    size_t started = 0;
    int status = EXIT_SUCCESS;
    for (; started < WORKER_COUNT; ++started) {
        if (fork_worker_start(workers, started) == -1) {
            perror("fork_worker_start");
            status = EXIT_FAILURE;
            break;
        }
        printf("Started worker PID %jd\n", (intmax_t)workers[started].pid);
    }

    const uint32_t jobs[][WORKER_COUNT] = { { 7, 11 }, { 13, 17 } };
    if (status == EXIT_SUCCESS &&
        (run_round(workers, jobs[0]) == -1 || run_round(workers, jobs[1]) == -1))
        status = EXIT_FAILURE;

    for (size_t i = 0; i < started; ++i) {
        if (fork_worker_stop(&workers[i]) == -1) {
            perror("fork_worker_stop");
            status = EXIT_FAILURE;
        } else {
            printf("Reaped worker PID %jd\n", (intmax_t)workers[i].pid);
        }
    }
    return status;
}
