CC = gcc
CFLAGS = -std=c11 -O2 -Wall -Wextra -Wpedantic
PROGRAMS = sum_serial sum_multi-thread sum_fork

.PHONY: all clean
all: $(PROGRAMS)

sum_serial: sum_serial.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(LDLIBS)

sum_multi-thread: sum_multi-thread.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread $(LDFLAGS) -o $@ $< $(LDLIBS)

sum_fork: sum_fork.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(LDLIBS)

clean:
	$(RM) $(PROGRAMS)
