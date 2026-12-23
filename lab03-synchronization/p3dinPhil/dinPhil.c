#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define N 5
#define ROUNDS 3
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static int busy[N], meals[N];
static void check(int rc) {
    if (rc) { fprintf(stderr, "pthread: %s\n", strerror(rc)); exit(1); }
}
static void *philosopher(void *arg) {
    int id = *(int *)arg, right = (id + 1) % N;
    for (int round = 0; round < ROUNDS; ++round) {
        printf("Philosopher %d is thinking\n", id);
        check(pthread_mutex_lock(&mutex));

        while (busy[id] || busy[right]) check(pthread_cond_wait(&changed, &mutex));
        busy[id] = busy[right] = 1;
        check(pthread_mutex_unlock(&mutex));
        printf("Philosopher %d is eating (round %d)\n", id, round + 1);
        ++meals[id];
        check(pthread_mutex_lock(&mutex));
        busy[id] = busy[right] = 0;
        check(pthread_cond_broadcast(&changed));
        check(pthread_mutex_unlock(&mutex));
    }
    return NULL;
}
int main(void) {
    pthread_t threads[N];
    int ids[N], bad = 0;
    for (int i = 0; i < N; ++i) {
        ids[i] = i;
        check(pthread_create(&threads[i], NULL, philosopher, &ids[i]));
    }
    for (int i = 0; i < N; ++i) {
        check(pthread_join(threads[i], NULL));
        if (meals[i] != ROUNDS) bad = 1;
    }
    check(pthread_cond_destroy(&changed));
    check(pthread_mutex_destroy(&mutex));
    printf("Each philosopher ate %d times; %s\n", ROUNDS, bad ? "FAIL" : "PASS");
    return bad;
}
