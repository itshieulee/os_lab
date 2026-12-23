#include "common.h"
#include <sys/msg.h>
#define KEY 0x2452331
struct message { long type; char text[200]; };
int main(void) {
    int id = msgget(KEY, IPC_CREAT | 0600);
    if (id < 0) die("msgget");
    struct message m = {.type = 1};

    puts("Enter messages. Ctrl+D sends end.");
    while (fgets(m.text, sizeof m.text, stdin)) {
        m.text[strcspn(m.text, "\n")] = 0;
        if (msgsnd(id, &m, strlen(m.text)+1, 0) < 0) die("msgsnd");
    }
    strcpy(m.text, "end");
    if (msgsnd(id, &m, 4, 0) < 0) die("msgsnd");
return 0;
}
