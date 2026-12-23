#include "seqlock.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
enum { WRITERS = 2, READERS = 4, LOOPS = 10000 };
static pthread_seqlock_t lock;
static atomic_int x, y, errors;
static pthread_barrier_t start;

static void check(int rc)
{
    if (rc) { fprintf(stderr, "pthread: %s\n", strerror(rc)); exit(EXIT_FAILURE); }
}

static void *writer(void *arg)
{
    (void)arg;
    pthread_barrier_wait(&start);
    for (int i = 0; i < LOOPS; ++i) {
        check(pthread_seqlock_wrlock(&lock));
        int value = atomic_load(&x) + 1;
        atomic_store(&x, value);
        atomic_store(&y, 2 * value);
        check(pthread_seqlock_wrunlock(&lock));
    }
    return NULL;
}
static void *reader(void *arg)
{
    (void)arg;
    pthread_barrier_wait(&start);
    for (int i = 0; i < LOOPS; ++i) {
        int a, b, valid;
        do {
            int rc = pthread_seqlock_rdlock(&lock);
            if (rc < 0) check(-rc);
            a = atomic_load(&x);
            b = atomic_load(&y);
            valid = pthread_seqlock_rdunlock(&lock);
            if (valid < 0) check(-valid);
        } while (!valid);
        if (b != 2 * a) atomic_fetch_add(&errors, 1);
    }
    return NULL;
}
int main(int argc, char **argv)
{
    if (argc != 1) { fprintf(stderr, "Usage: %s\n", argv[0]); return 1; }
    pthread_t threads[WRITERS + READERS];
    check(pthread_seqlock_init(&lock));
    check(pthread_barrier_init(&start, NULL, WRITERS + READERS));
    for (int i = 0; i < WRITERS + READERS; ++i)
        check(pthread_create(&threads[i], NULL, i < WRITERS ? writer : reader, NULL));
    for (int i = 0; i < WRITERS + READERS; ++i) check(pthread_join(threads[i], NULL));
    int bad = atomic_load(&errors) || atomic_load(&x) != WRITERS * LOOPS;
    printf("seqlock: x=%d y=%d inconsistent_snapshots=%d %s\n",
           atomic_load(&x), atomic_load(&y), atomic_load(&errors), bad ? "FAIL" : "PASS");
    check(pthread_barrier_destroy(&start));
    check(pthread_seqlock_destroy(&lock));
    return bad;
}
