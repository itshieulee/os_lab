CC = gcc
CFLAGS = -std=c11 -O2 -Wall -Wextra -Wpedantic
.PHONY: all clean
all: matmul matmul_process
matmul: matmul.c
	$(CC) $(CFLAGS) -pthread $< -o $@
matmul_process: matmul_process.c
	$(CC) $(CFLAGS) -pthread $< -o $@
clean:
	rm -f matmul matmul_process
