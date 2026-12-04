CXX := g++
CXXFLAGS := -std=c++23 -Wall -Wextra -Wpedantic -Iinclude
BUILD_DIR := build
TARGET := $(BUILD_DIR)/app
TEST_TARGET := $(BUILD_DIR)/tests

# Recursive to match CMakeLists.txt (GLOB_RECURSE) and build.ps1 (-Recurse)
SRC_FILES := $(shell find src -name '*.cpp')
LIB_SRCS := $(filter-out src/main.cpp, $(SRC_FILES))
TEST_SRCS := $(shell find tests -name '*.cpp')
HEADERS := $(shell find include -name '*.hpp')
EXAMPLE_SRCS := $(wildcard examples/*.cpp)
EXAMPLE_BINS := $(patsubst examples/%.cpp,$(BUILD_DIR)/example_%,$(EXAMPLE_SRCS))

GTEST_CFLAGS := $(shell pkg-config --cflags gtest_main 2>/dev/null)
GTEST_LIBS := $(shell pkg-config --libs gtest_main 2>/dev/null)

.PHONY: all run test examples run-ansi run-storage run-tui clean

all: $(TARGET)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(TARGET): $(SRC_FILES) $(HEADERS) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(SRC_FILES) -o $(TARGET)

run: $(TARGET)
	./$(TARGET)

test: $(TEST_SRCS) $(LIB_SRCS) $(HEADERS) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(GTEST_CFLAGS) $(LIB_SRCS) $(TEST_SRCS) $(GTEST_LIBS) -o $(TEST_TARGET)
	./$(TEST_TARGET)

examples: $(EXAMPLE_BINS)

$(BUILD_DIR)/example_%: examples/%.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $< -o $@

run-ansi: $(BUILD_DIR)/example_ansi_menu
	./$(BUILD_DIR)/example_ansi_menu

run-storage: $(BUILD_DIR)/example_file_storage
	./$(BUILD_DIR)/example_file_storage

run-tui: $(BUILD_DIR)/example_tui_order
	./$(BUILD_DIR)/example_tui_order

clean:
	rm -rf $(BUILD_DIR)
