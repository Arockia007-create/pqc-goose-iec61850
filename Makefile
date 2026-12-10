DEPS    ?= $(CURDIR)/deps
CC      ?= gcc
CFLAGS  ?= -O2 -g -Wall -Wextra -Wno-unused-function
INC     = -Ibackend -Ibackend/crypto -Ibackend/security -Ibackend/communication
CFLAGS  += $(INC) -I$(DEPS)/include -I$(DEPS)/include/libiec61850
LDLIBS  = $(DEPS)/lib/libiec61850.a $(DEPS)/lib/libhal.a $(DEPS)/lib/liboqs.a -lcrypto -lpthread -lm

COMMON  = backend/crypto/crypto.c backend/crypto/handshake.c backend/security/secure_goose.c
HDRS    = $(wildcard backend/*.h backend/*/*.h)
BINS    = bin/bench_crypto bin/bench_mac bin/goose_e2e bin/handshake_net bin/security_tests

all: $(BINS)

bin/%: backend/benchmarking/%.c $(COMMON) $(HDRS)
	@mkdir -p bin
	$(CC) $(CFLAGS) -o $@ $< $(COMMON) $(LDLIBS)

bin/security_tests: backend/tests/security_tests.c $(COMMON) $(HDRS)
	@mkdir -p bin
	$(CC) $(CFLAGS) -o $@ $< $(COMMON) $(LDLIBS)

clean:
	rm -rf bin

.PHONY: all clean
