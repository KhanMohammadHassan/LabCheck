ifeq ($(origin CC),default)
CC := gcc
endif
INC_DIR  := include
SRC_DIR  := src
OBJ_DIR  := build/obj
BUILD_DIR := build
TEST_DIR := tests

CPPFLAGS += -D_POSIX_C_SOURCE=200809L -I$(INC_DIR)
CFLAGS   += -std=c11 -Wall -Wextra -Wpedantic -Werror=implicit-function-declaration -O2
LDFLAGS  +=
LDLIBS   += -lncurses

CORE_SRCS := \
	$(SRC_DIR)/challenge.c \
	$(SRC_DIR)/compiler.c \
	$(SRC_DIR)/process_runner.c \
	$(SRC_DIR)/evaluator.c

APP_SRCS := \
	$(CORE_SRCS) \
	$(SRC_DIR)/storage.c \
	$(SRC_DIR)/editor.c \
	$(SRC_DIR)/ui.c \
	$(SRC_DIR)/app.c \
	$(SRC_DIR)/main.c

VERIFY_SRCS := \
	$(SRC_DIR)/verify_main.c \
	$(CORE_SRCS)

EVAL_WORKER_SRCS := \
	$(SRC_DIR)/eval_worker_main.c \
	$(CORE_SRCS)

CORE_OBJS        := $(patsubst $(SRC_DIR)/%.c,$(OBJ_DIR)/%.o,$(CORE_SRCS))
APP_OBJS         := $(patsubst $(SRC_DIR)/%.c,$(OBJ_DIR)/%.o,$(APP_SRCS))
VERIFY_OBJS      := $(patsubst $(SRC_DIR)/%.c,$(OBJ_DIR)/%.o,$(VERIFY_SRCS))
EVAL_WORKER_OBJS := $(patsubst $(SRC_DIR)/%.c,$(OBJ_DIR)/%.o,$(EVAL_WORKER_SRCS))

# Independent module test binaries (subsequent milestones add test-runner,
# test-evaluator, test-storage, and test-editor and append them to `test`).
TEST_CHALLENGE_OBJS := $(OBJ_DIR)/challenge.o $(OBJ_DIR)/unit/test_challenge.o
TEST_CHALLENGE_BIN  := $(BUILD_DIR)/test_challenge

TEST_COMPILER_OBJS  := $(OBJ_DIR)/compiler.o $(OBJ_DIR)/unit/test_compiler.o
TEST_COMPILER_BIN   := $(BUILD_DIR)/test_compiler

TEST_RUNNER_OBJS    := $(OBJ_DIR)/process_runner.o $(OBJ_DIR)/unit/test_runner.o
TEST_RUNNER_BIN     := $(BUILD_DIR)/test_runner

TEST_EVALUATOR_OBJS := $(OBJ_DIR)/challenge.o $(OBJ_DIR)/compiler.o $(OBJ_DIR)/process_runner.o $(OBJ_DIR)/evaluator.o $(OBJ_DIR)/unit/test_evaluator.o
TEST_EVALUATOR_BIN  := $(BUILD_DIR)/test_evaluator

TEST_STORAGE_OBJS   := $(OBJ_DIR)/storage.o $(OBJ_DIR)/unit/test_storage.o
TEST_STORAGE_BIN    := $(BUILD_DIR)/test_storage

TEST_EDITOR_OBJS    := $(OBJ_DIR)/editor.o $(OBJ_DIR)/unit/test_editor.o
TEST_EDITOR_BIN     := $(BUILD_DIR)/test_editor

TEST_VERIFIER_OBJS  := $(OBJ_DIR)/unit/test_verifier.o
TEST_VERIFIER_BIN   := $(BUILD_DIR)/test_verifier

TEST_APP_OBJS       := $(OBJ_DIR)/app.o $(OBJ_DIR)/challenge.o $(OBJ_DIR)/compiler.o $(OBJ_DIR)/process_runner.o $(OBJ_DIR)/evaluator.o $(OBJ_DIR)/storage.o $(OBJ_DIR)/mocks/ui_stub.o $(OBJ_DIR)/mocks/editor_stub.o $(OBJ_DIR)/unit/test_app.o
TEST_APP_BIN        := $(BUILD_DIR)/test_app

TEST_MAIN_OBJS      := $(OBJ_DIR)/unit/test_main.o
TEST_MAIN_BIN       := $(BUILD_DIR)/test_main

APP_BIN         := $(BUILD_DIR)/labcheck
VERIFY_BIN      := $(BUILD_DIR)/verify_challenges
EVAL_WORKER_BIN := $(BUILD_DIR)/labcheck_eval_worker

HEADERS := $(wildcard $(INC_DIR)/*.h)

.PHONY: all eval-worker test test-challenge test-compiler test-runner test-evaluator test-storage test-editor test-editor-manual test-verifier test-app test-main verify-challenges headers-check clean

all: $(APP_BIN)

$(APP_BIN): $(APP_OBJS)
	@mkdir -p "$(dir $@)"
	$(CC) $(LDFLAGS) -o "$@" $(APP_OBJS) $(LDLIBS) -lm

verify-challenges: $(VERIFY_BIN)

$(VERIFY_BIN): $(VERIFY_OBJS)
	@mkdir -p "$(dir $@)"
	$(CC) $(LDFLAGS) -o "$@" $(VERIFY_OBJS) -lm

eval-worker: $(EVAL_WORKER_BIN)

$(EVAL_WORKER_BIN): $(EVAL_WORKER_OBJS)
	@mkdir -p "$(dir $@)"
	$(CC) $(LDFLAGS) -o "$@" $(EVAL_WORKER_OBJS) -lm

# Run all unit-test suites currently implemented at this milestone.
test: test-challenge test-compiler test-runner test-evaluator test-storage test-editor test-verifier test-app test-main

test-challenge: $(TEST_CHALLENGE_BIN)
	"./$(TEST_CHALLENGE_BIN)"

$(TEST_CHALLENGE_BIN): $(TEST_CHALLENGE_OBJS)
	@mkdir -p "$(dir $@)"
	$(CC) $(LDFLAGS) -o "$@" $(TEST_CHALLENGE_OBJS)

test-compiler: $(TEST_COMPILER_BIN)
	"./$(TEST_COMPILER_BIN)"

$(TEST_COMPILER_BIN): $(TEST_COMPILER_OBJS)
	@mkdir -p "$(dir $@)"
	$(CC) $(LDFLAGS) -o "$@" $(TEST_COMPILER_OBJS)

test-runner: $(TEST_RUNNER_BIN)
	"./$(TEST_RUNNER_BIN)"

$(TEST_RUNNER_BIN): $(TEST_RUNNER_OBJS)
	@mkdir -p "$(dir $@)"
	$(CC) $(LDFLAGS) -o "$@" $(TEST_RUNNER_OBJS)

test-evaluator: $(TEST_EVALUATOR_BIN)
	"./$(TEST_EVALUATOR_BIN)"

$(TEST_EVALUATOR_BIN): $(TEST_EVALUATOR_OBJS)
	@mkdir -p "$(dir $@)"
	$(CC) $(LDFLAGS) -o "$@" $(TEST_EVALUATOR_OBJS) -lm

test-storage: $(TEST_STORAGE_BIN)
	"./$(TEST_STORAGE_BIN)"

$(TEST_STORAGE_BIN): $(TEST_STORAGE_OBJS)
	@mkdir -p "$(dir $@)"
	$(CC) $(LDFLAGS) -o "$@" $(TEST_STORAGE_OBJS) -lm

test-editor: $(TEST_EDITOR_BIN)
	"./$(TEST_EDITOR_BIN)"

test-editor-manual: $(TEST_EDITOR_BIN)
	"./$(TEST_EDITOR_BIN)" --manual-tty

$(TEST_EDITOR_BIN): $(TEST_EDITOR_OBJS)
	@mkdir -p "$(dir $@)"
	$(CC) $(LDFLAGS) -o "$@" $(TEST_EDITOR_OBJS)

test-verifier: $(VERIFY_BIN) $(TEST_VERIFIER_BIN)
	"./$(TEST_VERIFIER_BIN)" "$(CURDIR)/$(VERIFY_BIN)"

$(TEST_VERIFIER_BIN): $(TEST_VERIFIER_OBJS)
	@mkdir -p "$(dir $@)"
	$(CC) $(LDFLAGS) -o "$@" $(TEST_VERIFIER_OBJS)

test-app: $(TEST_APP_BIN)
	"./$(TEST_APP_BIN)"

$(TEST_APP_BIN): $(TEST_APP_OBJS)
	@mkdir -p "$(dir $@)"
	$(CC) $(LDFLAGS) -o "$@" $(TEST_APP_OBJS) -lm

test-main: $(APP_BIN) $(TEST_MAIN_BIN)
	"./$(TEST_MAIN_BIN)" "$(CURDIR)/$(APP_BIN)"

$(TEST_MAIN_BIN): $(TEST_MAIN_OBJS)
	@mkdir -p "$(dir $@)"
	$(CC) $(LDFLAGS) -o "$@" $(TEST_MAIN_OBJS)

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c
	@mkdir -p "$(dir $@)"
	$(CC) $(CPPFLAGS) $(CFLAGS) -c "$<" -o "$@"

$(OBJ_DIR)/unit/%.o: $(TEST_DIR)/unit/%.c
	@mkdir -p "$(dir $@)"
	$(CC) $(CPPFLAGS) $(CFLAGS) -c "$<" -o "$@"

$(OBJ_DIR)/mocks/%.o: $(TEST_DIR)/mocks/%.c
	@mkdir -p "$(dir $@)"
	$(CC) $(CPPFLAGS) $(CFLAGS) -c "$<" -o "$@"

headers-check:
	@mkdir -p "$(BUILD_DIR)"
	@printf '%s\n' \
		'#include "common.h"' \
		'#include "challenge.h"' \
		'#include "compiler.h"' \
		'#include "process_runner.h"' \
		'#include "evaluator.h"' \
		'#include "storage.h"' \
		'#include "editor.h"' \
		'#include "ui.h"' \
		'#include "app.h"' \
		'typedef int labcheck_headers_check_nonempty;' \
		> "$(BUILD_DIR)/_headers_check.c"
	$(CC) $(CPPFLAGS) $(CFLAGS) -c "$(BUILD_DIR)/_headers_check.c" -o "$(BUILD_DIR)/_headers_check.o"; \
		rc=$$?; rm -f "$(BUILD_DIR)/_headers_check.c" "$(BUILD_DIR)/_headers_check.o"; exit $$rc

clean:
	rm -f "$(OBJ_DIR)"/*.o "$(OBJ_DIR)/unit"/*.o "$(OBJ_DIR)/mocks"/*.o
	rm -f "$(APP_BIN)" "$(VERIFY_BIN)" "$(EVAL_WORKER_BIN)" "$(TEST_CHALLENGE_BIN)" \
		"$(TEST_COMPILER_BIN)" "$(TEST_RUNNER_BIN)" \
		"$(TEST_EVALUATOR_BIN)" "$(TEST_STORAGE_BIN)" "$(TEST_EDITOR_BIN)" \
		"$(TEST_VERIFIER_BIN)" "$(TEST_APP_BIN)" "$(TEST_MAIN_BIN)" \
		"$(BUILD_DIR)/_headers_check.c" "$(BUILD_DIR)/_headers_check.o"
	@if [ -d "$(OBJ_DIR)/mocks" ]; then rmdir "$(OBJ_DIR)/mocks" 2>/dev/null || true; fi
	@if [ -d "$(OBJ_DIR)/unit" ]; then rmdir "$(OBJ_DIR)/unit" 2>/dev/null || true; fi
	@if [ -d "$(OBJ_DIR)" ]; then rmdir "$(OBJ_DIR)" 2>/dev/null || true; fi
	@if [ -d "$(BUILD_DIR)" ]; then rmdir "$(BUILD_DIR)" 2>/dev/null || true; fi
