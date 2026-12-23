#include <stdatomic.h>
#include <stdbool.h>
#include <stdlib.h>

typedef struct Node {
    int value;
    struct Node *next;
    struct Node *retired_next;
} Node;
typedef struct LockFreeStack {
    _Atomic(Node *) head;
    _Atomic(Node *) retired;
} LockFreeStack;

void stack_init(LockFreeStack *stack)
{
    atomic_init(&stack->head, NULL);
    atomic_init(&stack->retired, NULL);
}
bool push(LockFreeStack *stack, int value)
{
    if (!stack) return false;
    Node *node = malloc(sizeof *node);
    if (!node) return false;
    node->value = value;
    node->retired_next = NULL;
    node->next = atomic_load(&stack->head);
    while (!atomic_compare_exchange_weak(&stack->head, &node->next, node)) { }
    return true;
}
bool pop(LockFreeStack *stack, int *value)
{
    if (!stack || !value) return false;
    Node *old = atomic_load(&stack->head);
    while (old) {
        Node *next = old->next;
        if (atomic_compare_exchange_weak(&stack->head, &old, next)) {
            *value = old->value;
            old->retired_next = atomic_load(&stack->retired);
            while (!atomic_compare_exchange_weak(&stack->retired, &old->retired_next, old)) { }
            return true;
        }
    }
    return false;
}
void stack_destroy(LockFreeStack *stack)
{
    Node *node = atomic_exchange(&stack->head, NULL);
    while (node) { Node *next = node->next; free(node); node = next; }
    node = atomic_exchange(&stack->retired, NULL);
    while (node) { Node *next = node->retired_next; free(node); node = next; }
}

#ifndef LOCKFREE_STACK_NO_MAIN
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
enum { PRODUCERS = 4, CONSUMERS = 4, EACH = 5000, TOTAL = PRODUCERS * EACH };
static LockFreeStack shared;
static atomic_int producers_done, consumed, errors;
static atomic_int seen[TOTAL];
static pthread_barrier_t start;

static void check(int rc)
{
    if (rc) { fprintf(stderr, "pthread: %s\n", strerror(rc)); exit(EXIT_FAILURE); }
}

static void record(int value)
{
    if (value < 0 || value >= TOTAL || atomic_fetch_add(&seen[value], 1))
        atomic_fetch_add(&errors, 1);
    atomic_fetch_add(&consumed, 1);
}
static void *producer(void *arg)
{
    int id = *(int *)arg;
    pthread_barrier_wait(&start);
    for (int i = 0; i < EACH; ++i)
        if (!push(&shared, id * EACH + i)) { fputs("Allocation failed\n", stderr); exit(1); }
    atomic_fetch_add(&producers_done, 1);
    return NULL;
}
static void *consumer(void *arg)
{
    (void)arg;
    pthread_barrier_wait(&start);
    for (;;) {
        int value;
        if (pop(&shared, &value)) { record(value); continue; }
        if (atomic_load(&producers_done) == PRODUCERS) {

            if (pop(&shared, &value)) { record(value); continue; }
            break;
        }
        sched_yield();
    }
    return NULL;
}
int main(int argc, char **argv)
{
    if (argc != 1) { fprintf(stderr, "Usage: %s\n", argv[0]); return 1; }
    stack_init(&shared);
    if (!atomic_is_lock_free(&shared.head) || !atomic_is_lock_free(&shared.retired)) {
        fputs("This platform does not provide lock-free atomic pointers\n", stderr); return 1;
    }
    int value = -1;
    if (pop(&shared, &value) || value != -1) return 1;
    for (int i = 0; i < 10; ++i) if (!push(&shared, i)) return 1;
    for (int i = 9; i >= 0; --i) if (!pop(&shared, &value) || value != i) return 1;
    pthread_t p[PRODUCERS], c[CONSUMERS];
    int ids[PRODUCERS];
    check(pthread_barrier_init(&start, NULL, PRODUCERS + CONSUMERS));
    for (int i = 0; i < CONSUMERS; ++i) check(pthread_create(&c[i], NULL, consumer, NULL));
    for (int i = 0; i < PRODUCERS; ++i) {
        ids[i] = i; check(pthread_create(&p[i], NULL, producer, &ids[i]));
    }
    for (int i = 0; i < PRODUCERS; ++i) check(pthread_join(p[i], NULL));
    for (int i = 0; i < CONSUMERS; ++i) check(pthread_join(c[i], NULL));
    for (int i = 0; i < TOTAL; ++i) if (atomic_load(&seen[i]) != 1) atomic_fetch_add(&errors, 1);
    int bad = atomic_load(&errors) || atomic_load(&consumed) != TOTAL || pop(&shared, &value);
    printf("stack: pushed=%d popped=%d errors=%d LIFO=PASS %s\n", TOTAL,
           atomic_load(&consumed), atomic_load(&errors), bad ? "FAIL" : "PASS");
    stack_destroy(&shared);
    check(pthread_barrier_destroy(&start));
    return bad;
}
#endif
