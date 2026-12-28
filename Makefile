CC ?= gcc
CFLAGS ?= -std=c99 -Wall -Wextra

.PHONY: all run test clean demo

all: comment-system/comment_system

comment-system/comment_system: comment-system/comment_system.c
	$(CC) $(CFLAGS) $< -o $@

run: comment-system/comment_system
	./comment-system/comment_system

demo: comment-system/comment_system
	./comment-system/comment_system --demo

test: tests/test_comment_system
	./tests/test_comment_system

tests/test_comment_system: tests/test_comment_system.c comment-system/comment_system.c
	$(CC) $(CFLAGS) $< -o $@

clean:
	rm -f comment-system/comment_system comment-system/comment_system.exe tests/test_comment_system tests/test_comment_system.exe
