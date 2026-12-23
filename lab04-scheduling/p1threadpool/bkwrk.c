#include "bktpool.h"

#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef WORK_THREAD
#include <pthread.h>
#endif

//#define DEBUG
#define INFO

enum worker_state { IDLE, RESERVED, ASSIGNED, DISPATCHED };

struct bkworker_t {
  unsigned int id;
  int command_read;
  int command_write;
  unsigned int task_id;
  enum worker_state state;
#ifdef WORK_THREAD
  pthread_t thread;
#else
  pid_t pid;
#endif
};

static struct bkworker_t workers[MAX_WORKER];
static unsigned int worker_count;
static unsigned int idle_queue[MAX_WORKER];
static unsigned int idle_head;
static unsigned int idle_count;
static int completed[2] = { -1, -1 };

static int read_word(int fd, unsigned int *value) {
  unsigned char *bytes = (unsigned char *)value;
  size_t received = 0;
  while (received < sizeof *value) {
    ssize_t count = read(fd, bytes + received, sizeof *value - received);
    if (count == -1 && errno == EINTR)
      continue;
    if (count == -1)
      return -1;
    if (count == 0) {
      if (received == 0)
        return 0;
      errno = EIO;
      return -1;
    }
    received += (size_t)count;
  }
  return 1;
}

static int write_word(int fd, unsigned int value) {
  ssize_t count;
  do {
    count = write(fd, &value, sizeof value);
  } while (count == -1 && errno == EINTR);
  if (count == (ssize_t)sizeof value)
    return 0;
  if (count >= 0)
    errno = EIO;
  return -1;
}

static void enqueue_worker(unsigned int id) {
  workers[id].state = IDLE;
  idle_queue[(idle_head + idle_count) % MAX_WORKER] = id;
  ++idle_count;
}

static int run_worker(int read_fd, unsigned int worker_id) {
#ifdef DEBUG
  fprintf(stderr, "worker %u start living pid %ld\n", worker_id, (long)getpid());
#endif

  unsigned int task_id;
  int status;
  while ((status = read_word(read_fd, &task_id)) == 1) {
    struct bktask_t *task = bktask_get_byid(task_id);
    if (task == NULL)
      return -1;
    /* Busy running */
    task->func(task->arg);
    /* done working */
    if (write_word(completed[1], worker_id) == -1)
      return -1;
  }
  return status;
}

#ifdef WORK_THREAD
static void *bkwrk_worker(void *arg) {
  struct bkworker_t *worker = arg;
  return run_worker(worker->command_read, worker->id) == 0 ? NULL : worker;
}
#endif

int bkwrk_create_worker(void) {
  if (worker_count != 0) {
    errno = EALREADY;
    return -1;
  }
#ifndef WORK_THREAD
  if (fflush(NULL) == EOF)
    return -1;
#endif
  if (pipe(completed) == -1) {
    completed[0] = -1;
    completed[1] = -1;
    return -1;
  }

  for (unsigned int i = 0; i < MAX_WORKER; ++i) {
    int command[2];
    if (pipe(command) == -1)
      goto fail;

    struct bkworker_t *worker = &workers[i];
    *worker = (struct bkworker_t){
      .id = i, .command_read = command[0], .command_write = command[1]
    };

#ifdef WORK_THREAD
    int error = pthread_create(&worker->thread, NULL, bkwrk_worker, worker);
    if (error != 0) {
      close(command[0]);
      close(command[1]);
      errno = error;
      goto fail;
    }
#else
    /* TODO: Implement fork version of create worker */
    pid_t pid = fork();
    if (pid == -1) {
      int error = errno;
      close(command[0]);
      close(command[1]);
      errno = error;
      goto fail;
    }
    if (pid == 0) {
      close(command[1]);
      close(completed[0]);
      for (unsigned int j = 0; j < i; ++j)
        close(workers[j].command_write);
      int status = run_worker(command[0], i);
      close(command[0]);
      close(completed[1]);
      _exit(status == 0 ? EXIT_SUCCESS : EXIT_FAILURE);
    }

    close(command[0]);
    worker->pid = pid;
#ifdef INFO
    fprintf(stderr, "bkwrk_create_worker got worker PID %ld\n", (long)pid);
#endif
#endif

    ++worker_count;
    enqueue_worker(i);
  }

#ifndef WORK_THREAD
  close(completed[1]);
  completed[1] = -1;
#endif
  return 0;

fail:
  {
    int error = errno;
    bkwrk_destroy_workers();
    errno = error;
    return -1;
  }
}

int bkwrk_get_worker(void) {
  /* TODO Implement the scheduler to select the resource entity
   * The return value is the ID of the worker which is not currently
   * busy or wrkid_busy[1] == 0
   */
  if (worker_count == 0) {
    errno = EINVAL;
    return -1;
  }

  struct pollfd ready = { .fd = completed[0], .events = POLLIN };
  for (;;) {
    int status = poll(&ready, 1, 0);
    if (status == -1 && errno == EINTR)
      continue;
    if (status == -1)
      return -1;
    if (status == 0 || !(ready.revents & POLLIN))
      break;

    unsigned int id;
    if (read_word(completed[0], &id) != 1 || id >= worker_count ||
        workers[id].state != DISPATCHED) {
      errno = EIO;
      return -1;
    }
    enqueue_worker(id);
  }

  if (idle_count == 0) {
    errno = EAGAIN;
    return -1;
  }
  unsigned int id = idle_queue[idle_head];
  idle_head = (idle_head + 1) % MAX_WORKER;
  --idle_count;
  workers[id].state = RESERVED;
  return (int)id;
}

int bktask_assign_worker(unsigned int bktaskid, unsigned int wrkid) {
  if (wrkid >= worker_count || workers[wrkid].state != RESERVED) {
    errno = EINVAL;
    return -1;
  }
  if (bktask_get_byid(bktaskid) == NULL) {
    enqueue_worker(wrkid);
    errno = EINVAL;
    return -1;
  }

  workers[wrkid].task_id = bktaskid;
  workers[wrkid].state = ASSIGNED;
  printf("Assign tsk %u wrk %u\n", bktaskid, wrkid);
  return 0;
}

int bkwrk_dispatch_worker(unsigned int wrkid) {
  /* Invalid task */
  if (wrkid >= worker_count || workers[wrkid].state != ASSIGNED) {
    errno = EINVAL;
    return -1;
  }

  /* TODO: Implement fork version to signal worker process here */
  if (write_word(workers[wrkid].command_write, workers[wrkid].task_id) == -1)
    return -1;
  workers[wrkid].state = DISPATCHED;
  return 0;
}

int bkwrk_destroy_workers(void) {
  int error = 0;
  for (unsigned int i = 0; i < worker_count; ++i)
    close(workers[i].command_write);

  for (unsigned int i = 0; i < worker_count; ++i) {
#ifdef WORK_THREAD
    void *result;
    int joined = pthread_join(workers[i].thread, &result);
    close(workers[i].command_read);
    if (joined != 0)
      error = joined;
    else if (result != NULL)
      error = EIO;
#else
    int status;
    pid_t waited;
    do {
      waited = waitpid(workers[i].pid, &status, 0);
    } while (waited == -1 && errno == EINTR);
    if (waited == -1)
      error = errno;
    else if (!WIFEXITED(status) || WEXITSTATUS(status) != EXIT_SUCCESS)
      error = EIO;
#endif
  }

  if (completed[0] != -1)
    close(completed[0]);
  if (completed[1] != -1)
    close(completed[1]);
  completed[0] = completed[1] = -1;
  worker_count = idle_head = idle_count = 0;

  if (error != 0) {
    errno = error;
    return -1;
  }
  return 0;
}
