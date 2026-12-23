CC = gcc
CFLAGS = -std=c11 -D_POSIX_C_SOURCE=200809L -O2 -Wall -Wextra -Wpedantic
PROGRAMS = hello_wait hello_fork multivar reader writer msgsnd msgrcv hello_thread ratings sum_serial sum_multi-thread sum_fork chat mmap_demo
.PHONY: all clean check
all: $(PROGRAMS)
$(PROGRAMS): %: %.c common.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread $(LDFLAGS) -o $@ $< $(LDLIBS)
check: all
	bash check.sh
clean:
	$(RM) $(PROGRAMS)
