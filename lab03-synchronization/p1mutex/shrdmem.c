#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_COUNT 100000
static int count;
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static void check(int rc) {
    if (rc) { fprintf(stderr, "pthread: %s\n", strerror(rc)); exit(1); }
}
static void *f_count(void *id) {
    for (int i = 0; i < MAX_COUNT; ++i) {
        check(pthread_mutex_lock(&mutex));
        ++count;
        check(pthread_mutex_unlock(&mutex));
    }
    printf("Thread %s finished\n", (char *)id);
    return NULL;
}
int main(void) {
    pthread_t threads[2];
    check(pthread_create(&threads[0], NULL, f_count, "1"));
    check(pthread_create(&threads[1], NULL, f_count, "2"));
    for (int i = 0; i < 2; ++i) check(pthread_join(threads[i], NULL));
    check(pthread_mutex_destroy(&mutex));
    printf("count=%d; expected=%d; %s\n", count, 2 * MAX_COUNT,
           count == 2 * MAX_COUNT ? "PASS" : "FAIL");
    return count != 2 * MAX_COUNT;
}
