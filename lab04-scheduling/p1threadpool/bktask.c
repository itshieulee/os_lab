#include "bktpool.h"

#include <errno.h>
#include <limits.h>
#include <stdlib.h>

static struct bktask_t *bktask;
static unsigned int taskid_seed;

struct bktask_t *bktask_get_byid(unsigned int bktaskid) {
  for (struct bktask_t *task = bktask; task != NULL; task = task->tnext) {
    if (task->bktaskid == bktaskid)
      return task;
  }
  return NULL;
}

int bktask_init(unsigned int *bktaskid, void (*func)(void *), void *arg) {
  if (bktaskid == NULL || func == NULL) {
    errno = EINVAL;
    return -1;
  }
  if (taskid_seed == UINT_MAX) {
    errno = EOVERFLOW;
    return -1;
  }

  struct bktask_t *new_task = malloc(sizeof *new_task);
  if (new_task == NULL)
    return -1;
  *new_task = (struct bktask_t){ func, arg, taskid_seed++, bktask };
  bktask = new_task;
  *bktaskid = new_task->bktaskid;
  return 0;
}

void bktask_destroy(void) {
  while (bktask != NULL) {
    struct bktask_t *next = bktask->tnext;
    free(bktask);
    bktask = next;
  }
  taskid_seed = 0;
}
