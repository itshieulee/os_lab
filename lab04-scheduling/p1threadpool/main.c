#include "bktpool.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>

static void func(void *arg) {
  const int *id = arg;
  printf("Task func - Hello from %d\n", *id);
  fflush(stdout);
}

int main(int argc, char *argv[]) {
  if (argc != 1) {
    fprintf(stderr, "Usage: %s\n", argv[0]);
    return EXIT_FAILURE;
  }

  struct sigaction action = { .sa_handler = SIG_IGN };
  sigemptyset(&action.sa_mask);
  if (sigaction(SIGPIPE, &action, NULL) == -1) {
    perror("sigaction");
    return EXIT_FAILURE;
  }

  int values[] = { 1, 2, 5 };
  unsigned int task_ids[3];
  for (unsigned int i = 0; i < 3; ++i) {
    if (bktask_init(&task_ids[i], func, &values[i]) == -1) {
      perror("bktask_init");
      bktask_destroy();
      return EXIT_FAILURE;
    }
  }

  if (bktpool_init() == -1) {
    perror("bktpool_init");
    bktask_destroy();
    return EXIT_FAILURE;
  }

  int status = EXIT_SUCCESS;
  for (unsigned int i = 0; i < 3; ++i) {
    int worker_id = bkwrk_get_worker();
    if (worker_id == -1 ||
        bktask_assign_worker(task_ids[i], (unsigned int)worker_id) == -1 ||
        bkwrk_dispatch_worker((unsigned int)worker_id) == -1) {
      perror("schedule task");
      status = EXIT_FAILURE;
      break;
    }
  }
  if (bkwrk_destroy_workers() == -1) {
    perror("bkwrk_destroy_workers");
    status = EXIT_FAILURE;
  }
  bktask_destroy();
  return status;
}
