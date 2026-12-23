CXX      ?= clang++
CXXFLAGS ?= -std=gnu++26 -O1 -g -Wall -Wextra -Werror \
            -fsanitize=address,undefined -fno-omit-frame-pointer

BIN := test_gfxbase

.PHONY: all test clean

all: $(BIN)

$(BIN): test_gfxbase.cpp host_shims.h
	$(CXX) $(CXXFLAGS) test_gfxbase.cpp -o $(BIN)

test: $(BIN)
	ASAN_OPTIONS=detect_leaks=0 ./$(BIN)

clean:
	rm -f $(BIN)
