#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t ready = PTHREAD_COND_INITIALIZER;
static int val;
static void check(int rc) {
    if (rc) { fprintf(stderr, "pthread: %s\n", strerror(rc)); exit(1); }
}
static void *notify(void *arg) {
    (void)arg;
    check(pthread_mutex_lock(&mutex));
    val = 1;
    check(pthread_cond_signal(&ready));
    check(pthread_mutex_unlock(&mutex));
    return NULL;
}
int main(void) {
    pthread_t worker;
    check(pthread_create(&worker, NULL, notify, NULL));
    check(pthread_mutex_lock(&mutex));
    while (!val) check(pthread_cond_wait(&ready, &mutex));
    printf("val %5d; PASS\n", val);
    check(pthread_mutex_unlock(&mutex));
    check(pthread_join(worker, NULL));
    check(pthread_cond_destroy(&ready));
    check(pthread_mutex_destroy(&mutex));
    return 0;
}
