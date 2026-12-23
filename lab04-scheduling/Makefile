CC = gcc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wpedantic
CPPFLAGS += -D_POSIX_C_SOURCE=200809L

.PHONY: all clean p1 p2 p3
all: p1 p2 p3

p1: fifo_demo
p2: fork_worker_demo
p3: fork_join

fifo_demo: p1/bktpool.c p1/fifo_demo.c p1/bktpool.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread $(LDFLAGS) -o $@ $(filter %.c,$^) $(LDLIBS)

fork_worker_demo: p2/fork_worker.c p2/fork_worker_demo.c p2/fork_worker.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(filter %.c,$^) $(LDLIBS)

fork_join: p3/fork_join.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread $(LDFLAGS) -o $@ $< $(LDLIBS)

clean:
	rm -f fifo_demo fork_worker_demo fork_join
