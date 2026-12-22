CC      ?= clang
# _DEFAULT_SOURCE: glibc hides POSIX calls under -std=c11 without it; no-op on macOS.
CFLAGS  := -std=c11 -Wall -Wextra -Werror -O2 -Iinclude -D_DEFAULT_SOURCE -pthread
LDFLAGS := -pthread

SRC     := src/main.c src/net_udp.c src/normalizer.c src/spsc_ring.c
OBJ     := $(SRC:.c=.o)
DEP     := $(OBJ:.o=.d)
BIN     := project-md-norm

.PHONY: all clean test asan tsan
.NOTPARALLEL: # asan/tsan rely on "clean" finishing before "all"

all: $(BIN)

$(BIN): $(OBJ)
	$(CC) $(CFLAGS) $(OBJ) -o $@ $(LDFLAGS)

%.o: %.c
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

test:
	$(CC) $(CFLAGS) tests/test_ring.c src/spsc_ring.c -o test_ring $(LDFLAGS)
	./test_ring

# Rebuild everything with sanitizers and run the ring tests under them.
# Run "make clean" before going back to a normal build.
asan: CFLAGS += -fsanitize=address,undefined -g -O1
asan: clean all test

tsan: CFLAGS += -fsanitize=thread -g -O1
tsan: clean all test

clean:
	rm -f $(OBJ) $(DEP) $(BIN) test_ring
	rm -rf test_ring.dSYM

-include $(DEP)
