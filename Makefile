CC ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wpedantic
TARGET := blockscope
SOURCE := src/blockscope.c

.PHONY: all clean test

all: $(TARGET)

$(TARGET): $(SOURCE)
	$(CC) $(CFLAGS) $(SOURCE) -o $(TARGET)

test: $(TARGET)
	python3 tests/test_blockscope.py ./$(TARGET)

clean:
	rm -f $(TARGET)
