#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { WORKERS = 3 };

struct chunk {
    const int *values;
    size_t begin;
    size_t end;
    long sum;
};

static void *sum_chunk(void *arg)
{
    struct chunk *chunk = arg;
    long sum = 0;
    for (size_t i = chunk->begin; i < chunk->end; ++i)
        sum += chunk->values[i];
    chunk->sum = sum;
    return NULL;
}

int main(int argc, char *argv[])
{
    if (argc != 1) {
        fprintf(stderr, "Usage: %s\n", argv[0]);
        return EXIT_FAILURE;
    }

    const int values[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13 };
    const size_t count = sizeof values / sizeof values[0];
    pthread_t threads[WORKERS];
    struct chunk chunks[WORKERS];
    size_t created = 0;
    int status = EXIT_SUCCESS;

    for (; created < WORKERS; ++created) {
        chunks[created] = (struct chunk){
            .values = values,
            .begin = created * count / WORKERS,
            .end = (created + 1) * count / WORKERS
        };
        int error = pthread_create(&threads[created], NULL, sum_chunk, &chunks[created]);
        if (error != 0) {
            fprintf(stderr, "pthread_create: %s\n", strerror(error));
            status = EXIT_FAILURE;
            break;
        }
    }

    long total = 0;
    for (size_t i = 0; i < created; ++i) {
        int error = pthread_join(threads[i], NULL);
        if (error != 0) {
            fprintf(stderr, "pthread_join: %s\n", strerror(error));
            status = EXIT_FAILURE;
            continue;
        }
        printf("Worker %zu summed indices [%zu, %zu) = %ld\n",
               i, chunks[i].begin, chunks[i].end, chunks[i].sum);
        total += chunks[i].sum;
    }
    if (status != EXIT_SUCCESS)
        return status;

    long expected = 0;
    for (size_t i = 0; i < count; ++i)
        expected += values[i];
    if (total != expected) {
        fprintf(stderr, "Sum mismatch (expected %ld, got %ld).\n", expected, total);
        return EXIT_FAILURE;
    }
    printf("Joined all workers. Total = %ld\n", total);
    return EXIT_SUCCESS;
}
