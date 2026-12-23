CC = gcc
CFLAGS = -std=c11 -O2 -Wall -Wextra -Wpedantic
.PHONY: all clean
all: matmul
matmul: matmul.c
	$(CC) $(CFLAGS) -pthread $< -o $@
clean:
	rm -f matmul
