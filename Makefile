CC = gcc
CFLAGS = -Wall -Wextra -g -fsanitize=address,undefined

hello: main.c buffer.c parser.c subs.c buffer.h parser.h client.h subs.h
	$(CC) $(CFLAGS) main.c buffer.c parser.c subs.c -o hello

test: test.c buffer.c parser.c subs.c buffer.h parser.h client.h subs.h
	$(CC) $(CFLAGS) test.c buffer.c parser.c subs.c -o test
	./test

clean:
	rm -rf hello test test.dSYM

.PHONY: test clean
