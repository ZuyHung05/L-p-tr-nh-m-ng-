CC = cc
CPPFLAGS += $(shell pkg-config --cflags libcjson sqlite3 openssl)
CFLAGS += -std=c11 -Wall -Wextra -g -D_POSIX_C_SOURCE=200809L -D_FILE_OFFSET_BITS=64
LDLIBS += $(shell pkg-config --libs libcjson sqlite3 openssl)
SOURCES = main.c io/io_multiplexing.c net/client.c net/stream.c protocol/frame.c protocol/command.c database/db.c auth/auth.c auth/hash.c
all: file_server
file_server: $(SOURCES) $(wildcard */*.h)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(SOURCES) -o $@ $(LDLIBS)
test_frame: ../tests/test_frame.c protocol/frame.c
	$(CC) $(CFLAGS) $^ -o $@
test_stream: ../tests/test_stream.c net/stream.c protocol/frame.c
	$(CC) $(CFLAGS) $^ -o $@
test: file_server test_frame test_stream
	./test_frame
	./test_stream
	python3 -m unittest discover -s ../tests -p 'test_*.py' -v
clean:
	rm -f file_server test_frame test_stream
.PHONY: all test clean
