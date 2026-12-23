#define _DEFAULT_SOURCE
#include "common.h"
#include <sys/mman.h>
#include <stdint.h>
#include <inttypes.h>
#define MOVIES 1682
struct stats { uint64_t sum[MOVIES+1], count[MOVIES+1]; };
static int read_ratings(const char *path, struct stats *s) {
    FILE *f=fopen(path,"r");
    if (!f) { perror(path); return 1; }
    char line[512];
    unsigned long row=0;
    while (fgets(line,sizeof line,f)) {
        ++row;
        int user,movie,rating; long long timestamp; char extra;
        if (sscanf(line,"%d %d %d %lld %c",&user,&movie,&rating,&timestamp,&extra)!=4
            || user<1 || movie<1 || movie>MOVIES || rating<1 || rating>5
            || timestamp<0) {
            fprintf(stderr,"%s line %lu: invalid rating\n",path,row);
            fclose(f); return 1;
        }
        if (s->sum[movie]>UINT64_MAX-(unsigned)rating ||
            s->count[movie]==UINT64_MAX) {
            fprintf(stderr,"Rating overflow\n"); fclose(f); return 1;
        }
        s->sum[movie]+=(unsigned)rating;
        s->count[movie]++;
    }
    int failed=ferror(f);
    if (failed) perror("read");
    fclose(f);
    return failed ? 1 : 0;
}
int main(int argc,char **argv) {
    if (argc!=3) { fprintf(stderr,"Usage: %s file1 file2\n",argv[0]); return 1; }
    struct stats *s=mmap(NULL,2*sizeof *s,PROT_READ|PROT_WRITE,
                         MAP_SHARED|MAP_ANONYMOUS,-1,0);
    if (s==MAP_FAILED) die("mmap");
    pid_t children[2];
    int started=0, failed=0;
    for (int i=0;i<2;++i) {
        pid_t pid=fork();
        if (pid<0) { perror("fork"); failed=1; break; }
        if (!pid) _exit(read_ratings(argv[i+1],&s[i]));
        children[started++]=pid;
    }
    for (int i=0;i<started;++i) {
        int status; pid_t r;
        do { r=waitpid(children[i],&status,0); } while(r<0 && errno==EINTR);
        if (r<0 || !WIFEXITED(status) || WEXITSTATUS(status)) failed=1;
    }
    if (!failed) {
        puts("file,movie,count,average");
        for (int i=0;i<2;++i)
            for (int m=1;m<=MOVIES;++m)
                if (s[i].count[m])
                    printf("%d,%d,%" PRIu64 ",%.6f\n",i+1,m,s[i].count[m],
                           (double)s[i].sum[m]/s[i].count[m]);
    }
    if (munmap(s,2*sizeof *s)<0) die("munmap");
    return failed;
}
