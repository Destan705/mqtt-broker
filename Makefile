CC = gcc
CFLAGS = -Wall -Wextra -g -fsanitize=address,undefined -Isrc

# Every broker file except main.c. The tests use these too.
SRC = src/buffer.c src/parser.c src/subs.c src/tree.c src/qos.c src/wal.c
HDR = $(wildcard src/*.h)

hello: src/main.c $(SRC) $(HDR)
	$(CC) $(CFLAGS) src/main.c $(SRC) -o hello

test: tests/test.c $(SRC) $(HDR)
	$(CC) $(CFLAGS) tests/test.c $(SRC) -o test
	./test

# broker + fake weather stations + dashboard
demo: hello
	FILTER='$(FILTER)' scripts/demo.sh

# kills the broker again and again, and checks that nothing confirmed is lost
crash: hello
	scripts/crash_test.sh $(ROUNDS)

# sends the broker random broken packets: make fuzz SECONDS=3600 SEED=7
SECONDS = 60
fuzz: tests/fuzz.c src/main.c $(SRC) $(HDR)
	$(CC) $(CFLAGS) -O1 -U_FORTIFY_SOURCE -fno-sanitize-recover=all tests/fuzz.c $(SRC) -o fuzz
	./fuzz $(SECONDS) $(SEED)

clean:
	rm -rf hello test fuzz test.dSYM

.PHONY: test demo crash fuzz clean
