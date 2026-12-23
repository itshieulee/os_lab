#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
enum { BUFFER_SIZE = 5, PRODUCERS = 3, CONSUMERS = 3, EACH = 40, TOTAL = PRODUCERS * EACH };
static int buffer[BUFFER_SIZE], head, tail, count, remaining = PRODUCERS;
static int seen[TOTAL], consumed, errors;
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t not_empty = PTHREAD_COND_INITIALIZER;
static pthread_cond_t not_full = PTHREAD_COND_INITIALIZER;

static void check(int rc)
{
    if (rc) { fprintf(stderr, "pthread: %s\n", strerror(rc)); exit(EXIT_FAILURE); }
}

static void *producer(void *arg)
{
    int id = *(int *)arg;
    for (int i = 0; i < EACH; ++i) {
        check(pthread_mutex_lock(&mutex));
        while (count == BUFFER_SIZE) check(pthread_cond_wait(&not_full, &mutex));
        buffer[tail] = id * EACH + i;
        tail = (tail + 1) % BUFFER_SIZE;
        ++count;
        check(pthread_cond_signal(&not_empty));
        check(pthread_mutex_unlock(&mutex));
    }
    check(pthread_mutex_lock(&mutex));
    --remaining;
    check(pthread_cond_broadcast(&not_empty));
    check(pthread_mutex_unlock(&mutex));
    return NULL;
}
static void *consumer(void *arg)
{
    (void)arg;
    check(pthread_mutex_lock(&mutex));
    for (;;) {

        while (count == 0 && remaining) check(pthread_cond_wait(&not_empty, &mutex));
        if (count == 0 && !remaining) break;
        int value = buffer[head];
        head = (head + 1) % BUFFER_SIZE;
        --count;
        if (value < 0 || value >= TOTAL || seen[value]++) ++errors;
        ++consumed;
        check(pthread_cond_signal(&not_full));
    }
    check(pthread_mutex_unlock(&mutex));
    return NULL;
}
int main(int argc, char **argv)
{
    if (argc != 1) { fprintf(stderr, "Usage: %s\n", argv[0]); return 1; }
    pthread_t p[PRODUCERS], c[CONSUMERS];
    int ids[PRODUCERS];
    for (int i = 0; i < CONSUMERS; ++i) check(pthread_create(&c[i], NULL, consumer, NULL));
    for (int i = 0; i < PRODUCERS; ++i) {
        ids[i] = i; check(pthread_create(&p[i], NULL, producer, &ids[i]));
    }
    for (int i = 0; i < PRODUCERS; ++i) check(pthread_join(p[i], NULL));
    for (int i = 0; i < CONSUMERS; ++i) check(pthread_join(c[i], NULL));
    int bad = errors || consumed != TOTAL || count != 0;
    printf("wait_notify: produced=%d consumed=%d errors=%d %s\n", TOTAL, consumed, errors, bad ? "FAIL" : "PASS");
    check(pthread_cond_destroy(&not_empty)); check(pthread_cond_destroy(&not_full));
    check(pthread_mutex_destroy(&mutex));
    return bad;
}
