#define _POSIX_C_SOURCE 200809L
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

int main(int argc, char **argv)
{
    unsigned long long n;
    if (argc != 2 || !parse_positive(argv[1], UINT32_MAX, &n)) {
        fprintf(stderr, "Usage: %s n (1 <= n <= %u)\n",
                argv[0], (unsigned int)UINT32_MAX);
        return EXIT_FAILURE;
    }

    struct timespec start, end;
    read_clock(&start);
    unsigned long long total = sum_range(1, n);
    read_clock(&end);

    print_result(total, start, end);
    return EXIT_SUCCESS;
}
