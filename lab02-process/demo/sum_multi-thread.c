#define _POSIX_C_SOURCE 200809L
#include <pthread.h>
#include <string.h>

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

struct Job {
    unsigned long long n;
    unsigned long long workers;
    unsigned long long index;
    unsigned long long partial;
};

static void *run_job(void *argument)
{
    struct Job *job = argument;
    job->partial = sum_chunk(job->n, job->workers, job->index);
    return NULL;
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

    pthread_t *threads = calloc(workers, sizeof *threads);
    struct Job *jobs = calloc(workers, sizeof *jobs);
    if (!threads || !jobs) {
        perror("calloc");
        free(threads);
        free(jobs);
        return EXIT_FAILURE;
    }

    unsigned long long started = 0;
    for (; started < workers; ++started) {
        jobs[started].n = n;
        jobs[started].workers = workers;
        jobs[started].index = started;
        int error = pthread_create(&threads[started], NULL, run_job,
                                   &jobs[started]);
        if (error != 0) {
            fprintf(stderr, "pthread_create: %s\n", strerror(error));
            break;
        }
    }

    unsigned long long total = 0;
    int join_failed = 0;
    for (unsigned long long i = 0; i < started; ++i) {
        int error = pthread_join(threads[i], NULL);
        if (error != 0) {
            fprintf(stderr, "pthread_join: %s\n", strerror(error));
            join_failed = 1;
        } else {
            total += jobs[i].partial;
        }
    }

    /* A failed join leaves the worker's lifetime unknown. */
    if (join_failed)
        return EXIT_FAILURE;

    free(jobs);
    free(threads);
    if (started != workers)
        return EXIT_FAILURE;

    read_clock(&end);
    print_result(total, start, end);
    return EXIT_SUCCESS;
}
