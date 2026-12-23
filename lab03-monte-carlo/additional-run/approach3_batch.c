#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <time.h>

long long global_in_circle = 0;
pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;

typedef struct {
    long long points;
    unsigned int seed;
    long long batch_k;
} ThreadData;

void *monte_carlo_batch(void *arg) {
    ThreadData *data = (ThreadData *)arg;
    unsigned int seed = data->seed;
    long long local_hits = 0;
    long long k = data->batch_k;

    for (long long i = 1; i <= data->points; i++) {
        double x = (double)rand_r(&seed) / RAND_MAX * 2.0 - 1.0;
        double y = (double)rand_r(&seed) / RAND_MAX * 2.0 - 1.0;
        if (x * x + y * y <= 1.0) local_hits++;

        if (i % k == 0) {
            if (local_hits > 0) {
                pthread_mutex_lock(&mutex);
                global_in_circle += local_hits;
                pthread_mutex_unlock(&mutex);
                local_hits = 0;
            }
        }
    }
    if (local_hits > 0) {
        pthread_mutex_lock(&mutex);
        global_in_circle += local_hits;
        pthread_mutex_unlock(&mutex);
    }
    return NULL;
}

int main(int argc, char *argv[]) {
    if (argc < 4) {
        printf("Usage: %s <num_points> <num_threads> <batch_k>\n", argv[0]);
        return 1;
    }
    long long num_points = atoll(argv[1]);
    int num_threads = atoi(argv[2]);
    long long batch_k = atoll(argv[3]);

    pthread_t *threads = malloc(num_threads * sizeof(pthread_t));
    ThreadData *tdata = malloc(num_threads * sizeof(ThreadData));
    long long base_points = num_points / num_threads;
    long long remainder = num_points % num_threads;

    for (int i = 0; i < num_threads; i++) {
        tdata[i].points = base_points + (i < remainder ? 1 : 0);
        tdata[i].seed = 42 + i;
        tdata[i].batch_k = batch_k;
    }

    struct timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start);

    for (int i = 0; i < num_threads; i++)
        pthread_create(&threads[i], NULL, monte_carlo_batch, &tdata[i]);
    for (int i = 0; i < num_threads; i++)
        pthread_join(threads[i], NULL);

    clock_gettime(CLOCK_MONOTONIC, &end);
    double elapsed = (end.tv_sec - start.tv_sec) + (end.tv_nsec - start.tv_nsec) / 1e9;
    double pi = 4.0 * (double)global_in_circle / (double)num_points;
    printf("PI=%.6f TIME=%.6f\n", pi, elapsed);

    free(threads);
    free(tdata);
    pthread_mutex_destroy(&mutex);
    return 0;
}
