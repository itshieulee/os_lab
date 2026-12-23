#include <stdio.h>
#include <stdlib.h>
#include <time.h>

int main(int argc, char *argv[]) {
    if (argc < 2) {
        printf("Usage: %s <num_points>\n", argv[0]);
        return 1;
    }
    long long num_points = atoll(argv[1]);
    long long in_circle = 0;
    unsigned int seed = 42;

    struct timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start);

    for (long long i = 0; i < num_points; i++) {
        double x = (double)rand_r(&seed) / RAND_MAX * 2.0 - 1.0;
        double y = (double)rand_r(&seed) / RAND_MAX * 2.0 - 1.0;
        if (x * x + y * y <= 1.0) in_circle++;
    }

    clock_gettime(CLOCK_MONOTONIC, &end);
    double elapsed = (end.tv_sec - start.tv_sec) + (end.tv_nsec - start.tv_nsec) / 1e9;
    double pi = 4.0 * (double)in_circle / (double)num_points;
    printf("PI=%.6f TIME=%.6f\n", pi, elapsed);
    return 0;
}
