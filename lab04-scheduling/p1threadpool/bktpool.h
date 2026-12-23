#ifndef BKTPOOL_H
#define BKTPOOL_H

#define MAX_WORKER 10

struct bktask_t {
  void (*func)(void *);
  void *arg;
  unsigned int bktaskid;
  struct bktask_t *tnext;
};

/* bktpool module */
int bktpool_init(void);

/* bktask module */
struct bktask_t *bktask_get_byid(unsigned int bktaskid);
int bktask_init(unsigned int *bktaskid, void (*func)(void *), void *arg);
int bktask_assign_worker(unsigned int bktaskid, unsigned int wrkid);
void bktask_destroy(void);

/* bkwrk module */
int bkwrk_create_worker(void);
int bkwrk_dispatch_worker(unsigned int wrkid);
int bkwrk_get_worker(void);
int bkwrk_destroy_workers(void);

#endif
