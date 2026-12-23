#include "seqlock.h"
#include <errno.h>
#include <sched.h>
#include <stdlib.h>

struct read_state { unsigned sequence; int active; };

int pthread_seqlock_init(pthread_seqlock_t *lock)
{
    if (!lock) return EINVAL;
    int rc = pthread_mutex_init(&lock->writer, NULL);
    if (rc) return rc;
    rc = pthread_key_create(&lock->reader_key, free);
    if (rc) { pthread_mutex_destroy(&lock->writer); return rc; }
    atomic_init(&lock->sequence, 0);
    return 0;
}

int pthread_seqlock_destroy(pthread_seqlock_t *lock)
{

    if (!lock) return EINVAL;
    int rc = pthread_mutex_destroy(&lock->writer);
    if (rc) return rc;
    void *state = pthread_getspecific(lock->reader_key);
    rc = pthread_key_delete(lock->reader_key);
    if (!rc) free(state);
    return rc;
}

int pthread_seqlock_wrlock(pthread_seqlock_t *lock)
{
    if (!lock) return EINVAL;
    int rc = pthread_mutex_lock(&lock->writer);
    if (!rc) atomic_fetch_add(&lock->sequence, 1);
    return rc;
}

int pthread_seqlock_wrunlock(pthread_seqlock_t *lock)
{
    if (!lock) return EINVAL;
    atomic_fetch_add(&lock->sequence, 1);
    return pthread_mutex_unlock(&lock->writer);
}

int pthread_seqlock_rdlock(pthread_seqlock_t *lock)
{
    if (!lock) return -EINVAL;
    struct read_state *state = pthread_getspecific(lock->reader_key);
    if (!state) {
        state = calloc(1, sizeof *state);
        if (!state) return -ENOMEM;
        int rc = pthread_setspecific(lock->reader_key, state);
        if (rc) { free(state); return -rc; }
    }
    if (state->active) return -EDEADLK;
    unsigned seq;
    while ((seq = atomic_load(&lock->sequence)) & 1u) sched_yield();
    state->sequence = seq;
    state->active = 1;
    return 1;
}

int pthread_seqlock_rdunlock(pthread_seqlock_t *lock)
{
    if (!lock) return -EINVAL;
    struct read_state *state = pthread_getspecific(lock->reader_key);
    if (!state || !state->active) return -EINVAL;
    unsigned seq = atomic_load(&lock->sequence);
    state->active = 0;
    return seq == state->sequence && !(seq & 1u);
}
