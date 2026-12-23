CC = gcc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wpedantic
CPPFLAGS += -D_POSIX_C_SOURCE=200809L

.PHONY: all main clean FORCE
all: main
main: mypool

ifeq ($(WORK_THREAD),1)
CPPFLAGS += -DWORK_THREAD
THREAD_FLAGS = -pthread
endif

mypool: main.c bkwrk.c bktask.c bktpool.c bktpool.h FORCE
	$(CC) $(CPPFLAGS) $(CFLAGS) $(THREAD_FLAGS) $(LDFLAGS) -o $@ $(filter %.c,$^) $(LDLIBS)

clean:
	rm -f mypool *.o

FORCE:
