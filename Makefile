CC := gcc
CFLAGS := -std=gnu17
DEBUG := -Wall -g -O0
LDFLAGS := -lncurses
SRC_DIR := ./src
SRCS := $(shell find $(SRC_DIRS) -name '*.c')
OUT := lvc

all: $(OUT)

run: $(OUT)
	./lvc /var/log/messages.log -n

debug: $(SRCS)
	$(CC) $(CFLAGS) $(DEBUG) -o $(OUT) $^ $(LDFLAGS)
	./$(OUT) /var/log/messages.log -n

lvc: $(SRCS)
	$(CC) $(CFLAGS) -o $(OUT) $^ $(LDFLAGS)

clean:
	rm -f lvc
