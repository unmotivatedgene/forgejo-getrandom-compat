CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -Werror

.PHONY: all test regression clean

all: libgetrandom-compat.so

libgetrandom-compat.so: getrandom-compat.c
	$(CC) $(CFLAGS) -fPIC -shared -o $@ $<

test-getrandom: test-getrandom.c
	$(CC) $(CFLAGS) -o $@ $<

test: all test-getrandom
	LD_PRELOAD="$(CURDIR)/libgetrandom-compat.so" ./test-getrandom

regression:
	./scripts/regression.sh

clean:
	rm -f libgetrandom-compat.so test-getrandom
