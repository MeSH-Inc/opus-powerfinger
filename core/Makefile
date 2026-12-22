# SPDX-License-Identifier: MIT
CC = cc
CFLAGS = -std=c11 -g -O1 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
	 -fsanitize=address,undefined -fno-sanitize-recover=all

../build/test_powerfinger: test_powerfinger.c powerfinger.c powerfinger.h Makefile
	mkdir -p ../build
	$(CC) $(CFLAGS) -o $@ test_powerfinger.c powerfinger.c -lm

test: ../build/test_powerfinger
	./$<

.PHONY: test
.DEFAULT_GOAL := test
