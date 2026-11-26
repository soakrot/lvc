#!/usr/bin/env bash

CFLAGS="-std=gnu23"
LIBS="-lncurses"
SRCS=$(find './src' -name '*.c')

clang $CFLAGS -o 'lvc' $SRCS $LIBS
