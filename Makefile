CC := gcc
CFLAGS := -std=gnu11 -Wall -g
LDFLAGS := -lncurses -lpanel
SRC_DIR := ./src
SRCS := $(shell find $(SRC_DIRS) -name '*.c')

all: lvc

lvc: $(SRCS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

clean:
	rm -f lvc
