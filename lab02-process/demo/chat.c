#include "common.h"
#include <pthread.h>
#include <sys/msg.h>
#define KEY 0x2452332
struct message { long type; char text[200]; };
struct receiver_args { int id; long type; };
static void *receive_messages(void *arg) {
    struct receiver_args *a=arg;
    struct message m;
    for (;;) {
        ssize_t n=msgrcv(a->id,&m,sizeof m.text-1,a->type,0);
        if (n<0) {
            if (errno==EINTR) continue;
            perror("msgrcv"); return (void *)1;
        }
        m.text[n]=0;
        printf("Peer: %s\n",m.text);
        if (!strcmp(m.text,"/quit")) return NULL;
    }
}
int main(int argc,char **argv) {
    if (argc==2 && !strcmp(argv[1],"--clean")) {
        int id=msgget(KEY,0600);
        if (id<0 && errno==ENOENT) return 0;
        if (id<0) die("msgget");
        if (msgctl(id,IPC_RMID,NULL)<0) die("msgctl");
        return 0;
    }
    if (argc!=2 || (strcmp(argv[1],"A") && strcmp(argv[1],"B"))) {
        fprintf(stderr,"Usage: %s A|B\n",argv[0]); return 1;
    }
    int is_a=!strcmp(argv[1],"A");
    int id=msgget(KEY,IPC_CREAT|0600);
    if (id<0) die("msgget");
    struct receiver_args args={id,is_a ? 2 : 1};
    pthread_t t;
    int e=pthread_create(&t,NULL,receive_messages,&args);
    if (e) { fprintf(stderr,"pthread_create: %s\n",strerror(e)); return 1; }
    struct message m={.type=is_a ? 1 : 2};
    puts("Chat ready. Both sides must send /quit to finish.");
    int failed=0;
    for (;;) {
        if (!fgets(m.text,sizeof m.text,stdin)) strcpy(m.text,"/quit");
        m.text[strcspn(m.text,"\n")]=0;
        if (msgsnd(id,&m,strlen(m.text)+1,0)<0) {
            perror("msgsnd"); failed=1;
            pthread_cancel(t); break;
        }
        if (!strcmp(m.text,"/quit")) break;
    }
    void *result=NULL;
    e=pthread_join(t,&result);
    if (e) { fprintf(stderr,"pthread_join: %s\n",strerror(e)); return 1; }
    if (result) failed=1;
    return failed;
}
