#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

struct _range { int start, end; };
static int *shrdarrbuf;
static long long sumbuf;
static pthread_mutex_t mtx = PTHREAD_MUTEX_INITIALIZER;

static void check(int rc)
{
    if (rc) { fprintf(stderr, "pthread: %s\n", strerror(rc)); exit(EXIT_FAILURE); }
}

int generate_array_data(int *buf, int arraysize, int seednum)
{
    if (!buf || arraysize <= 0) return -1;

    srand((unsigned)seednum);
    for (int i = 0; i < arraysize; ++i) buf[i] = rand() % 101;
    return 0;
}
static int parse(const char *s, int *out)
{
    char *end;
    if (!s || !*s || isspace((unsigned char)*s)) return -1;
    errno = 0;
    long n = strtol(s, &end, 0);
    if (errno || *end || n < INT_MIN || n > INT_MAX) return -1;
    *out = (int)n;
    return 0;
}
void *sum_worker(void *arg)
{
    const struct _range *range = arg;
    long long local = 0;
    for (int i = range->start; i <= range->end; ++i) local += shrdarrbuf[i];
    check(pthread_mutex_lock(&mtx));
    sumbuf += local;
    check(pthread_mutex_unlock(&mtx));
    return NULL;
}
int main(int argc, char **argv)
{
    int arrsz = 0, tnum = 0, seed = 1024;
    if ((argc != 3 && argc != 4) || parse(argv[1], &arrsz) ||
        parse(argv[2], &tnum) || (argc == 4 && parse(argv[3], &seed)) ||
        arrsz <= 0 || tnum <= 0 || arrsz / tnum < 5) {
        fprintf(stderr, "Usage: %s <arrsz> <tnum> [seednum]\n"
                "Positive sizes; arrsz / tnum >= 5; seed is a signed int (default 1024).\n", argv[0]);
        return 1;
    }
    if ((size_t)arrsz > SIZE_MAX / sizeof(int) ||
        (size_t)tnum > SIZE_MAX / sizeof(pthread_t) ||
        (size_t)tnum > SIZE_MAX / sizeof(struct _range)) return 1;
    shrdarrbuf = malloc((size_t)arrsz * sizeof *shrdarrbuf);
    struct _range *ranges = malloc((size_t)tnum * sizeof *ranges);
    pthread_t *threads = malloc((size_t)tnum * sizeof *threads);
    if (!shrdarrbuf || !ranges || !threads) {
        perror("malloc"); free(shrdarrbuf); free(ranges); free(threads); return 1;
    }
    generate_array_data(shrdarrbuf, arrsz, seed);
    long long expected = 0;
    for (int i = 0; i < arrsz; ++i) expected += shrdarrbuf[i];

    fflush(NULL);
    pid_t child = fork();
    if (child < 0) { perror("fork"); free(shrdarrbuf); free(ranges); free(threads); return 1; }
    if (child == 0) {
        printf("sequence sum results %lld\n", expected);
        fflush(stdout);
        _exit(0);
    }
    int made = 0, rc = 0, pos = 0;
    for (int i = 0; i < tnum; ++i) {
        int length = arrsz / tnum + (i < arrsz % tnum);
        ranges[i] = (struct _range){pos, pos + length - 1};
        pos += length;
        rc = pthread_create(&threads[i], NULL, sum_worker, &ranges[i]);
        if (rc) { fprintf(stderr, "pthread_create: %s\n", strerror(rc)); break; }
        ++made;
    }
    for (int i = 0; i < made; ++i) check(pthread_join(threads[i], NULL));
    int status = 0;
    pid_t waited;
    do { waited = waitpid(child, &status, 0); } while (waited < 0 && errno == EINTR);
    int bad = rc || waited < 0 || !WIFEXITED(status) || WEXITSTATUS(status) || sumbuf != expected;
    printf("aggsum gives sum result %lld; expected %lld; %s\n", sumbuf, expected, bad ? "FAIL" : "PASS");
    free(threads); free(ranges); free(shrdarrbuf);
    check(pthread_mutex_destroy(&mtx));
    return bad ? 1 : 0;
}
