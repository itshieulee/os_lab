CC = gcc
CPPFLAGS += -D_POSIX_C_SOURCE=200809L
CFLAGS ?= -O2 -g
CFLAGS += -std=c11 -Wall -Wextra -Wpedantic -pthread
LDLIBS += -pthread
PROGRAMS = seqlock_demo aggsum logbuf wait_notify periodic_detector async_resource lockfree_stack
PRACTICE_PROGRAMS = mutex_demo pc_demo philosophers_demo
API_PROGRAMS = api_mutexlock api_rwlock api_spinlock api_sem api_condlock
.PHONY: all clean demo practice api p1 p2 p3 p4 p5 p6 p7
all: $(PROGRAMS)
practice: $(PRACTICE_PROGRAMS)
api: $(API_PROGRAMS)
demo: all
	@set -e; for program in $(PROGRAMS); do \
		echo "--- $$program ---"; \
		if [ "$$program" = aggsum ]; then timeout 20s ./$$program 10003 8 42; \
		else timeout 20s ./$$program; fi; \
	done
p1: seqlock_demo
p2: aggsum
p3: logbuf
p4: wait_notify
p5: periodic_detector
p6: async_resource
p7: lockfree_stack
seqlock_demo: ex1seqlock/seqlock.c ex1seqlock/seqlock_demo.c ex1seqlock/seqlock.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) ex1seqlock/seqlock.c ex1seqlock/seqlock_demo.c -o $@ $(LDLIBS)
aggsum: ex2aggsum/aggsum.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< -o $@ $(LDLIBS)
logbuf: ex3logbuf/logbuf.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< -o $@ $(LDLIBS)
wait_notify: p4/wait_notify.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< -o $@ $(LDLIBS)
periodic_detector: p5/periodic_detector.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< -o $@ $(LDLIBS)
async_resource: p6/async_resource.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< -o $@ $(LDLIBS)
lockfree_stack: p7/lockfree_stack.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< -o $@ $(LDLIBS)
mutex_demo: p1mutex/shrdmem.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< -o $@ $(LDLIBS)
pc_demo: p2pc/pc.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< -o $@ $(LDLIBS)
philosophers_demo: p3dinPhil/dinPhil.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< -o $@ $(LDLIBS)
api_%: API/%.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< -o $@ $(LDLIBS)
clean:
	rm -f $(PROGRAMS) $(PRACTICE_PROGRAMS) $(API_PROGRAMS)
