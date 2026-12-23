#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    if (argc != 2 || !argv[1][0]) {
        fprintf(stderr, "Usage: %s <mapped-file>\n", argv[0]);
        return EXIT_FAILURE;
    }
    int fd = open(argv[1], O_RDWR | O_CREAT, 0600);
    if (fd < 0) {
        perror("open");
        fprintf(stderr, "Usage: %s <mapped-file>\n", argv[0]);
        return EXIT_FAILURE;
    }
    int failed = 0;
    struct stat info;
    if (fstat(fd, &info) < 0 || !S_ISREG(info.st_mode)) {
        fprintf(stderr, "mapped-file must be a regular file\n");
        close(fd);
        fprintf(stderr, "Usage: %s <mapped-file>\n", argv[0]);
        return EXIT_FAILURE;
    }
    /* Keep any existing tail, extending only a short file. The first
       4096 bytes are the demonstration area and will be overwritten. */
    if (info.st_size < 4096 && ftruncate(fd, 4096) < 0) {
        perror("ftruncate");
        close(fd);
        return EXIT_FAILURE;
    }
    char *shared = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (shared == MAP_FAILED) {
        perror("mmap");
        close(fd);
        return EXIT_FAILURE;
    }
    close(fd);
    memset(shared, 0, 4096);
    strcpy(shared, "hello from parent");
    setbuf(stdout, NULL);
    pid_t child = fork();
    if (child < 0) {
        perror("fork");
        failed = 1;
    } else if (child == 0) {
        printf("Child reads: %s\n", shared);
        strcpy(shared, "reply from child");
        if (munmap(shared, 4096) < 0) {
            perror("munmap");
            _exit(EXIT_FAILURE);
        }
        _exit(EXIT_SUCCESS);
    } else {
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
        } else {
            printf("Parent reads: %s\n", shared);
            if (strcmp(shared, "reply from child") != 0)
                failed = 1;
        }
    }
    if (msync(shared, 4096, MS_SYNC) < 0) {
        perror("msync");
        failed = 1;
    }
    if (munmap(shared, 4096) < 0) {
        perror("munmap");
        failed = 1;
    }
    if (!failed)
        printf("Shared mapping released; data saved in %s\n", argv[1]);
    return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
