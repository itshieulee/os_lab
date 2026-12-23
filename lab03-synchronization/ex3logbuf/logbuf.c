#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
enum { MAX_LOG_LENGTH = 10, MAX_BUFFER_SLOT = 5, MAX_LOOPS = 30 };
static char storage[MAX_BUFFER_SLOT][MAX_LOG_LENGTH];
static char *logbuf[MAX_BUFFER_SLOT];
static int count, done, flushed, seen[MAX_LOOPS], errors;
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t space = PTHREAD_COND_INITIALIZER;
static pthread_cond_t timer;

static void check(int rc)
{
    if (rc) { fprintf(stderr, "pthread: %s\n", strerror(rc)); exit(EXIT_FAILURE); }
}

int wrlog(char **buf, char *data)
{
    if (!buf || !data || strlen(data) >= MAX_LOG_LENGTH) return -1;
    check(pthread_mutex_lock(&mutex));
    while (count == MAX_BUFFER_SLOT) check(pthread_cond_wait(&space, &mutex));
    strcpy(buf[count++], data);
    check(pthread_mutex_unlock(&mutex));
    return 0;
}

static void flush_locked(char **buf)
{
    for (int i = 0; i < count; ++i) {
        printf("Slot %d: %s\n", i, buf[i]);
        int id = atoi(buf[i]);
        if (id < 0 || id >= MAX_LOOPS || seen[id]++) ++errors;
        buf[i][0] = '\0';
        ++flushed;
    }
    count = 0;
    check(pthread_cond_broadcast(&space));
}
int flushlog(char **buf)
{
    if (!buf) return -1;
    check(pthread_mutex_lock(&mutex));
    flush_locked(buf);
    check(pthread_mutex_unlock(&mutex));
    return 0;
}
static void *timer_start(void *arg)
{
    (void)arg;
    check(pthread_mutex_lock(&mutex));
    while (!done) {
        struct timespec deadline;
        if (clock_gettime(CLOCK_MONOTONIC, &deadline)) { perror("clock_gettime"); exit(1); }
        deadline.tv_nsec += 20000000L;
        if (deadline.tv_nsec >= 1000000000L) { ++deadline.tv_sec; deadline.tv_nsec -= 1000000000L; }
        int rc = 0;
        while (!done && rc != ETIMEDOUT) {
            rc = pthread_cond_timedwait(&timer, &mutex, &deadline);
            if (rc != ETIMEDOUT) check(rc);
        }
        flush_locked(logbuf);
    }
    flush_locked(logbuf);
    check(pthread_mutex_unlock(&mutex));
    return NULL;
}
static void *writer(void *arg)
{
    char data[MAX_LOG_LENGTH];
    snprintf(data, sizeof data, "%d", *(int *)arg);
    if (wrlog(logbuf, data)) exit(1);
    return NULL;
}
int main(int argc, char **argv)
{
    if (argc != 1) { fprintf(stderr, "Usage: %s\n", argv[0]); return 1; }
    pthread_t logger, writers[MAX_LOOPS];
    int ids[MAX_LOOPS];
    for (int i = 0; i < MAX_BUFFER_SLOT; ++i) logbuf[i] = storage[i];
    pthread_condattr_t attr;
    check(pthread_condattr_init(&attr));
    check(pthread_condattr_setclock(&attr, CLOCK_MONOTONIC));
    check(pthread_cond_init(&timer, &attr));
    check(pthread_condattr_destroy(&attr));
    check(pthread_create(&logger, NULL, timer_start, NULL));
    for (int i = 0; i < MAX_LOOPS; ++i) {
        ids[i] = i;
        check(pthread_create(&writers[i], NULL, writer, &ids[i]));
    }
    for (int i = 0; i < MAX_LOOPS; ++i) check(pthread_join(writers[i], NULL));
    check(pthread_mutex_lock(&mutex));
    done = 1;
    check(pthread_cond_signal(&timer));
    check(pthread_mutex_unlock(&mutex));
    check(pthread_join(logger, NULL));
    int bad = errors || flushed != MAX_LOOPS;
    printf("logger: flushed=%d errors=%d %s\n", flushed, errors, bad ? "FAIL" : "PASS");
    check(pthread_cond_destroy(&timer));
    check(pthread_cond_destroy(&space));
    check(pthread_mutex_destroy(&mutex));
    return bad;
}
