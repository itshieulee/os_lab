CC = gcc
CFLAGS = -Wall -Wextra -std=c11

all: cnew

cnew: main.c
	$(CC) $(CFLAGS) main.c -o cnew

install: cnew
	install -m 755 cnew /usr/local/bin/cnew
	@echo "cnew installed successfully."

uninstall:
	rm -f /usr/local/bin/cnew
	$(MAKE) clean
	@echo "cnew uninstalled successfully."

clean:
	rm -f cnew *.o
