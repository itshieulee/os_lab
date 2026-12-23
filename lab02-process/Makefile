CC = gcc
CFLAGS = -std=c11 -O2 -Wall -Wextra -Wpedantic
PROGRAMS = movie_average_shm sum_serial sum_multi_thread message_queue mmap_share

.PHONY: all clean p1 p2 p3 p4
all: $(PROGRAMS)
p1: movie_average_shm
p2: sum_serial sum_multi_thread
p3: message_queue
p4: mmap_share

movie_average_shm: p1/movie_average_shm.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(LDLIBS)
sum_serial: p2/sum_serial.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(LDLIBS)
sum_multi_thread: p2/sum_multi_thread.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread $(LDFLAGS) -o $@ $< $(LDLIBS)
message_queue: p3/message_queue.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread $(LDFLAGS) -o $@ $< $(LDLIBS)
mmap_share: p4/mmap_share.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(LDLIBS)
clean:
	$(RM) $(PROGRAMS)
