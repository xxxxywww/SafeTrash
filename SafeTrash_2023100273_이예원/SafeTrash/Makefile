CC = gcc
CPPFLAGS = -D_GNU_SOURCE -Iinclude
CFLAGS = -std=c11 -O2 -Wall -Wextra -Wpedantic
SRC = $(wildcard src/*.c)
.PHONY: all test clean
all: safetrash
safetrash: $(SRC) include/safetrash.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(SRC) -o $@
safetrash-test: $(SRC) include/safetrash.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -DSAFETRASH_TEST $(SRC) -o $@
test: safetrash safetrash-test
	python3 tests/run_tests.py
clean:
	rm -f safetrash safetrash-test
