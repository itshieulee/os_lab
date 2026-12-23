#ifndef LAB_SEQLOCK_H
#define LAB_SEQLOCK_H
#include <pthread.h>
#include <stdatomic.h>

typedef struct pthread_seqlock {
    pthread_mutex_t writer;
    atomic_uint sequence;
    pthread_key_t reader_key;
} pthread_seqlock_t;

int pthread_seqlock_init(pthread_seqlock_t *lock);
int pthread_seqlock_destroy(pthread_seqlock_t *lock);
int pthread_seqlock_wrlock(pthread_seqlock_t *lock);
int pthread_seqlock_wrunlock(pthread_seqlock_t *lock);

int pthread_seqlock_rdlock(pthread_seqlock_t *lock);
int pthread_seqlock_rdunlock(pthread_seqlock_t *lock);
#endif
