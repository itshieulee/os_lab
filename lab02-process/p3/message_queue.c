#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/msg.h>
#include <sys/wait.h>
#include <unistd.h>

#define MESSAGES 3
struct message {
    long type;
    char text[128];
};
struct receiver {
    int queue;
    long type;
    const char *name;
    int failed;
};

/* Removing a queue also wakes threads currently blocked in msgrcv. */
static int remove_queue(int queue)
{
    if (msgctl(queue, IPC_RMID, NULL) == 0)
        return 0;
    if (errno == EINVAL || errno == EIDRM)
        return 0; /* The other process already removed it after an error. */
    perror("msgctl");
    return 1;
}

static void *receive_messages(void *argument)
{
    struct receiver *receiver = argument;
    for (int i = 0; i < MESSAGES; ++i) {
        struct message message;
        ssize_t bytes;
        /* Wait for a message of this direction's type.
           EINTR means a signal interrupted the wait, so retry it. */
        do {
            bytes = msgrcv(receiver->queue, &message,
                            sizeof message.text - 1, receiver->type, 0);
        } while (bytes < 0 && errno == EINTR);
        if (bytes < 0) {
            perror("msgrcv");
            receiver->failed = 1;
            remove_queue(receiver->queue);
            break;
        }
        message.text[bytes] = '\0';
        printf("%s received: %s\n", receiver->name, message.text);
    }
    return NULL;
}

static int communicate(int queue, int parent)
{
    const char *name = parent ? "Parent" : "Child";
    struct receiver receiver = {queue, parent ? 2 : 1, name, 0};
    pthread_t thread;
    int error = pthread_create(&thread, NULL, receive_messages, &receiver);
    if (error) {
        fprintf(stderr, "pthread_create: %s\n", strerror(error));
        remove_queue(queue);
        return 1;
    }

    int failed = 0;
    for (int i = 1; i <= MESSAGES; ++i) {
        struct message message = {.type = parent ? 1 : 2};
        snprintf(message.text, sizeof message.text, "%s message %d", name, i);
        int result;
        do {
            result = msgsnd(queue, &message, strlen(message.text) + 1, 0);
        } while (result < 0 && errno == EINTR);
        if (result < 0) {
            perror("msgsnd");
            remove_queue(queue);
            failed = 1;
            break;
        }
    }
    error = pthread_join(thread, NULL);
    if (error) {
        fprintf(stderr, "pthread_join: %s\n", strerror(error));
        /* Keep receiver storage alive until process termination on this
           exceptional path. Valid joins do not fail in normal execution. */
        remove_queue(queue);
        exit(EXIT_FAILURE);
    }
    return failed || receiver.failed;
}

int main(int argc, char **argv)
{
    if (argc != 1) {
        fprintf(stderr, "Usage: %s\n", argv[0]);
        return EXIT_FAILURE;
    }
    setbuf(stdout, NULL);
    /* IPC_PRIVATE creates a new queue for this invocation.
       Parent and child use its ID inherited across fork. */
    int queue = msgget(IPC_PRIVATE, IPC_CREAT | 0600);
    if (queue < 0) {
        perror("msgget");
        return EXIT_FAILURE;
    }
    pid_t child = fork();
    if (child < 0) {
        perror("fork");
        msgctl(queue, IPC_RMID, NULL);
        return EXIT_FAILURE;
    }
    if (child == 0)
        _exit(communicate(queue, 0));

    int failed = communicate(queue, 1);
    int status;
    pid_t result;
    do {
        result = waitpid(child, &status, 0);
    } while (result < 0 && errno == EINTR);
    if (result < 0) {
        perror("waitpid");
        failed = 1;
    } else if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        failed = 1;
    }
    if (remove_queue(queue))
        failed = 1;
    if (!failed)
        puts("Two-way communication complete; queue removed.");
    return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
