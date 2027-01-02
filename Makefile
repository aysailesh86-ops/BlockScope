CC ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wpedantic
TARGET := blockscope
SOURCE := src/blockscope.c

.PHONY: all clean test debug benchmark
all: $(TARGET)

$(TARGET): $(SOURCE)
	$(CC) $(CFLAGS) $(SOURCE) -o $(TARGET)

test: $(TARGET)
	python3 tests/test_blockscope.py ./$(TARGET)

debug:
	$(CC) -std=c11 -O0 -g -Wall -Wextra -Wpedantic -fsanitize=address,undefined $(SOURCE) -o $(TARGET)-debug

benchmark: $(TARGET)
	python3 bench/benchmark.py ./$(TARGET)

clean:
	rm -f $(TARGET) $(TARGET)-debug
