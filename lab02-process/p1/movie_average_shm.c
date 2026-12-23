#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/shm.h>
#include <sys/wait.h>
#include <unistd.h>

#define MOVIES 1682
struct statistics {
    uint64_t sum[MOVIES + 1];
    uint64_t count[MOVIES + 1];
};

static int read_file(const char *path, struct statistics *result)
{
    FILE *file = fopen(path, "r");
    if (!file) {
        perror(path);
        return 1;
    }

    char *line = NULL;
    size_t capacity = 0;
    unsigned long row = 0;
    int failed = 0;
    while (getline(&line, &capacity, file) >= 0) {
        ++row;
        /* strtoll converts a decimal field to long long.
           end identifies where the number stops; errno reports overflow. */
        long long fields[4];
        char *cursor = line;
        int valid = 1;
        for (int column = 0; column < 4; ++column) {
            char *end;
            errno = 0;
            fields[column] = strtoll(cursor, &end, 10);
            if (end == cursor || errno || (*end && *end != ' ' &&
                *end != '\t' && *end != '\r' && *end != '\n')) {
                valid = 0;
                break;
            }
            cursor = end;
        }
        while (*cursor == ' ' || *cursor == '\t' ||
               *cursor == '\r' || *cursor == '\n')
            ++cursor;
        if (!valid || *cursor || fields[0] < 1 || fields[1] < 1 ||
            fields[1] > MOVIES || fields[2] < 1 || fields[2] > 5 ||
            fields[3] < 0) {
            fprintf(stderr, "%s:%lu: invalid rating record\n", path, row);
            failed = 1;
            break;
        }
        int movie = (int)fields[1];
        unsigned rating = (unsigned)fields[2];
        if (result->sum[movie] > UINT64_MAX - rating ||
            result->count[movie] == UINT64_MAX) {
            fprintf(stderr, "%s: rating totals overflow\n", path);
            failed = 1;
            break;
        }
        result->sum[movie] += rating;
        ++result->count[movie];
    }
    if (ferror(file)) {
        perror(path);
        failed = 1;
    }
    free(line);
    if (fclose(file) != 0) {
        perror("fclose");
        failed = 1;
    }
    return failed;
}

int main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "Usage: %s <ratings-file-1> <ratings-file-2>\n", argv[0]);
        return EXIT_FAILURE;
    }

    /* IPC_PRIVATE allocates a fresh segment for this run. */
    int id = shmget(IPC_PRIVATE, 2 * sizeof(struct statistics), IPC_CREAT | 0600);
    if (id < 0) {
        perror("shmget");
        return EXIT_FAILURE;
    }
    struct statistics *shared = shmat(id, NULL, 0);
    if (shared == (void *)-1) {
        perror("shmat");
        shmctl(id, IPC_RMID, NULL);
        return EXIT_FAILURE;
    }
    /* Linux keeps the marked segment alive until the last detach.
       Children inherit the attachment across fork. */
    if (shmctl(id, IPC_RMID, NULL) < 0) {
        perror("shmctl");
        shmdt(shared);
        return EXIT_FAILURE;
    }

    pid_t children[2];
    int started = 0;
    int failed = 0;
    for (int i = 0; i < 2; ++i) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            failed = 1;
            break;
        }
        if (pid == 0) {
            int status = read_file(argv[i + 1], &shared[i]);
            if (shmdt(shared) < 0) {
                perror("shmdt");
                status = 1;
            }
            _exit(status);
        }
        children[started++] = pid;
    }

    for (int i = 0; i < started; ++i) {
        int status;
        pid_t result;
        /* Retry if a signal interrupts waitpid before the child exits. */
        do {
            result = waitpid(children[i], &status, 0);
        } while (result < 0 && errno == EINTR);
        if (result < 0) {
            perror("waitpid");
            failed = 1;
        } else if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
            failed = 1;
        }
    }
    if (!failed) {
        puts("file,movie_id,count,average");
        for (int i = 0; i < 2; ++i) {
            for (int movie = 1; movie <= MOVIES; ++movie) {
                if (shared[i].count[movie])
                    printf("%d,%d,%" PRIu64 ",%.6f\n", i + 1, movie,
                           shared[i].count[movie],
                           (double)shared[i].sum[movie] / shared[i].count[movie]);
            }
        }
    }
    if (shmdt(shared) < 0) {
        perror("shmdt");
        failed = 1;
    }
    if (failed)
        fprintf(stderr, "Usage: %s <ratings-file-1> <ratings-file-2>\n", argv[0]);
    return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
