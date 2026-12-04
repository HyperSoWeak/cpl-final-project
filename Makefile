CXX := g++
CXXFLAGS := -std=c++23 -Wall -Wextra -Wpedantic -Iinclude
BUILD_DIR := build
TARGET := $(BUILD_DIR)/app
TEST_TARGET := $(BUILD_DIR)/tests

SRC_FILES := $(wildcard src/*.cpp)
LIB_SRCS := $(filter-out src/main.cpp, $(SRC_FILES))
TEST_SRCS := $(wildcard tests/*.cpp)

GTEST_CFLAGS := $(shell pkg-config --cflags gtest_main 2>/dev/null)
GTEST_LIBS := $(shell pkg-config --libs gtest_main 2>/dev/null)

.PHONY: all run test clean

all: $(TARGET)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(TARGET): $(SRC_FILES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(SRC_FILES) -o $(TARGET)

run: $(TARGET)
	./$(TARGET)

test: $(TEST_SRCS) $(LIB_SRCS) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(GTEST_CFLAGS) $(LIB_SRCS) $(TEST_SRCS) $(GTEST_LIBS) -o $(TEST_TARGET)
	./$(TEST_TARGET)

clean:
	rm -rf $(BUILD_DIR)
