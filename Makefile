CC = gcc
CFLAGS = -Wall -Wextra -g -fsanitize=address,undefined

hello: main.c parser.c parser.h
	$(CC) $(CFLAGS) main.c parser.c -o hello

test: test.c parser.c parser.h
	$(CC) $(CFLAGS) test.c parser.c -o test
	./test

clean:
	rm -rf hello test test.dSYM

.PHONY: test clean
