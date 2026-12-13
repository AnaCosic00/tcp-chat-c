CC      = gcc
CFLAGS  = -Wall -Wextra -Werror -std=c11 -g
SAN     = -fsanitize=address,undefined

all: server client

server: src/server.c
	$(CC) $(CFLAGS) -o $@ $<

client: src/client.c
	$(CC) $(CFLAGS) -o $@ $<

# build s AddressSanitizerom i UBSan-om za testiranje
debug: CFLAGS += $(SAN)
debug: clean all

clean:
	rm -f server client

.PHONY: all debug clean