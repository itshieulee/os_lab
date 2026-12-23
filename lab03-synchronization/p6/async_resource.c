#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
enum { NUM_RESOURCES = 3, REQUESTS = 6, QUEUE_SIZE = 16 };
typedef struct {
    int id;
    int requested_resources;
    void (*callback)(int);
} process_request_t;
static process_request_t queue[QUEUE_SIZE];
static int head, tail, queued, stopping;
static int available_resources = NUM_RESOURCES;
static int grants[REQUESTS], order[REQUESTS], callbacks, errors;
static pthread_mutex_t resource_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t resource_cond = PTHREAD_COND_INITIALIZER;

static void check(int rc)
{
    if (rc) { fprintf(stderr, "pthread: %s\n", strerror(rc)); exit(EXIT_FAILURE); }
}

int request_resources(process_request_t request)
{
    if (request.id < 0 || request.id >= REQUESTS || !request.callback ||
        request.requested_resources < 1 || request.requested_resources > NUM_RESOURCES) return -1;
    check(pthread_mutex_lock(&resource_lock));
    if (stopping || queued == QUEUE_SIZE) {
        check(pthread_mutex_unlock(&resource_lock)); return -1;
    }
    queue[tail] = request;
    tail = (tail + 1) % QUEUE_SIZE; ++queued;
    check(pthread_cond_signal(&resource_cond));
    check(pthread_mutex_unlock(&resource_lock));
    return 0;
}
int release_resources(int id)
{
    if (id < 0 || id >= REQUESTS) return -1;
    check(pthread_mutex_lock(&resource_lock));
    if (!grants[id]) { check(pthread_mutex_unlock(&resource_lock)); return -1; }
    available_resources += grants[id]; grants[id] = 0;
    check(pthread_cond_broadcast(&resource_cond));
    check(pthread_mutex_unlock(&resource_lock));
    return 0;
}
void resource_callback(int id)
{

    printf("Callback: process %d allocated resources\n", id);
    order[callbacks++] = id;
    if (release_resources(id)) ++errors;
}
void *resource_man(void *arg)
{
    (void)arg;
    check(pthread_mutex_lock(&resource_lock));
    for (;;) {
        while ((!queued || queue[head].requested_resources > available_resources) &&
               !(stopping && !queued))
            check(pthread_cond_wait(&resource_cond, &resource_lock));
        if (stopping && !queued) break;

        process_request_t request = queue[head];
        head = (head + 1) % QUEUE_SIZE; --queued;
        available_resources -= request.requested_resources;
        grants[request.id] += request.requested_resources;
        check(pthread_mutex_unlock(&resource_lock));
        request.callback(request.id);
        check(pthread_mutex_lock(&resource_lock));
    }
    check(pthread_mutex_unlock(&resource_lock));
    return NULL;
}
int main(int argc, char **argv)
{
    if (argc != 1) { fprintf(stderr, "Usage: %s\n", argv[0]); return 1; }
    pthread_t manager;

    available_resources = 0;
    check(pthread_create(&manager, NULL, resource_man, NULL));
    for (int i = 0; i < REQUESTS; ++i) {
        process_request_t request = {i, 1 + i % NUM_RESOURCES, resource_callback};
        if (request_resources(request)) { fputs("Request rejected\n", stderr); exit(1); }
    }
    puts("All 6 requests registered while no resources were available");
    check(pthread_mutex_lock(&resource_lock));
    available_resources = NUM_RESOURCES;
    stopping = 1;
    check(pthread_cond_broadcast(&resource_cond));
    check(pthread_mutex_unlock(&resource_lock));
    check(pthread_join(manager, NULL));
    for (int i = 0; i < REQUESTS; ++i) if (order[i] != i || grants[i]) ++errors;
    int bad = errors || callbacks != REQUESTS || available_resources != NUM_RESOURCES || queued;
    printf("async: callbacks=%d resources=%d FIFO=%s %s\n", callbacks, available_resources,
           errors ? "FAIL" : "PASS", bad ? "FAIL" : "PASS");
    check(pthread_cond_destroy(&resource_cond)); check(pthread_mutex_destroy(&resource_lock));
    return bad;
}
