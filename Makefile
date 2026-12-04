CC = gcc
CFLAGS = -Wall -Wextra -g -fsanitize=address,undefined

hello: main.c parser.c parser.h
	$(CC) $(CFLAGS) main.c parser.c -o hello

clean:
	rm -f hello