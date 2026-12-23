#include "fork_worker.h"

#include <errno.h>
#include <sys/wait.h>
#include <unistd.h>

static int read_message(int fd, void *buffer, size_t size)
{
    unsigned char *bytes = buffer;
    size_t received = 0;
    while (received < size) {
        ssize_t count = read(fd, bytes + received, size - received);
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

static int write_message(int fd, const void *buffer, size_t size)
{
    const unsigned char *bytes = buffer;
    size_t sent = 0;
    while (sent < size) {
        ssize_t count = write(fd, bytes + sent, size - sent);
        if (count == -1 && errno == EINTR)
            continue;
        if (count == -1)
            return -1;
        if (count == 0) {
            errno = EIO;
            return -1;
        }
        sent += (size_t)count;
    }
    return 0;
}

static void run_worker(int command_fd, int result_fd)
{
    uint32_t value;
    int status;
    while ((status = read_message(command_fd, &value, sizeof value)) == 1) {
        uint64_t result = (uint64_t)value * value;
        if (write_message(result_fd, &result, sizeof result) == -1) {
            status = -1;
            break;
        }
    }
    close(command_fd);
    close(result_fd);
    _exit(status == 0 ? 0 : 1);
}

int fork_worker_start(struct fork_worker workers[], size_t index)
{
    /* TODO: Implement fork version of create worker */
    int commands[2];
    int results[2];

    if (pipe(commands) == -1)
        return -1;
    if (pipe(results) == -1) {
        int error = errno;
        close(commands[0]);
        close(commands[1]);
        errno = error;
        return -1;
    }

    pid_t pid = fork();
    if (pid == -1) {
        int error = errno;
        close(commands[0]);
        close(commands[1]);
        close(results[0]);
        close(results[1]);
        errno = error;
        return -1;
    }
    if (pid == 0) {
        close(commands[1]);
        close(results[0]);
        for (size_t i = 0; i < index; ++i) {
            close(workers[i].command_fd);
            close(workers[i].result_fd);
        }
        run_worker(commands[0], results[1]);
    }

    close(commands[0]);
    close(results[1]);
    workers[index] = (struct fork_worker){ pid, commands[1], results[0] };
    return 0;
}

int fork_worker_submit(const struct fork_worker *worker, uint32_t value)
{
    /* TODO: Implement fork version to signal worker process here */
    return write_message(worker->command_fd, &value, sizeof value);
}

int fork_worker_receive(const struct fork_worker *worker, uint64_t *result)
{
    int status = read_message(worker->result_fd, result, sizeof *result);
    if (status == 1)
        return 0;
    if (status == 0)
        errno = EPIPE;
    return -1;
}

int fork_worker_stop(struct fork_worker *worker)
{
    close(worker->command_fd);
    close(worker->result_fd);

    int status;
    pid_t waited;
    do {
        waited = waitpid(worker->pid, &status, 0);
    } while (waited == -1 && errno == EINTR);
    if (waited == -1)
        return -1;
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        errno = EIO;
        return -1;
    }
    return 0;
}
