#include "common.h"
#include <pthread.h>
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int count;
static void *worker(void *arg) {
    for (int i=0; i<10000; ++i) {
        pthread_mutex_lock(&lock);
        ++count;
        pthread_mutex_unlock(&lock);
    }
    printf("Thread %s ready.\n", (char *)arg);
    sleep(15);
    return NULL;
}
int main(void) {
    pthread_t t[2];
    char *labels[] = {"1", "2"};
    printf("PID=%ld; inspect threads within 15 seconds.\n", (long)getpid());
    for (int i=0; i<2; ++i) {
        int e=pthread_create(&t[i], NULL, worker, labels[i]);
        if (e) {
            fprintf(stderr,"pthread_create: %s\n",strerror(e));
            for (int j=0;j<i;++j) pthread_join(t[j],NULL);
            return 1;
        }
    }
    for (int i=0; i<2; ++i) {
        int e=pthread_join(t[i],NULL);
        if (e) { fprintf(stderr,"pthread_join: %s\n",strerror(e)); exit(1); }
    }
    printf("Final count=%d (expected 20000)\n",count);
    pthread_mutex_destroy(&lock);
    return 0;
}
