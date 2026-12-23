#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static int parse_positive(const char *text, unsigned long long max, unsigned long long *value)
{
    for (const char *p = text; *p; ++p) {
        if (*p < '0' || *p > '9')
            return 0;
    }

    errno = 0;
    unsigned long long number = strtoull(text, NULL, 10);
    if (errno != 0 || number == 0 || number > max)
        return 0;

    *value = number;
    return 1;
}

static unsigned long long sum_range(unsigned long long first, unsigned long long last)
{
    unsigned long long sum = 0;
    for (unsigned long long i = first; i <= last; ++i)
        sum += i;
    return sum;
}

static void read_clock(struct timespec *time)
{
    if (clock_gettime(CLOCK_MONOTONIC, time) == -1) {
        perror("clock_gettime");
        exit(EXIT_FAILURE);
    }
}

static void print_result(unsigned long long sum, struct timespec start,
                         struct timespec end)
{
    double seconds = (double)(end.tv_sec - start.tv_sec)
                   + (double)(end.tv_nsec - start.tv_nsec) / 1e9;
    printf("sum=%llu\ntime_seconds=%.9f\n", sum, seconds);
}

/* Give the first n % workers workers one extra term each. */
static unsigned long long sum_chunk(unsigned long long n, unsigned long long workers, unsigned long long index)
{
    unsigned long long base = n / workers;
    unsigned long long remainder = n % workers;
    unsigned long long extra_before = remainder;
    if (index < remainder)
        extra_before = index;

    unsigned long long first = 1 + index * base + extra_before;
    unsigned long long length = base;
    if (index < remainder)
        ++length;
    return sum_range(first, first + length - 1);
}

int main(int argc, char **argv)
{
    unsigned long long n, workers;
    if (argc != 3 || !parse_positive(argv[2], UINT32_MAX, &n)
                  || !parse_positive(argv[1], n, &workers)) {
        fprintf(stderr, "Usage: %s p n (1 <= p <= n <= %u)\n",
                argv[0], (unsigned int)UINT32_MAX);
        return EXIT_FAILURE;
    }

    struct timespec start, end;
    read_clock(&start);

    if (workers > SIZE_MAX / sizeof(unsigned long long)) {
        fprintf(stderr, "Too many workers for the shared result array\n");
        return EXIT_FAILURE;
    }

    pid_t *pids = calloc(workers, sizeof *pids);
    if (!pids) {
        perror("calloc");
        return EXIT_FAILURE;
    }

    /* One shared result slot per child, inherited across fork(). */
    size_t bytes = workers * sizeof(unsigned long long);
    unsigned long long *partial = mmap(NULL, bytes, PROT_READ | PROT_WRITE,
                             MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (partial == MAP_FAILED) {
        perror("mmap");
        free(pids);
        return EXIT_FAILURE;
    }

    unsigned long long started = 0;
    for (; started < workers; ++started) {
        pid_t pid = fork();
        if (pid == -1) {
            perror("fork");
            break;
        }
        if (pid == 0) {
            partial[started] = sum_chunk(n, workers, started);
            _exit(EXIT_SUCCESS);
        }
        pids[started] = pid;
    }

    unsigned long long total = 0;
    int failed = started != workers;
    for (unsigned long long i = 0; i < started; ++i) {
        int status;
        pid_t pid;
        do {
            pid = waitpid(pids[i], &status, 0);
        } while (pid == -1 && errno == EINTR);

        if (pid == -1) {
            perror("waitpid");
            failed = 1;
        } else if (!WIFEXITED(status) || WEXITSTATUS(status) != EXIT_SUCCESS) {
            fprintf(stderr, "Worker %llu failed\n", i);
            failed = 1;
        } else {
            total += partial[i];
        }
    }

    if (munmap(partial, bytes) == -1) {
        perror("munmap");
        failed = 1;
    }
    free(pids);
    if (failed)
        return EXIT_FAILURE;

    read_clock(&end);
    print_result(total, start, end);
    return EXIT_SUCCESS;
}
