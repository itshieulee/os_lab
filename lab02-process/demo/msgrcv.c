#include "common.h"
#include <sys/msg.h>
#define KEY 0x2452331
struct message { long type; char text[200]; };
int main(void) {
    int id = msgget(KEY, IPC_CREAT | 0600);
    if (id < 0) die("msgget");
    struct message m = {.type = 1};

    puts("Waiting for messages...");
    for (;;) {
        ssize_t n = msgrcv(id, &m, sizeof m.text-1, 1, 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            die("msgrcv");
        }
        m.text[n] = 0;
        printf("received=%s\n", m.text);
        if (!strcmp(m.text, "end")) break;
    }
    if (msgctl(id, IPC_RMID, NULL) < 0) die("msgctl");
return 0;
}
