#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
enum { PROCESSES = 3, RESOURCES = 2 };

static int allocation[PROCESSES][RESOURCES] = {{1,0}, {0,1}, {0,0}};
static int need[PROCESSES][RESOURCES] = {{0,1}, {1,0}, {1,1}};
static int available[RESOURCES] = {0,0};
static int finished[PROCESSES], aborted[PROCESSES], completed, recoveries, checks;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed;

static void check(int rc)
{
    if (rc) { fprintf(stderr, "pthread: %s\n", strerror(rc)); exit(EXIT_FAILURE); }
}

int is_safe(void)
{
    int work[RESOURCES], finish[PROCESSES];
    memcpy(work, available, sizeof work);
    memcpy(finish, finished, sizeof finish);
    for (;;) {
        int progress = 0;
        for (int p = 0; p < PROCESSES; ++p) {
            if (finish[p]) continue;
            int can = 1;
            for (int r = 0; r < RESOURCES; ++r) if (need[p][r] > work[r]) can = 0;
            if (can) {
                for (int r = 0; r < RESOURCES; ++r) work[r] += allocation[p][r];
                finish[p] = 1; progress = 1;
            }
        }
        if (!progress) break;
    }
    for (int p = 0; p < PROCESSES; ++p) if (!finish[p]) return 0;
    return 1;
}
static void *process(void *arg)
{
    int id = *(int *)arg;
    check(pthread_mutex_lock(&lock));
    for (;;) {
        if (aborted[id]) break;
        int can = 1;
        for (int r = 0; r < RESOURCES; ++r) if (need[id][r] > available[r]) can = 0;
        if (can) {
            for (int r = 0; r < RESOURCES; ++r) {
                available[r] -= need[id][r];
                allocation[id][r] += need[id][r];
                need[id][r] = 0;
            }

            for (int r = 0; r < RESOURCES; ++r) {
                available[r] += allocation[id][r];
                allocation[id][r] = 0;
            }
            finished[id] = 1; ++completed;
            printf("Process %d completed\n", id);
            check(pthread_cond_broadcast(&changed));
            break;
        }
        check(pthread_cond_wait(&changed, &lock));
    }
    check(pthread_mutex_unlock(&lock));
    return NULL;
}
void *periodical_detector(void *arg)
{
    (void)arg;
    check(pthread_mutex_lock(&lock));
    while (completed < PROCESSES) {
        struct timespec deadline;
        if (clock_gettime(CLOCK_MONOTONIC, &deadline)) { perror("clock_gettime"); exit(1); }
        deadline.tv_sec += 5;
        int rc = 0;
        while (completed < PROCESSES && rc != ETIMEDOUT) {
            rc = pthread_cond_timedwait(&changed, &lock, &deadline);
            if (rc != ETIMEDOUT) check(rc);
        }
        if (completed == PROCESSES) break;
        ++checks;
        if (!is_safe()) {

            int victim = -1;
            for (int p = PROCESSES - 1; p >= 0 && victim < 0; --p)
                if (!finished[p])
                    for (int r = 0; r < RESOURCES; ++r)
                        if (allocation[p][r]) { victim = p; break; }
            if (victim < 0) { fputs("No recoverable victim\n", stderr); exit(1); }
            for (int r = 0; r < RESOURCES; ++r) {
                available[r] += allocation[victim][r];
                allocation[victim][r] = need[victim][r] = 0;
            }
            aborted[victim] = finished[victim] = 1;
            ++completed; ++recoveries;
            printf("Unsafe state: abort process %d, reclaim resources; safe=%d\n", victim, is_safe());
            check(pthread_cond_broadcast(&changed));
        }
    }
    check(pthread_mutex_unlock(&lock));
    return NULL;
}
int main(int argc, char **argv)
{
    if (argc != 1) { fprintf(stderr, "Usage: %s\n", argv[0]); return 1; }
    pthread_condattr_t attr;
    check(pthread_condattr_init(&attr));
    check(pthread_condattr_setclock(&attr, CLOCK_MONOTONIC));
    check(pthread_cond_init(&changed, &attr));
    check(pthread_condattr_destroy(&attr));
    pthread_t detector, workers[PROCESSES];
    int ids[PROCESSES];
    printf("Initial safe=%d\n", is_safe());
    check(pthread_create(&detector, NULL, periodical_detector, NULL));
    for (int i = 0; i < PROCESSES; ++i) {
        ids[i] = i; check(pthread_create(&workers[i], NULL, process, &ids[i]));
    }
    for (int i = 0; i < PROCESSES; ++i) check(pthread_join(workers[i], NULL));
    check(pthread_join(detector, NULL));
    int bad = completed != PROCESSES || recoveries != 1 || !aborted[1] ||
              available[0] != 1 || available[1] != 1 || !is_safe();
    printf("detector: checks=%d recoveries=%d completed=%d resources=%d,%d %s\n",
           checks, recoveries, completed, available[0], available[1], bad ? "FAIL" : "PASS");
    check(pthread_cond_destroy(&changed)); check(pthread_mutex_destroy(&lock));
    return bad;
}
