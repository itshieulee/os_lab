CC = gcc
CPPFLAGS += -D_POSIX_C_SOURCE=200809L
CFLAGS ?= -O2 -g
CFLAGS += -std=c11 -Wall -Wextra -Wpedantic -pthread
LDLIBS += -pthread
.PHONY: all demo clean
all: aggsum
aggsum: aggsum.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< -o $@ $(LDLIBS)
demo: aggsum
	./aggsum 10003 8 42
clean:
	rm -f aggsum main.o
