#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BUF_SIZE 2
#define LOOPS (3 * BUF_SIZE)
static int buffer[BUF_SIZE], fill, use, consumed, bad;
static sem_t empty, full;
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static void check(int rc) {
    if (rc) { fprintf(stderr, "pthread: %s\n", strerror(rc)); exit(1); }
}
static void take(sem_t *sem) {
    while (sem_wait(sem) != 0) {
        if (errno != EINTR) { perror("sem_wait"); exit(1); }
    }
}
static void post(sem_t *sem) {
    if (sem_post(sem) != 0) { perror("sem_post"); exit(1); }
}
static void put(int value) {
    take(&empty);
    check(pthread_mutex_lock(&mutex));
    buffer[fill] = value;
    fill = (fill + 1) % BUF_SIZE;
    printf("Producer put %d\n", value);
    check(pthread_mutex_unlock(&mutex));
    post(&full);
}
static void *producer(void *arg) {
    (void)arg;
    for (int i = 0; i < LOOPS; ++i) put(i);
    put(-1);
    return NULL;
}
static void *consumer(void *arg) {
    (void)arg;
    for (;;) {
        take(&full);
        check(pthread_mutex_lock(&mutex));
        int value = buffer[use];
        use = (use + 1) % BUF_SIZE;
        printf("Consumer got %d\n", value);
        check(pthread_mutex_unlock(&mutex));
        post(&empty);
        if (value == -1) break;
        if (value != consumed) bad = 1;
        ++consumed;
    }
    return NULL;
}
int main(void) {
    pthread_t p, c;
    if (sem_init(&empty, 0, BUF_SIZE) || sem_init(&full, 0, 0)) {
        perror("sem_init"); return 1;
    }
    check(pthread_create(&p, NULL, producer, NULL));
    check(pthread_create(&c, NULL, consumer, NULL));
    check(pthread_join(p, NULL));
    check(pthread_join(c, NULL));
    if (sem_destroy(&empty) || sem_destroy(&full)) { perror("sem_destroy"); return 1; }
    check(pthread_mutex_destroy(&mutex));
    bad |= consumed != LOOPS;
    printf("consumed=%d; expected=%d; %s\n", consumed, LOOPS, bad ? "FAIL" : "PASS");
    return bad;
}
