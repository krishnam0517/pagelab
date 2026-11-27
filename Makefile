CXX      := g++
CC       := gcc
CXXFLAGS := -std=c++17 -O3 -Wall -Wextra
CFLAGS   := -std=c11 -O2 -Wall -Wextra

SRC_DIR  := src
TEST_DIR := tests
WORK_DIR := workloads
BIN_DIR  := bin
OBJ_DIR  := build

CORE_SRCS := $(SRC_DIR)/page_table.cpp \
             $(SRC_DIR)/tlb.cpp \
             $(SRC_DIR)/policies.cpp \
             $(SRC_DIR)/trace_reader.cpp \
             $(SRC_DIR)/stats_engine.cpp \
             $(SRC_DIR)/frame_manager.cpp

CORE_OBJS := $(patsubst $(SRC_DIR)/%.cpp,$(OBJ_DIR)/%.o,$(CORE_SRCS))
MAIN_OBJ  := $(OBJ_DIR)/main.o
TEST_OBJ  := $(OBJ_DIR)/test_suite.o

TARGET    := $(BIN_DIR)/pagelab
TEST_BIN  := $(BIN_DIR)/test_suite
QSORT_BIN := $(BIN_DIR)/quicksort
MATMUL_BIN:= $(BIN_DIR)/matmul

.PHONY: all clean test workloads dirs

all: dirs $(TARGET) $(TEST_BIN) workloads

dirs:
	@mkdir -p $(BIN_DIR) $(OBJ_DIR) results

$(TARGET): $(CORE_OBJS) $(MAIN_OBJ)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(TEST_BIN): $(CORE_OBJS) $(TEST_OBJ)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OBJ_DIR)/test_suite.o: $(TEST_DIR)/test_suite.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

workloads: dirs $(QSORT_BIN) $(MATMUL_BIN)

$(QSORT_BIN): $(WORK_DIR)/quicksort.c
	$(CC) $(CFLAGS) $< -o $@

$(MATMUL_BIN): $(WORK_DIR)/matmul.c
	$(CC) $(CFLAGS) $< -o $@

test: $(TEST_BIN)
	./$(TEST_BIN)

clean:
	rm -rf $(OBJ_DIR) $(BIN_DIR)