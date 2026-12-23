#include "common.h"
#include <fcntl.h>
#include <sys/mman.h>
int main(int argc,char **argv) {
    const char *path=argc==2 ? argv[1] : "mmap-demo.dat";
    if (argc>2) { fprintf(stderr,"Usage: %s [new-file]\n",argv[0]); return 1; }
    int fd=open(path,O_RDWR|O_CREAT|O_EXCL,0600);
    if (fd<0) die("open (choose a new filename)");
    if (ftruncate(fd,4096)<0) { close(fd); unlink(path); die("ftruncate"); }
    char *mem=mmap(NULL,4096,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    if (mem==MAP_FAILED) { close(fd); unlink(path); die("mmap"); }
    close(fd);
    strcpy(mem,"hello from parent");
    setbuf(stdout,NULL);
    pid_t pid=fork();
    if (pid<0) { munmap(mem,4096); unlink(path); die("fork"); }
    if (!pid) {
        printf("Child reads: %s\n",mem);
        strcpy(mem,"reply from child");
        munmap(mem,4096);
        _exit(0);
    }
    reap(pid);
    printf("Parent reads: %s\n",mem);
    if (msync(mem,4096,MS_SYNC)<0) die("msync");
    if (munmap(mem,4096)<0) die("munmap");
    printf("Persisted to %s (retained for inspection).\n",path);
    return 0;
}
