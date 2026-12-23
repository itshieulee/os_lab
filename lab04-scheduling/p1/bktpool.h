#ifndef BKTPOOL_H
#define BKTPOOL_H

#define MAX_WORKER 10

int bktpool_init(void);
int bktask_init(unsigned int *task_id, void (*func)(void *), void *arg);
int bkwrk_get_worker(void);
int bktask_assign_worker(unsigned int task_id, unsigned int worker_id);
int bkwrk_dispatch_worker(unsigned int worker_id);

void bktpool_wait(void);
void bktpool_destroy(void);

#endif
