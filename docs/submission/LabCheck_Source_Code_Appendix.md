# LabCheck — Complete Verified C11 Source Code Appendix

**Institution:** Xavier Institute of Engineering (XIE), Mahim, Mumbai  
**Course:** C Programming for Problem Solving (`FE1VSEC1`) — FE Div `E`, Sem `I`, AY `2026–27`  
**Project:** LabCheck: Local C Programming Practice and Automated Evaluation System

This appendix contains the complete verbatim build manifest, header contracts (`include/*.h`), and C11 source files (`src/*.c`) frozen at milestone M7.

## File Inventory

| File | Line Count | Role |
|---|---:|---|
| `Makefile` | 193 | Build system, strict C11 flags, `headers-check`, `verify-challenges`, and 9 test suites |
| `include/app.h` | 26 | Top-level application config & entry interface |
| `include/challenge.h` | 112 | Challenge structs, bundle loader & validator API |
| `include/common.h` | 108 | Shared buffer bounds, limits, enums (`TestStatus`, `AttemptStatus`), `ResourceLimits` |
| `include/compiler.h` | 43 | GCC compilation request/result types & runner API |
| `include/editor.h` | 47 | POSIX Vim availability check & foreground launcher API |
| `include/evaluator.h` | 79 | Evaluation, comparators, roll-up & scoring API |
| `include/process_runner.h` | 64 | Isolated test execution request/result & runner API |
| `include/storage.h` | 110 | Persistence directory init, TSV append & progress aggregation API |
| `include/ui.h` | 66 | Opaque `UiContext` & ncurses screen flow API |
| `src/app.c` | 369 | Interactive TUI workflow state machine |
| `src/challenge.c` | 1386 | Traversal-safe bundle parser, validator & syllabus sorter |
| `src/compiler.c` | 680 | Process-group GCC runner with 5s timeout & bounded diagnostics |
| `src/editor.c` | 485 | Exclusive POSIX Vim launcher with signal/file-stat handling |
| `src/evaluator.c` | 1029 | `exact`/`norm_ws`/`float_tol` comparators, artifact check & scoring |
| `src/main.c` | 73 | Interactive CLI guards (non-root, TTY, Vim/GCC) & entry |
| `src/process_runner.c` | 947 | Child rlimits, `work/`/`capture/` isolation & monotonic polling |
| `src/storage.c` | 873 | Append-only `attempts.tsv` writer & resilient progress loader |
| `src/ui.c` | 1907 | Sole `<ncurses.h>` module: startup ASCII gate, RPG HUD & resize handler |
| `src/verify_main.c` | 339 | Headless non-ncurses verifier for all 21 reference bundles |

---

## `Makefile` (193 lines)

```makefile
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

CORE_OBJS   := $(patsubst $(SRC_DIR)/%.c,$(OBJ_DIR)/%.o,$(CORE_SRCS))
APP_OBJS    := $(patsubst $(SRC_DIR)/%.c,$(OBJ_DIR)/%.o,$(APP_SRCS))
VERIFY_OBJS := $(patsubst $(SRC_DIR)/%.c,$(OBJ_DIR)/%.o,$(VERIFY_SRCS))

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

APP_BIN    := $(BUILD_DIR)/labcheck
VERIFY_BIN := $(BUILD_DIR)/verify_challenges

HEADERS := $(wildcard $(INC_DIR)/*.h)

.PHONY: all test test-challenge test-compiler test-runner test-evaluator test-storage test-editor test-editor-manual test-verifier test-app test-main verify-challenges headers-check clean

all: $(APP_BIN)

$(APP_BIN): $(APP_OBJS)
	@mkdir -p "$(dir $@)"
	$(CC) $(LDFLAGS) -o "$@" $(APP_OBJS) $(LDLIBS) -lm

verify-challenges: $(VERIFY_BIN)

$(VERIFY_BIN): $(VERIFY_OBJS)
	@mkdir -p "$(dir $@)"
	$(CC) $(LDFLAGS) -o "$@" $(VERIFY_OBJS) -lm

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
	rm -f "$(APP_BIN)" "$(VERIFY_BIN)" "$(TEST_CHALLENGE_BIN)" \
		"$(TEST_COMPILER_BIN)" "$(TEST_RUNNER_BIN)" \
		"$(TEST_EVALUATOR_BIN)" "$(TEST_STORAGE_BIN)" "$(TEST_EDITOR_BIN)" \
		"$(TEST_VERIFIER_BIN)" "$(TEST_APP_BIN)" "$(TEST_MAIN_BIN)" \
		"$(BUILD_DIR)/_headers_check.c" "$(BUILD_DIR)/_headers_check.o"
	@if [ -d "$(OBJ_DIR)/mocks" ]; then rmdir "$(OBJ_DIR)/mocks" 2>/dev/null || true; fi
	@if [ -d "$(OBJ_DIR)/unit" ]; then rmdir "$(OBJ_DIR)/unit" 2>/dev/null || true; fi
	@if [ -d "$(OBJ_DIR)" ]; then rmdir "$(OBJ_DIR)" 2>/dev/null || true; fi
	@if [ -d "$(BUILD_DIR)" ]; then rmdir "$(BUILD_DIR)" 2>/dev/null || true; fi
```

## `include/app.h` (26 lines)

```c
#ifndef LABCHECK_APP_H
#define LABCHECK_APP_H

#include "common.h"

/* Top-level states managed by the LabCheck application controller. */
typedef enum {
    APP_STATE_CHALLENGE_LIST = 0,
    APP_STATE_CHALLENGE_DETAIL,
    APP_STATE_ATTEMPT_RESULT,
    APP_STATE_EXIT
} AppState;

/* Runtime directory configuration passed from main() to app_run(). */
typedef struct {
    const char *challenges_dir; /* Borrowed pointer: root challenge bank path (e.g. "data/challenges"). */
    const char *user_data_dir;  /* Borrowed pointer: persistent user data root (e.g. "user_data"). */
} AppConfig;

/*
 * Run the interactive LabCheck application loop using config.
 * Returns 0 on clean exit, non-zero on startup or fatal runtime failure.
 */
int app_run(const AppConfig *config);

#endif /* LABCHECK_APP_H */
```

## `include/challenge.h` (112 lines)

```c
#ifndef LABCHECK_CHALLENGE_H
#define LABCHECK_CHALLENGE_H

#include "common.h"

#include <stdbool.h>
#include <stddef.h>

/* Single deterministic test case entry inside a challenge bundle. */
typedef struct {
    int index;                                   /* 1-based ordinal (matches tests/NN.*). */
    char input_path[LABCHECK_PATH_MAX];          /* Resolved path to tests/NN.in. */
    char expected_stdout_path[LABCHECK_PATH_MAX];/* Resolved path to tests/NN.out. */
    char expected_files_dir[LABCHECK_PATH_MAX];  /* Resolved path to tests/NN.files (empty if stdout-only). */
} ChallengeTestCase;

/* Public sample pair shown in the challenge detail view. */
typedef struct {
    int index;                                   /* 1-based ordinal (matches samples/NN.*). */
    char input_path[LABCHECK_PATH_MAX];          /* Resolved path to samples/NN.in. */
    char expected_path[LABCHECK_PATH_MAX];       /* Resolved path to samples/NN.out. */
    char *input_text;                            /* Owned heap string (NULL if unloaded); freed by challenge_free(). */
    char *expected_text;                         /* Owned heap string (NULL if unloaded); freed by challenge_free(). */
} ChallengeSample;

/* Loaded metadata, text sections, samples, and test descriptors for one question. */
typedef struct {
    char id[LABCHECK_ID_MAX];                    /* Stable ID, e.g. "EXP01-Q01". */
    int experiment;                              /* Official experiment number (1..12). */
    char question[LABCHECK_QUESTION_MAX];        /* Official question label, e.g. "1.1". */
    char title[LABCHECK_TITLE_MAX];              /* Short display title. */
    int marks;                                   /* Positive maximum marks from meta.cfg. */

    ComparatorType comparator;
    double float_tolerance;                      /* Positive tolerance when comparator == COMP_FLOAT_TOL. */
    InputMode input_mode;
    OutputMode output_mode;
    SourceStatus source_status;
    ResourceLimits limits;

    char bundle_dir[LABCHECK_PATH_MAX];          /* Path to QNN bundle directory. */
    char rel_dir[LABCHECK_REL_PATH_MAX];         /* Relative directory, e.g. "experiment_01/Q01". */
    char reference_rel_path[LABCHECK_REL_PATH_MAX]; /* Relative path from meta.cfg (normally "reference.c"). */
    char reference_path[LABCHECK_PATH_MAX];      /* Resolved path to reference C source. */

    int file_check_count;                        /* 0..LABCHECK_MAX_FILE_CHECKS. */
    char file_checks[LABCHECK_MAX_FILE_CHECKS][LABCHECK_REL_PATH_MAX];

    int sample_count;                            /* 0..LABCHECK_MAX_SAMPLES. */
    ChallengeSample samples[LABCHECK_MAX_SAMPLES];

    int test_count;                              /* 1..LABCHECK_MAX_TESTS. */
    ChallengeTestCase tests[LABCHECK_MAX_TESTS];

    char *problem_text;                          /* Owned heap string from problem.txt; freed by challenge_free(). */
    char *source_note;                           /* Owned heap string from source_note.txt; freed by challenge_free(). */
} Challenge;

/* Collection of loaded challenges ordered numerically by experiment and question. */
typedef struct {
    Challenge *items;                            /* Owned heap array of count elements; freed by challenge_list_free(). */
    size_t count;
} ChallengeList;

/*
 * Check that rel_path is a safe relative subpath (non-empty, not starting with '/',
 * and containing no ".." path segments).
 */
bool challenge_is_safe_rel_path(const char *rel_path);

/*
 * Load one challenge bundle from bundle_dir (with relative path rel_dir).
 * Returns 0 on success, -1 on error (writing an optional message to err_buf).
 * On success, caller owns dynamic fields in *out_challenge and must call challenge_free().
 */
int challenge_load_bundle(const char *bundle_dir,
                          const char *rel_dir,
                          Challenge *out_challenge,
                          char *err_buf,
                          size_t err_buf_size);

/*
 * Enumerate and load all challenge bundles under challenges_root in numeric syllabus order.
 * Returns 0 on success, -1 on error.
 * On success, caller must call challenge_list_free(out_list).
 */
int challenge_load_all(const char *challenges_root,
                       ChallengeList *out_list,
                       char *err_buf,
                       size_t err_buf_size);

/*
 * Validate an already-loaded Challenge struct and verify required files exist on disk.
 * Returns 0 if valid, -1 otherwise.
 */
int challenge_validate_bundle(const Challenge *challenge,
                              char *err_buf,
                              size_t err_buf_size);

/*
 * Free heap-allocated fields inside challenge and reset pointers to NULL.
 * Safe to call on a zero-initialized or already-freed Challenge.
 */
void challenge_free(Challenge *challenge);

/*
 * Free all challenges in list and release list->items.
 * Safe to call on a zero-initialized or already-freed ChallengeList.
 */
void challenge_list_free(ChallengeList *list);

#endif /* LABCHECK_CHALLENGE_H */
```

## `include/common.h` (108 lines)

```c
#ifndef LABCHECK_COMMON_H
#define LABCHECK_COMMON_H

/*
 * Defensive feature-test guard. The Makefile CPPFLAGS definition
 * (-D_POSIX_C_SOURCE=200809L) is authoritative across all translation units.
 */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <stdbool.h>
#include <stddef.h>

/*
 * Bounded path and text limits.
 * Directory and relative-path bounds are sized so <base_dir>/<rel_path>
 * fits safely inside LABCHECK_PATH_MAX without truncation.
 */
#define LABCHECK_DIR_MAX            512
#define LABCHECK_REL_PATH_MAX       256
#define LABCHECK_PATH_MAX           1024

#define LABCHECK_ID_MAX             32
#define LABCHECK_QUESTION_MAX       16
#define LABCHECK_TITLE_MAX          128
#define LABCHECK_CFG_LINE_MAX       512
#define LABCHECK_TSV_LINE_MAX       2048
#define LABCHECK_TEST_DETAIL_MAX    512
#define LABCHECK_DIAG_MAX           8192
#define LABCHECK_TEXT_FILE_MAX      65536

/* Syllabus and bundle count limits. */
#define LABCHECK_MAX_EXPERIMENTS    12
#define LABCHECK_OFFICIAL_QUESTIONS 21
#define LABCHECK_MAX_CHALLENGES     32
#define LABCHECK_MAX_TESTS          32
#define LABCHECK_MAX_SAMPLES        8
#define LABCHECK_MAX_FILE_CHECKS    8

/* Default execution and resource bounds. */
#define LABCHECK_DEFAULT_TIMEOUT_MS         1000
#define LABCHECK_COMPILE_TIMEOUT_MS         5000
#define LABCHECK_DEFAULT_MEM_LIMIT_MB       256
#define LABCHECK_DEFAULT_OUTPUT_LIMIT_BYTES 65536
#define LABCHECK_DEFAULT_MAX_OPEN_FDS       64
#define LABCHECK_POLL_INTERVAL_NS           5000000L
#define LABCHECK_CLEANUP_MAX_DEPTH          16
#define LABCHECK_MAX_FD_CLOSE               1024

/* Minimum supported terminal dimensions. */
#define LABCHECK_MIN_TERM_COLS      80
#define LABCHECK_MIN_TERM_ROWS      24

/* Per-test evaluation status. */
typedef enum {
    TEST_PASS = 0,
    TEST_WRONG_ANSWER,
    TEST_RUNTIME_ERROR,
    TEST_TIME_LIMIT_EXCEEDED,
    TEST_OUTPUT_LIMIT_EXCEEDED,
    TEST_FILE_OUTPUT_MISMATCH,
    TEST_INFRA_ERROR
} TestStatus;

/* Attempt-level evaluation roll-up status. */
typedef enum {
    ATTEMPT_COMPILE_ERROR = 0,
    ATTEMPT_ACCEPTED,
    ATTEMPT_PARTIAL,
    ATTEMPT_FAILED,
    ATTEMPT_INFRA_ERROR
} AttemptStatus;

/* Supported stdout comparator modes from meta.cfg. */
typedef enum {
    COMP_EXACT = 0,
    COMP_NORM_WS,
    COMP_FLOAT_TOL
} ComparatorType;

/* Supported input modes from meta.cfg. */
typedef enum {
    INPUT_MODE_STDIN = 0
} InputMode;

/* Supported output verification modes from meta.cfg. */
typedef enum {
    OUTPUT_MODE_STDOUT = 0,
    OUTPUT_MODE_STDOUT_FILES
} OutputMode;

/* Reference solution provenance status from meta.cfg. */
typedef enum {
    SOURCE_PROFESSOR_SUPPLIED = 0,
    SOURCE_REPAIRED,
    SOURCE_GENERATED
} SourceStatus;

/* Resource limits applied to one student test execution. */
typedef struct {
    int timeout_ms;          /* Wall-clock timeout in ms (default 1000). */
    int memory_limit_mb;     /* Address-space limit in MiB (default 256). */
    int output_limit_bytes;  /* Max captured stdout/stderr or generated file bytes (default 65536). */
    int max_open_fds;        /* Open file descriptor limit (default 64). */
} ResourceLimits;

#endif /* LABCHECK_COMMON_H */
```

## `include/compiler.h` (43 lines)

```c
#ifndef LABCHECK_COMPILER_H
#define LABCHECK_COMPILER_H

#include "common.h"

#include <stdbool.h>
#include <stddef.h>

/* Parameters for compiling one C11 submission or reference solution with GCC. */
typedef struct {
    const char *source_path; /* Borrowed pointer: absolute path to .c source file. */
    const char *output_path; /* Borrowed pointer: absolute path for output binary. */
    const char *diag_dir;    /* Borrowed pointer: parent-owned directory for temporary diagnostic capture (optional, may be NULL). */
    int timeout_ms;          /* Wall-clock timeout in ms; <= 0 uses LABCHECK_COMPILE_TIMEOUT_MS. */
} CompileRequest;

/* Outcome and captured diagnostics from a GCC compile invocation. */
typedef struct {
    bool compiled_ok;           /* True iff GCC exited 0 and output binary exists. */
    bool timed_out;             /* True if GCC process group exceeded wall timeout. */
    bool infra_error;           /* True if fork/exec/capture setup failed. */
    int exit_code;              /* Normal exit code, or -1 if signaled/infra error. */
    int term_signal;            /* Terminating signal if signaled, else 0. */
    long elapsed_ms;            /* Wall-clock compile duration in ms. */
    char *diagnostics;          /* Owned heap string (NUL-terminated, may be NULL); freed by compiler_result_free(). */
    size_t diagnostics_len;     /* Byte length of diagnostics excluding NUL. */
    bool diagnostics_truncated; /* True if compiler output exceeded LABCHECK_DIAG_MAX. */
} CompileResult;

/* Return true if gcc is executable in PATH. */
bool compiler_check_available(void);

/*
 * Compile req->source_path to req->output_path using the LabCheck C11 student profile.
 * Returns 0 if compilation completed (inspect out_result->compiled_ok), or -1 on
 * invalid arguments or infrastructure error. Caller must call compiler_result_free().
 */
int compiler_compile(const CompileRequest *req, CompileResult *out_result);

/* Free owned diagnostics buffer inside result and reset fields. */
void compiler_result_free(CompileResult *result);

#endif /* LABCHECK_COMPILER_H */
```

## `include/editor.h` (47 lines)

```c
#ifndef LABCHECK_EDITOR_H
#define LABCHECK_EDITOR_H

#include "common.h"

#include <stdbool.h>
#include <stddef.h>

/* Outcome classification from launching Vim on a student source file. */
typedef enum {
    EDITOR_EXIT_NORMAL = 0,
    EDITOR_EXIT_SIGNALED,
    EDITOR_EXIT_EXEC_FAILED,
    EDITOR_EXIT_INFRA_ERROR
} EditorExitKind;

/* Structured result of a synchronous Vim editing session. */
typedef struct {
    EditorExitKind kind;
    int exit_code;                    /* Exit code when kind == EDITOR_EXIT_NORMAL, else -1. */
    int term_signal;                  /* Terminating signal when kind == EDITOR_EXIT_SIGNALED, else 0. */
    bool file_exists_after;           /* True if source file exists after Vim exits. */
    bool file_non_empty;              /* True if source file size > 0 bytes after Vim exits. */
    bool file_modified;               /* True if file size or mtime changed during editing. */
    char message[LABCHECK_TITLE_MAX]; /* Concise status or error description. */
} EditorResult;

/* Return true if vim is executable in PATH. */
bool editor_check_vim_available(void);

/*
 * Ensure abs_source_path exists as a regular file (creating an empty file if absent).
 * Returns 0 on success, -1 on error.
 */
int editor_ensure_source_file(const char *abs_source_path,
                              char *err_buf,
                              size_t err_buf_size);

/*
 * Launch Vim synchronously on abs_source_path in the terminal foreground process group.
 * Caller must suspend any TUI before calling and resume it after return.
 * Returns 0 once the child session completes (inspect out_result), or -1 on pre-fork error.
 */
int editor_open_vim(const char *abs_source_path,
                    EditorResult *out_result);

#endif /* LABCHECK_EDITOR_H */
```

## `include/evaluator.h` (79 lines)

```c
#ifndef LABCHECK_EVALUATOR_H
#define LABCHECK_EVALUATOR_H

#include "challenge.h"
#include "common.h"
#include "compiler.h"
#include "process_runner.h"

#include <stdbool.h>
#include <stddef.h>

/* Outcome of one test case within an evaluation attempt. */
typedef struct {
    int test_index;                         /* 1-based test ordinal. */
    TestStatus status;
    int exit_code;                          /* Child exit code if normal exit, else -1. */
    int term_signal;                        /* Terminating signal if signaled, else 0. */
    long elapsed_ms;                        /* Test wall-clock runtime in ms. */
    char detail[LABCHECK_TEST_DETAIL_MAX];  /* Concise diagnostic note for UI/verifier output. */
} TestResult;

/* Full compile + test roll-up result for one submission evaluation. */
typedef struct {
    char challenge_id[LABCHECK_ID_MAX];
    AttemptStatus status;
    int total_tests;
    int passed_tests;
    int max_marks;                          /* Copied from challenge->marks (never hardcoded). */
    double earned_marks;                    /* max_marks * passed_tests / total_tests (0.0 on compile/infra error). */
    bool has_warnings;                      /* True if compiler succeeded with non-empty diagnostics. */
    char *compile_diagnostics;              /* Owned heap string (NULL if none); freed by attempt_result_free(). */
    TestResult tests[LABCHECK_MAX_TESTS];
    char summary[LABCHECK_TITLE_MAX];       /* Concise one-line attempt summary. */
} AttemptResult;

/*
 * Compare expected vs actual stdout buffers using the configured comparator contract.
 * Returns true if equivalent, false otherwise. Writes an optional explanation to diff_buf.
 */
bool evaluator_compare_outputs(ComparatorType comparator,
                               double float_tolerance,
                               const char *expected,
                               size_t expected_len,
                               const char *actual,
                               size_t actual_len,
                               char *diff_buf,
                               size_t diff_buf_size);

/* Compute AttemptStatus from compile success, infra error flag, and test pass counts. */
AttemptStatus evaluator_rollup_status(bool compile_ok,
                                      bool infra_error,
                                      int passed_tests,
                                      int total_tests);

/* Compute proportional marks: (double)max_marks * passed_tests / total_tests. */
double evaluator_compute_marks(int max_marks, int passed_tests, int total_tests);

/*
 * Compile source_path to binary_path once, run all challenge tests using work_root_dir
 * as the temporary parent directory, compare outputs/declared files, and populate out_result.
 * Returns 0 on completed evaluation (inspect out_result->status), or -1 on invalid arguments
 * or unrecoverable infrastructure error. Caller must call attempt_result_free(out_result).
 */
int evaluator_evaluate_submission(const Challenge *challenge,
                                  const char *source_path,
                                  const char *binary_path,
                                  const char *work_root_dir,
                                  AttemptResult *out_result);

/* Free owned compile_diagnostics inside result and reset fields. */
void attempt_result_free(AttemptResult *result);

/* Return a stable display string for a TestStatus value. */
const char *evaluator_test_status_str(TestStatus status);

/* Return a stable display string for an AttemptStatus value. */
const char *evaluator_attempt_status_str(AttemptStatus status);

#endif /* LABCHECK_EVALUATOR_H */
```

## `include/process_runner.h` (64 lines)

```c
#ifndef LABCHECK_PROCESS_RUNNER_H
#define LABCHECK_PROCESS_RUNNER_H

#include "common.h"

#include <stdbool.h>
#include <stddef.h>

/* Captured generated file artifact read from the child's work/ directory before cleanup. */
typedef struct {
    char rel_path[LABCHECK_REL_PATH_MAX]; /* Requested relative path under work/. */
    bool exists;                          /* True if path existed in work/. */
    bool is_regular_file;                 /* True iff path was a regular file (not symlink or directory). */
    bool size_exceeded;                   /* True if file size exceeded output_limit_bytes. */
    size_t size_bytes;                    /* Actual byte size observed on disk. */
    char *data;                           /* Owned heap buffer (NULL if missing/non-regular/oversized); freed by process_run_result_free(). */
    size_t data_len;                      /* Captured byte count. */
} CapturedArtifact;

/* Execution specification for one deterministic student test run. */
typedef struct {
    const char *binary_path;     /* Borrowed pointer: absolute path to compiled binary. */
    const char *stdin_path;      /* Borrowed pointer: path to test .in file. */
    const char *temp_parent_dir; /* Borrowed pointer: base directory where unique temp root is created. */
    ResourceLimits limits;       /* Resource limits enforced on the child process. */
    const char *artifact_rel_paths[LABCHECK_MAX_FILE_CHECKS]; /* Borrowed relative paths to read from work/. */
    int artifact_count;          /* 0..LABCHECK_MAX_FILE_CHECKS. */
} ProcessRunRequest;

/* Outcome, captured stdout/stderr, and captured file artifacts from one test execution. */
typedef struct {
    bool infra_error;            /* True if setup, fork, exec, or cleanup failed. */
    bool timed_out;              /* True if child process group exceeded wall timeout. */
    bool output_limit_exceeded;  /* True if captured stream/file exceeded limit or child hit SIGXFSZ. */
    bool exited_normally;        /* True if child terminated via exit/_exit/return. */
    int exit_code;               /* Child exit status if exited_normally is true, else -1. */
    int term_signal;             /* Terminating signal if signaled, else 0. */
    long elapsed_ms;             /* Wall-clock duration in ms. */

    char *stdout_data;           /* Owned heap buffer (NUL-terminated; exact byte count in stdout_len). */
    size_t stdout_len;
    bool stdout_truncated;

    char *stderr_data;           /* Owned heap buffer (NUL-terminated; exact byte count in stderr_len). */
    size_t stderr_len;
    bool stderr_truncated;

    int artifact_count;          /* 0..LABCHECK_MAX_FILE_CHECKS. */
    CapturedArtifact artifacts[LABCHECK_MAX_FILE_CHECKS];
} ProcessRunResult;

/*
 * Execute req->binary_path in an isolated temporary root with capture/ and work/
 * subdirectories, capture stdout/stderr and requested artifacts, and recursively
 * clean up the temporary root before returning.
 * Returns 0 on completed execution (inspect out_result), or -1 on infra/argument error.
 * Caller must call process_run_result_free(out_result).
 */
int process_runner_run(const ProcessRunRequest *req, ProcessRunResult *out_result);

/* Free stdout_data, stderr_data, and artifact data buffers inside result. */
void process_run_result_free(ProcessRunResult *result);

#endif /* LABCHECK_PROCESS_RUNNER_H */
```

## `include/storage.h` (110 lines)

```c
#ifndef LABCHECK_STORAGE_H
#define LABCHECK_STORAGE_H

#include "challenge.h"
#include "common.h"

#include <stdbool.h>
#include <stddef.h>
#include <time.h>

/* Persistent attempt record written as one row in user_data/attempts.tsv. */
typedef struct {
    char challenge_id[LABCHECK_ID_MAX];
    int attempt_no;                               /* 1-based attempt ordinal for this challenge. */
    time_t timestamp;                             /* Unix epoch timestamp of attempt. */
    AttemptStatus status;                         /* ATTEMPT_COMPILE_ERROR, ATTEMPT_ACCEPTED, ATTEMPT_PARTIAL, ATTEMPT_FAILED. */
    int passed_tests;
    int total_tests;
    int max_marks;
    double earned_marks;
    char challenge_rel_dir[LABCHECK_REL_PATH_MAX];/* Relative challenge dir (e.g. "experiment_01/Q01"). */
    char source_rel_path[LABCHECK_REL_PATH_MAX];  /* Relative submission path (e.g. "submissions/EXP01-Q01.c"). */
} AttemptRecord;

/* Aggregated progress summary for one challenge across recorded attempts. */
typedef struct {
    char challenge_id[LABCHECK_ID_MAX];
    int attempt_count;
    bool ever_accepted;                           /* True iff at least one recorded attempt was ATTEMPT_ACCEPTED. */
    double best_marks;                            /* Highest earned_marks across attempts. */
    bool has_latest;
    AttemptStatus latest_status;
    double latest_marks;
    int latest_passed_tests;
    int latest_total_tests;
    time_t latest_timestamp;
} ChallengeProgress;

/* Progress summary across all known challenges plus corrupt-line warning count. */
typedef struct {
    ChallengeProgress items[LABCHECK_MAX_CHALLENGES];
    size_t count;
    int skipped_corrupt_lines;                    /* Number of malformed lines skipped while reading attempts.tsv. */
} ProgressSummary;

/*
 * Ensure user_data_dir, <user_data_dir>/submissions, and <user_data_dir>/build exist.
 * Returns 0 on success, -1 on error.
 */
int storage_init_dirs(const char *user_data_dir,
                      char *err_buf,
                      size_t err_buf_size);

/*
 * Construct persistent submission paths for challenge_id:
 *   out_abs_path -> "<user_data_dir>/submissions/<challenge_id>.c"
 *   out_rel_path -> "submissions/<challenge_id>.c" (optional, may be NULL)
 * Returns 0 on success, -1 if buffers are too small or inputs invalid.
 */
int storage_build_submission_path(const char *user_data_dir,
                                  const char *challenge_id,
                                  char *out_abs_path,
                                  size_t abs_path_size,
                                  char *out_rel_path,
                                  size_t rel_path_size);

/*
 * Construct compiled binary path "<user_data_dir>/build/<challenge_id>".
 * Returns 0 on success, -1 if buffer is too small or inputs invalid.
 */
int storage_build_binary_path(const char *user_data_dir,
                              const char *challenge_id,
                              char *out_abs_path,
                              size_t abs_path_size);

/*
 * Append one attempt record to attempts_tsv_path (creating the file if absent).
 * Infrastructure errors should not be logged as student attempts.
 * Returns 0 on success, -1 on I/O error.
 */
int storage_append_attempt(const char *attempts_tsv_path,
                           const AttemptRecord *record,
                           char *err_buf,
                           size_t err_buf_size);

/*
 * Load attempts_tsv_path and compute best/latest progress for challenges.
 * Missing attempts_tsv_path yields zeroed progress with 0 return.
 * Corrupt lines are skipped without crashing; skipped count is recorded in out_summary
 * and an optional warning is written to warn_buf.
 * Returns 0 on success (including missing file), -1 on fatal I/O/argument error.
 */
int storage_load_progress(const char *attempts_tsv_path,
                          const ChallengeList *challenges,
                          ProgressSummary *out_summary,
                          char *warn_buf,
                          size_t warn_buf_size);

/*
 * Look up challenge_id inside summary.
 * Returns a borrowed pointer into summary->items, or NULL if not present.
 */
const ChallengeProgress *storage_find_progress(const ProgressSummary *summary,
                                               const char *challenge_id);

/* Return the next 1-based attempt number for challenge_id (1 if no prior attempts). */
int storage_next_attempt_no(const ProgressSummary *summary,
                            const char *challenge_id);

#endif /* LABCHECK_STORAGE_H */
```

## `include/ui.h` (66 lines)

```c
#ifndef LABCHECK_UI_H
#define LABCHECK_UI_H

#include "challenge.h"
#include "common.h"
#include "evaluator.h"
#include "storage.h"

#include <stdbool.h>
#include <stddef.h>

/* Opaque UI context; terminal/curses handles remain private to src/ui.c. */
typedef struct UiContext UiContext;

/* High-level user navigation actions returned by UI screens to app.c. */
typedef enum {
    UI_ACTION_NONE = 0,
    UI_ACTION_SELECT_CHALLENGE,
    UI_ACTION_EDIT_VIM,
    UI_ACTION_RUN_EVALUATION,
    UI_ACTION_BACK,
    UI_ACTION_QUIT
} UiAction;

/* Initialize terminal UI context. Returns NULL on initialization failure. */
UiContext *ui_create(void);

/* Shut down terminal UI and free UiContext. Safe to pass NULL. */
void ui_destroy(UiContext *ui);

/* Suspend TUI mode before handing the controlling terminal to Vim. Returns 0 on success, -1 on error. */
int ui_suspend_for_child(UiContext *ui);

/* Restore TUI mode, refresh terminal dimensions, and force a full redraw. Returns 0 on success, -1 on error. */
int ui_resume_after_child(UiContext *ui);

/*
 * Display the experiment/question browser ordered by syllabus.
 * Updates *in_out_selected_index when the user moves or selects a challenge.
 */
UiAction ui_show_challenge_list(UiContext *ui,
                                const ChallengeList *challenges,
                                const ProgressSummary *progress,
                                size_t *in_out_selected_index);

/*
 * Display one challenge's problem statement, I/O contract, sample, marks,
 * progress summary, and action controls.
 */
UiAction ui_show_challenge_detail(UiContext *ui,
                                  const Challenge *challenge,
                                  const ChallengeProgress *progress,
                                  bool has_saved_source);

/* Display attempt roll-up, marks earned, per-test statuses, and compiler diagnostics. */
UiAction ui_show_attempt_result(UiContext *ui,
                                const Challenge *challenge,
                                const AttemptResult *result);

/* Display a modal notice or warning message and wait for user acknowledgement. */
void ui_show_message(UiContext *ui,
                     const char *title,
                     const char *message,
                     bool is_error);

#endif /* LABCHECK_UI_H */
```

## `src/app.c` (369 lines)

```c
#include "app.h"
#include "challenge.h"
#include "evaluator.h"
#include "editor.h"
#include "storage.h"
#include "ui.h"

#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static int join_two_paths(char *dst, size_t dst_size, const char *base, const char *leaf)
{
    size_t blen;
    size_t llen;
    bool has_slash;
    size_t need;

    if (dst == NULL || dst_size == 0 || base == NULL || leaf == NULL) {
        return -1;
    }
    blen = strlen(base);
    llen = strlen(leaf);
    has_slash = (blen > 0 && base[blen - 1U] == '/');
    need = blen + (has_slash ? 0U : 1U) + llen + 1U;
    if (need > dst_size) {
        return -1;
    }
    memcpy(dst, base, blen);
    if (!has_slash) {
        dst[blen++] = '/';
    }
    memcpy(dst + blen, leaf, llen + 1U);
    return 0;
}

static int resolve_abs_dir(const char *dir_arg, char *out_abs, size_t out_size)
{
    char cwd[LABCHECK_DIR_MAX];

    if (dir_arg == NULL || dir_arg[0] == '\0' || out_abs == NULL || out_size == 0) {
        return -1;
    }
    if (dir_arg[0] == '/') {
        size_t len = strlen(dir_arg);
        if (len >= out_size) {
            return -1;
        }
        memcpy(out_abs, dir_arg, len + 1U);
        return 0;
    }
    if (getcwd(cwd, sizeof(cwd)) == NULL || cwd[0] != '/') {
        return -1;
    }
    return join_two_paths(out_abs, out_size, cwd, dir_arg);
}

static bool is_nonempty_regular_file(const char *path)
{
    struct stat st;

    if (path == NULL || path[0] == '\0') {
        return false;
    }
    if (lstat(path, &st) != 0) {
        return false;
    }
    return S_ISREG(st.st_mode) && st.st_size > 0;
}

static void handle_edit_action(UiContext *ui,
                               const Challenge *ch,
                               const char *abs_user_data_dir)
{
    char abs_src_path[LABCHECK_PATH_MAX];
    char rel_src_path[LABCHECK_REL_PATH_MAX];
    char err_buf[LABCHECK_TEST_DETAIL_MAX];
    bool had_nonempty_before;
    EditorResult ed_res;
    int ed_rc;
    int res_rc;

    if (storage_build_submission_path(abs_user_data_dir, ch->id,
                                      abs_src_path, sizeof(abs_src_path),
                                      rel_src_path, sizeof(rel_src_path)) != 0) {
        ui_show_message(ui, "Path Error",
                        "Submission path exceeds maximum allowed length.", true);
        return;
    }

    if (editor_ensure_source_file(abs_src_path, err_buf, sizeof(err_buf)) != 0) {
        ui_show_message(ui, "Source File Error",
                        (err_buf[0] != '\0') ? err_buf : "Cannot prepare source file.",
                        true);
        return;
    }

    had_nonempty_before = is_nonempty_regular_file(abs_src_path);

    if (ui_suspend_for_child(ui) != 0) {
        ui_show_message(ui, "Terminal Error",
                        "Failed to suspend terminal UI before launching Vim.", true);
        return;
    }

    ed_rc = editor_open_vim(abs_src_path, &ed_res);
    res_rc = ui_resume_after_child(ui);
    if (res_rc != 0) {
        ui_show_message(ui, "Terminal Error",
                        "Failed to restore terminal UI after Vim exited.", true);
        return;
    }

    if (ed_rc != 0 || ed_res.kind == EDITOR_EXIT_EXEC_FAILED ||
        ed_res.kind == EDITOR_EXIT_INFRA_ERROR) {
        ui_show_message(ui, "Editor Error",
                        (ed_res.message[0] != '\0') ? ed_res.message : "Failed to run Vim.",
                        true);
        return;
    }

    if (ed_res.kind == EDITOR_EXIT_SIGNALED) {
        ui_show_message(ui, "Vim Terminated",
                        (ed_res.message[0] != '\0') ? ed_res.message : "Vim terminated by signal.",
                        true);
        return;
    }

    if (ed_res.exit_code != 0) {
        if (!ed_res.file_exists_after || !ed_res.file_non_empty) {
            ui_show_message(ui, "No Source Saved",
                            "Vim exited with a non-zero status and the source file is empty. "
                            "Save your code with :wq before running tests.",
                            false);
        } else {
            ui_show_message(ui, "Vim Exited Non-Zero",
                            "Vim returned a non-zero exit code; the saved source on disk remains intact.",
                            false);
        }
        return;
    }

    if (!ed_res.file_exists_after || !ed_res.file_non_empty) {
        ui_show_message(ui, "Empty Source File",
                        "No non-empty source was saved. Open Vim and save with :w or :wq before evaluating.",
                        false);
    } else if (!ed_res.file_modified && had_nonempty_before) {
        ui_show_message(ui, "Source Unchanged",
                        "No new edits were saved; your existing saved source file remains available.",
                        false);
    }
}

static bool handle_evaluate_action(UiContext *ui,
                                   const Challenge *ch,
                                   const ChallengeList *challenges,
                                   const char *abs_user_data_dir,
                                   const char *abs_work_root,
                                   const char *attempts_tsv_path,
                                   ProgressSummary *progress,
                                   AttemptResult *out_attempt)
{
    char abs_src_path[LABCHECK_PATH_MAX];
    char rel_src_path[LABCHECK_REL_PATH_MAX];
    char abs_bin_path[LABCHECK_PATH_MAX];
    char err_buf[LABCHECK_TEST_DETAIL_MAX];
    char warn_buf[LABCHECK_TEST_DETAIL_MAX];
    AttemptRecord rec;
    time_t now_ts;
    int eval_rc;

    if (storage_build_submission_path(abs_user_data_dir, ch->id,
                                      abs_src_path, sizeof(abs_src_path),
                                      rel_src_path, sizeof(rel_src_path)) != 0 ||
        storage_build_binary_path(abs_user_data_dir, ch->id,
                                  abs_bin_path, sizeof(abs_bin_path)) != 0) {
        ui_show_message(ui, "Path Error",
                        "Submission or binary path exceeds maximum allowed length.", true);
        return false;
    }

    if (!is_nonempty_regular_file(abs_src_path)) {
        ui_show_message(ui, "No Saved Source",
                        "Source file is missing or empty. Use Edit (Vim) and save with :wq first.",
                        false);
        return false;
    }

    attempt_result_free(out_attempt);
    eval_rc = evaluator_evaluate_submission(ch, abs_src_path, abs_bin_path,
                                            abs_work_root, out_attempt);

    if (eval_rc != 0 || out_attempt->status == ATTEMPT_INFRA_ERROR) {
        return true;
    }

    now_ts = time(NULL);
    if (now_ts == (time_t)-1) {
        ui_show_message(ui, "Clock Error",
                        "Failed to read current time; attempt was not persisted.", true);
        return true;
    }

    memset(&rec, 0, sizeof(rec));
    memcpy(rec.challenge_id, ch->id, strlen(ch->id) + 1U);
    rec.attempt_no = storage_next_attempt_no(progress, ch->id);
    rec.timestamp = now_ts;
    rec.status = out_attempt->status;
    rec.passed_tests = out_attempt->passed_tests;
    rec.total_tests = out_attempt->total_tests;
    rec.max_marks = out_attempt->max_marks;
    rec.earned_marks = out_attempt->earned_marks;
    memcpy(rec.challenge_rel_dir, ch->rel_dir, strlen(ch->rel_dir) + 1U);
    memcpy(rec.source_rel_path, rel_src_path, strlen(rel_src_path) + 1U);

    if (storage_append_attempt(attempts_tsv_path, &rec, err_buf, sizeof(err_buf)) != 0) {
        ui_show_message(ui, "Storage Error",
                        (err_buf[0] != '\0') ? err_buf : "Failed to save attempt to attempts.tsv.",
                        true);
        return true;
    }

    if (storage_load_progress(attempts_tsv_path, challenges, progress,
                              warn_buf, sizeof(warn_buf)) != 0) {
        ui_show_message(ui, "Storage Warning",
                        (warn_buf[0] != '\0') ? warn_buf : "Attempt saved, but progress reload failed.",
                        true);
    } else if (warn_buf[0] != '\0') {
        ui_show_message(ui, "History Warning", warn_buf, false);
    }

    return true;
}

int app_run(const AppConfig *config)
{
    UiContext *ui = NULL;
    ChallengeList challenges;
    ProgressSummary progress;
    AttemptResult last_attempt;
    char abs_user_data_dir[LABCHECK_DIR_MAX];
    char abs_work_root[LABCHECK_DIR_MAX + 16];
    char attempts_tsv_path[LABCHECK_PATH_MAX];
    char err_buf[LABCHECK_TEST_DETAIL_MAX];
    char warn_buf[LABCHECK_TEST_DETAIL_MAX];
    AppState state = APP_STATE_CHALLENGE_LIST;
    size_t selected_idx = 0;
    int exit_code = 0;

    memset(&challenges, 0, sizeof(challenges));
    memset(&progress, 0, sizeof(progress));
    memset(&last_attempt, 0, sizeof(last_attempt));
    memset(err_buf, 0, sizeof(err_buf));
    memset(warn_buf, 0, sizeof(warn_buf));

    if (config == NULL || config->challenges_dir == NULL || config->challenges_dir[0] == '\0' ||
        config->user_data_dir == NULL || config->user_data_dir[0] == '\0') {
        fprintf(stderr, "Error: invalid AppConfig.\n");
        return 1;
    }

    if (resolve_abs_dir(config->user_data_dir, abs_user_data_dir, sizeof(abs_user_data_dir)) != 0 ||
        join_two_paths(abs_work_root, sizeof(abs_work_root), abs_user_data_dir, "build") != 0 ||
        join_two_paths(attempts_tsv_path, sizeof(attempts_tsv_path), abs_user_data_dir, "attempts.tsv") != 0) {
        fprintf(stderr, "Error: user_data_dir path exceeds maximum supported bounds.\n");
        return 1;
    }

    if (storage_init_dirs(abs_user_data_dir, err_buf, sizeof(err_buf)) != 0) {
        fprintf(stderr, "Error: failed to initialize user data directories: %s\n",
                (err_buf[0] != '\0') ? err_buf : "storage init failed");
        return 1;
    }

    ui = ui_create();
    if (ui == NULL) {
        fprintf(stderr, "Error: failed to initialize terminal UI.\n");
        return 1;
    }

    if (challenge_load_all(config->challenges_dir, &challenges, err_buf, sizeof(err_buf)) != 0) {
        ui_show_message(ui, "Challenge Bank Error",
                        (err_buf[0] != '\0') ? err_buf : "Failed to load challenge bundles.",
                        true);
        exit_code = 1;
        goto cleanup;
    }

    if (challenges.count == 0) {
        ui_show_message(ui, "Empty Challenge Bank",
                        "No challenge bundles were found under the configured challenges directory.",
                        false);
        exit_code = 0;
        goto cleanup;
    }

    if (storage_load_progress(attempts_tsv_path, &challenges, &progress,
                              warn_buf, sizeof(warn_buf)) != 0) {
        ui_show_message(ui, "Storage Error",
                        (warn_buf[0] != '\0') ? warn_buf : "Failed to read attempt history.",
                        true);
        memset(&progress, 0, sizeof(progress));
    } else if (warn_buf[0] != '\0') {
        ui_show_message(ui, "History Warning", warn_buf, false);
    }

    while (state != APP_STATE_EXIT) {
        if (selected_idx >= challenges.count) {
            selected_idx = 0;
        }

        if (state == APP_STATE_CHALLENGE_LIST) {
            UiAction act = ui_show_challenge_list(ui, &challenges, &progress, &selected_idx);
            if (act == UI_ACTION_SELECT_CHALLENGE) {
                state = APP_STATE_CHALLENGE_DETAIL;
            } else if (act == UI_ACTION_QUIT || act == UI_ACTION_BACK) {
                state = APP_STATE_EXIT;
            }
        } else if (state == APP_STATE_CHALLENGE_DETAIL) {
            const Challenge *ch = &challenges.items[selected_idx];
            const ChallengeProgress *cp = storage_find_progress(&progress, ch->id);
            char abs_src_path[LABCHECK_PATH_MAX];
            bool has_saved = false;
            UiAction act;

            if (storage_build_submission_path(abs_user_data_dir, ch->id,
                                              abs_src_path, sizeof(abs_src_path),
                                              NULL, 0) == 0) {
                has_saved = is_nonempty_regular_file(abs_src_path);
            }

            act = ui_show_challenge_detail(ui, ch, cp, has_saved);
            if (act == UI_ACTION_BACK) {
                state = APP_STATE_CHALLENGE_LIST;
            } else if (act == UI_ACTION_QUIT) {
                state = APP_STATE_EXIT;
            } else if (act == UI_ACTION_EDIT_VIM) {
                handle_edit_action(ui, ch, abs_user_data_dir);
            } else if (act == UI_ACTION_RUN_EVALUATION) {
                if (handle_evaluate_action(ui, ch, &challenges,
                                           abs_user_data_dir, abs_work_root,
                                           attempts_tsv_path, &progress,
                                           &last_attempt)) {
                    state = APP_STATE_ATTEMPT_RESULT;
                }
            }
        } else if (state == APP_STATE_ATTEMPT_RESULT) {
            const Challenge *ch = &challenges.items[selected_idx];
            UiAction act = ui_show_attempt_result(ui, ch, &last_attempt);
            if (act == UI_ACTION_BACK) {
                state = APP_STATE_CHALLENGE_DETAIL;
            } else if (act == UI_ACTION_SELECT_CHALLENGE) {
                state = APP_STATE_CHALLENGE_LIST;
            } else if (act == UI_ACTION_QUIT) {
                state = APP_STATE_EXIT;
            }
        }
    }

cleanup:
    attempt_result_free(&last_attempt);
    challenge_list_free(&challenges);
    ui_destroy(ui);
    return exit_code;
}
```

## `src/challenge.c` (1386 lines)

```c
#include "challenge.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define MAX_UNKNOWN_KEYS 64

typedef struct {
    int exp_num;
    int q_num;
    char bundle_dir[LABCHECK_PATH_MAX];
    char rel_dir[LABCHECK_REL_PATH_MAX];
} DiscoveredBundle;

typedef struct {
    bool id;
    bool experiment;
    bool question;
    bool title;
    bool marks;
    bool comparator;
    bool float_tolerance;
    bool test_count;
    bool sample_count;
    bool timeout_ms;
    bool memory_limit_mb;
    bool output_limit_bytes;
    bool max_open_fds;
    bool reference_solution;
    bool input_mode;
    bool output_mode;
    bool file_check_count;
    bool source_status;
    bool file_checks[LABCHECK_MAX_FILE_CHECKS];
} SeenMetaKeys;

static void set_err(char *err_buf, size_t err_buf_size, const char *fmt, ...)
{
    va_list ap;

    if (err_buf == NULL || err_buf_size == 0) {
        return;
    }
    va_start(ap, fmt);
    (void)vsnprintf(err_buf, err_buf_size, fmt, ap);
    va_end(ap);
}

static int join_path(char *dst, size_t dst_size, const char *a, const char *b)
{
    size_t len_a;
    int written;

    if (dst == NULL || dst_size == 0 || a == NULL || b == NULL) {
        return -1;
    }
    len_a = strlen(a);
    if (len_a > 0 && a[len_a - 1] == '/') {
        written = snprintf(dst, dst_size, "%s%s", a, b);
    } else {
        written = snprintf(dst, dst_size, "%s/%s", a, b);
    }
    if (written < 0 || (size_t)written >= dst_size) {
        return -1;
    }
    return 0;
}

static char *trim_ascii(char *s)
{
    size_t len;

    if (s == NULL) {
        return NULL;
    }
    while (*s != '\0' && (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n')) {
        s++;
    }
    len = strlen(s);
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t' ||
                       s[len - 1] == '\r' || s[len - 1] == '\n')) {
        s[len - 1] = '\0';
        len--;
    }
    return s;
}

static int parse_two_digits(const char *s, int *out_val)
{
    if (s == NULL || !isdigit((unsigned char)s[0]) || !isdigit((unsigned char)s[1])) {
        return -1;
    }
    *out_val = (s[0] - '0') * 10 + (s[1] - '0');
    return 0;
}

static int parse_strict_int(const char *s, int min_val, int max_val, int *out_val)
{
    char *end = NULL;
    long val;

    if (s == NULL || s[0] == '\0' || isspace((unsigned char)s[0])) {
        return -1;
    }
    errno = 0;
    val = strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0') {
        return -1;
    }
    if (val < (long)min_val || val > (long)max_val) {
        return -1;
    }
    *out_val = (int)val;
    return 0;
}

static int parse_strict_positive_double(const char *s, double *out_val)
{
    char *end = NULL;
    const char *p = s;
    double val;

    if (s == NULL || s[0] == '\0' || isspace((unsigned char)s[0])) {
        return -1;
    }
    if (*p == '+' || *p == '-') {
        p++;
    }
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
        return -1;
    }
    errno = 0;
    val = strtod(s, &end);
    if (errno != 0 || end == s || *end != '\0') {
        return -1;
    }
    if (!isfinite(val) || val <= 0.0) {
        return -1;
    }
    *out_val = val;
    return 0;
}

static int parse_challenge_id(const char *id, int *out_exp, int *out_q)
{
    int exp_num = 0;
    int q_num = 0;

    if (id == NULL || strlen(id) != 9) {
        return -1;
    }
    if (strncmp(id, "EXP", 3) != 0 || id[5] != '-' || id[6] != 'Q') {
        return -1;
    }
    if (parse_two_digits(id + 3, &exp_num) != 0 ||
        parse_two_digits(id + 7, &q_num) != 0) {
        return -1;
    }
    if (exp_num < 1 || exp_num > LABCHECK_MAX_EXPERIMENTS || q_num < 1) {
        return -1;
    }
    *out_exp = exp_num;
    *out_q = q_num;
    return 0;
}

static int parse_experiment_dirname(const char *name, int *out_exp)
{
    int exp_num = 0;

    if (name == NULL || strlen(name) != 13) {
        return -1;
    }
    if (strncmp(name, "experiment_", 11) != 0) {
        return -1;
    }
    if (parse_two_digits(name + 11, &exp_num) != 0) {
        return -1;
    }
    if (exp_num < 1 || exp_num > LABCHECK_MAX_EXPERIMENTS) {
        return -1;
    }
    *out_exp = exp_num;
    return 0;
}

static int parse_question_dirname(const char *name, int *out_q)
{
    int q_num = 0;

    if (name == NULL || strlen(name) != 3 || name[0] != 'Q') {
        return -1;
    }
    if (parse_two_digits(name + 1, &q_num) != 0 || q_num < 1) {
        return -1;
    }
    *out_q = q_num;
    return 0;
}

static int extract_dir_ordinals(const char *path, int *out_exp, int *out_q)
{
    char buf[LABCHECK_PATH_MAX];
    size_t len;
    char *last_slash;
    char *prev_slash;
    int exp_num = 0;
    int q_num = 0;

    if (path == NULL || path[0] == '\0') {
        return -1;
    }
    len = strlen(path);
    if (len >= sizeof(buf)) {
        return -1;
    }
    memcpy(buf, path, len + 1);
    while (len > 1 && buf[len - 1] == '/') {
        buf[len - 1] = '\0';
        len--;
    }

    last_slash = strrchr(buf, '/');
    if (last_slash == NULL) {
        return -1;
    }
    if (parse_question_dirname(last_slash + 1, &q_num) != 0) {
        return -1;
    }
    *last_slash = '\0';
    prev_slash = strrchr(buf, '/');
    if (parse_experiment_dirname(prev_slash != NULL ? prev_slash + 1 : buf, &exp_num) != 0) {
        return -1;
    }
    *out_exp = exp_num;
    *out_q = q_num;
    return 0;
}

bool challenge_is_safe_rel_path(const char *rel_path)
{
    size_t len;
    size_t i = 0;
    size_t seg_start = 0;
    bool has_segment = false;

    if (rel_path == NULL || rel_path[0] == '\0') {
        return false;
    }
    len = strlen(rel_path);
    if (len >= LABCHECK_REL_PATH_MAX) {
        return false;
    }
    if (rel_path[0] == '/' || rel_path[len - 1] == '/') {
        return false;
    }

    while (i <= len) {
        unsigned char c = (unsigned char)rel_path[i];
        if (c != '\0' && (c < 0x20 || c == 0x7F)) {
            return false;
        }
        if (c == '/' || c == '\0') {
            size_t seg_len = i - seg_start;
            if (seg_len == 0) {
                return false;
            }
            if (seg_len == 1 && rel_path[seg_start] == '.') {
                return false;
            }
            if (seg_len == 2 && rel_path[seg_start] == '.' && rel_path[seg_start + 1] == '.') {
                return false;
            }
            has_segment = true;
            seg_start = i + 1;
        }
        i++;
    }
    return has_segment;
}

/*
 * Verify every component of rel_path inside base_dir using lstat() so symlinks
 * in intermediate directories or at the target are never followed.
 */
static int verify_bundle_subpath(const char *base_dir,
                                 const char *rel_path,
                                 bool expect_dir,
                                 char *out_full_path,
                                 size_t out_full_size,
                                 char *err_buf,
                                 size_t err_buf_size)
{
    struct stat st;
    char curr[LABCHECK_PATH_MAX];
    const char *p;
    size_t base_len;

    if (base_dir == NULL || !challenge_is_safe_rel_path(rel_path)) {
        set_err(err_buf, err_buf_size, "Invalid bundle subpath '%s'",
                rel_path != NULL ? rel_path : "(null)");
        return -1;
    }

    if (lstat(base_dir, &st) != 0) {
        set_err(err_buf, err_buf_size, "Cannot stat bundle directory '%s': %s",
                base_dir, strerror(errno));
        return -1;
    }
    if (S_ISLNK(st.st_mode) || !S_ISDIR(st.st_mode)) {
        set_err(err_buf, err_buf_size, "Bundle directory '%s' is not a real directory", base_dir);
        return -1;
    }

    base_len = strlen(base_dir);
    if (base_len >= sizeof(curr)) {
        set_err(err_buf, err_buf_size, "Bundle directory path too long");
        return -1;
    }
    memcpy(curr, base_dir, base_len + 1);
    while (base_len > 1 && curr[base_len - 1] == '/') {
        curr[base_len - 1] = '\0';
        base_len--;
    }

    p = rel_path;
    while (*p != '\0') {
        const char *slash = strchr(p, '/');
        size_t seg_len = (slash != NULL) ? (size_t)(slash - p) : strlen(p);
        bool is_last = (slash == NULL);
        char segment[LABCHECK_REL_PATH_MAX];
        char next_path[LABCHECK_PATH_MAX];

        if (seg_len >= sizeof(segment)) {
            set_err(err_buf, err_buf_size, "Path segment too long in '%s'", rel_path);
            return -1;
        }
        memcpy(segment, p, seg_len);
        segment[seg_len] = '\0';

        if (join_path(next_path, sizeof(next_path), curr, segment) != 0) {
            set_err(err_buf, err_buf_size, "Resolved path exceeds LABCHECK_PATH_MAX");
            return -1;
        }
        memcpy(curr, next_path, strlen(next_path) + 1);

        if (lstat(curr, &st) != 0) {
            set_err(err_buf, err_buf_size, "Missing bundle entry '%s': %s",
                    rel_path, strerror(errno));
            return -1;
        }
        if (S_ISLNK(st.st_mode)) {
            set_err(err_buf, err_buf_size, "Symlink rejected in bundle path '%s'", rel_path);
            return -1;
        }
        if (!is_last || expect_dir) {
            if (!S_ISDIR(st.st_mode)) {
                set_err(err_buf, err_buf_size, "Expected directory at '%s'", curr);
                return -1;
            }
        } else {
            if (!S_ISREG(st.st_mode)) {
                set_err(err_buf, err_buf_size, "Expected regular file at '%s'", curr);
                return -1;
            }
        }

        if (is_last) {
            break;
        }
        p = slash + 1;
    }

    if (out_full_path != NULL) {
        size_t len = strlen(curr);
        if (len >= out_full_size) {
            set_err(err_buf, err_buf_size, "Output path buffer too small");
            return -1;
        }
        memcpy(out_full_path, curr, len + 1);
    }
    return 0;
}

static int open_verified_regular_readonly(const char *path,
                                        struct stat *out_st,
                                        char *err_buf,
                                        size_t err_buf_size)
{
    struct stat lst;
    struct stat fst;
    int flags = O_RDONLY;
    int fd;

#ifdef O_NOFOLLOW
    flags |= O_NOFOLLOW;
#endif
    if (lstat(path, &lst) != 0 || S_ISLNK(lst.st_mode) || !S_ISREG(lst.st_mode)) {
        set_err(err_buf, err_buf_size, "Entry '%s' is missing, a symlink, or not a regular file", path);
        return -1;
    }
    fd = open(path, flags);
    if (fd < 0) {
        set_err(err_buf, err_buf_size, "Cannot open '%s': %s", path, strerror(errno));
        return -1;
    }
    if (fstat(fd, &fst) != 0 || !S_ISREG(fst.st_mode) ||
        fst.st_dev != lst.st_dev || fst.st_ino != lst.st_ino) {
        set_err(err_buf, err_buf_size, "Entry '%s' changed or is not a regular file", path);
        close(fd);
        return -1;
    }
    if (out_st != NULL) {
        *out_st = fst;
    }
    return fd;
}

static int read_bundle_text_file(const char *base_dir,
                                 const char *rel_path,
                                 char **out_text,
                                 char *err_buf,
                                 size_t err_buf_size)
{
    char full_path[LABCHECK_PATH_MAX];
    int fd;
    struct stat st;
    size_t expected_size;
    size_t total_read = 0;
    char *buf;

    *out_text = NULL;
    if (verify_bundle_subpath(base_dir, rel_path, false, full_path, sizeof(full_path),
                              err_buf, err_buf_size) != 0) {
        return -1;
    }

    fd = open_verified_regular_readonly(full_path, &st, err_buf, err_buf_size);
    if (fd < 0) {
        return -1;
    }
    if (st.st_size < 0 || (unsigned long long)st.st_size > (unsigned long long)LABCHECK_TEXT_FILE_MAX) {
        set_err(err_buf, err_buf_size, "File '%s' exceeds %d-byte limit",
                rel_path, LABCHECK_TEXT_FILE_MAX);
        close(fd);
        return -1;
    }

    expected_size = (size_t)st.st_size;
    buf = malloc(expected_size + 1);
    if (buf == NULL) {
        set_err(err_buf, err_buf_size, "Out of memory reading '%s'", rel_path);
        close(fd);
        return -1;
    }

    while (total_read < expected_size) {
        ssize_t n = read(fd, buf + total_read, expected_size - total_read);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            set_err(err_buf, err_buf_size, "Read error in '%s': %s", rel_path, strerror(errno));
            free(buf);
            close(fd);
            return -1;
        }
        if (n == 0) {
            break;
        }
        total_read += (size_t)n;
    }

    /* Check if file grew past expected_size while reading. */
    {
        char extra;
        ssize_t n = read(fd, &extra, 1);
        if (n > 0) {
            set_err(err_buf, err_buf_size, "File '%s' changed size concurrently", rel_path);
            free(buf);
            close(fd);
            return -1;
        }
    }

    buf[total_read] = '\0';
    close(fd);
    *out_text = buf;
    return 0;
}

static int apply_meta_key(Challenge *ch,
                          SeenMetaKeys *seen,
                          char unknown_keys[MAX_UNKNOWN_KEYS][LABCHECK_CFG_LINE_MAX],
                          int *unknown_count,
                          const char *bundle_dir,
                          const char *key,
                          const char *val,
                          char *err_buf,
                          size_t err_buf_size)
{
    if (strcmp(key, "id") == 0) {
        if (seen->id) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'id'");
            return -1;
        }
        if (val[0] == '\0' || strlen(val) >= sizeof(ch->id)) {
            set_err(err_buf, err_buf_size, "Invalid or empty 'id'");
            return -1;
        }
        memcpy(ch->id, val, strlen(val) + 1);
        seen->id = true;
        return 0;
    }
    if (strcmp(key, "experiment") == 0) {
        if (seen->experiment) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'experiment'");
            return -1;
        }
        if (parse_strict_int(val, 1, LABCHECK_MAX_EXPERIMENTS, &ch->experiment) != 0) {
            set_err(err_buf, err_buf_size, "Invalid 'experiment' value '%s'", val);
            return -1;
        }
        seen->experiment = true;
        return 0;
    }
    if (strcmp(key, "question") == 0) {
        if (seen->question) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'question'");
            return -1;
        }
        if (val[0] == '\0' || strlen(val) >= sizeof(ch->question)) {
            set_err(err_buf, err_buf_size, "Invalid or empty 'question'");
            return -1;
        }
        memcpy(ch->question, val, strlen(val) + 1);
        seen->question = true;
        return 0;
    }
    if (strcmp(key, "title") == 0) {
        if (seen->title) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'title'");
            return -1;
        }
        if (val[0] == '\0' || strlen(val) >= sizeof(ch->title)) {
            set_err(err_buf, err_buf_size, "Invalid or empty 'title'");
            return -1;
        }
        memcpy(ch->title, val, strlen(val) + 1);
        seen->title = true;
        return 0;
    }
    if (strcmp(key, "marks") == 0) {
        if (seen->marks) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'marks'");
            return -1;
        }
        if (parse_strict_int(val, 1, INT_MAX, &ch->marks) != 0) {
            set_err(err_buf, err_buf_size, "Invalid 'marks' value '%s'", val);
            return -1;
        }
        seen->marks = true;
        return 0;
    }
    if (strcmp(key, "comparator") == 0) {
        if (seen->comparator) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'comparator'");
            return -1;
        }
        if (strcmp(val, "exact") == 0) {
            ch->comparator = COMP_EXACT;
        } else if (strcmp(val, "norm_ws") == 0) {
            ch->comparator = COMP_NORM_WS;
        } else if (strcmp(val, "float_tol") == 0) {
            ch->comparator = COMP_FLOAT_TOL;
        } else {
            set_err(err_buf, err_buf_size, "Unknown 'comparator' value '%s'", val);
            return -1;
        }
        seen->comparator = true;
        return 0;
    }
    if (strcmp(key, "float_tolerance") == 0) {
        if (seen->float_tolerance) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'float_tolerance'");
            return -1;
        }
        if (parse_strict_positive_double(val, &ch->float_tolerance) != 0) {
            set_err(err_buf, err_buf_size, "Invalid 'float_tolerance' value '%s'", val);
            return -1;
        }
        seen->float_tolerance = true;
        return 0;
    }
    if (strcmp(key, "test_count") == 0) {
        if (seen->test_count) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'test_count'");
            return -1;
        }
        if (parse_strict_int(val, 1, LABCHECK_MAX_TESTS, &ch->test_count) != 0) {
            set_err(err_buf, err_buf_size, "Invalid 'test_count' value '%s'", val);
            return -1;
        }
        seen->test_count = true;
        return 0;
    }
    if (strcmp(key, "sample_count") == 0) {
        if (seen->sample_count) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'sample_count'");
            return -1;
        }
        if (parse_strict_int(val, 0, LABCHECK_MAX_SAMPLES, &ch->sample_count) != 0) {
            set_err(err_buf, err_buf_size, "Invalid 'sample_count' value '%s'", val);
            return -1;
        }
        seen->sample_count = true;
        return 0;
    }
    if (strcmp(key, "timeout_ms") == 0) {
        if (seen->timeout_ms) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'timeout_ms'");
            return -1;
        }
        if (parse_strict_int(val, 1, INT_MAX, &ch->limits.timeout_ms) != 0) {
            set_err(err_buf, err_buf_size, "Invalid 'timeout_ms' value '%s'", val);
            return -1;
        }
        seen->timeout_ms = true;
        return 0;
    }
    if (strcmp(key, "memory_limit_mb") == 0) {
        if (seen->memory_limit_mb) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'memory_limit_mb'");
            return -1;
        }
        if (parse_strict_int(val, 1, INT_MAX, &ch->limits.memory_limit_mb) != 0) {
            set_err(err_buf, err_buf_size, "Invalid 'memory_limit_mb' value '%s'", val);
            return -1;
        }
        seen->memory_limit_mb = true;
        return 0;
    }
    if (strcmp(key, "output_limit_bytes") == 0) {
        if (seen->output_limit_bytes) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'output_limit_bytes'");
            return -1;
        }
        if (parse_strict_int(val, 1, INT_MAX, &ch->limits.output_limit_bytes) != 0) {
            set_err(err_buf, err_buf_size, "Invalid 'output_limit_bytes' value '%s'", val);
            return -1;
        }
        seen->output_limit_bytes = true;
        return 0;
    }
    if (strcmp(key, "max_open_fds") == 0) {
        if (seen->max_open_fds) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'max_open_fds'");
            return -1;
        }
        if (parse_strict_int(val, 1, INT_MAX, &ch->limits.max_open_fds) != 0) {
            set_err(err_buf, err_buf_size, "Invalid 'max_open_fds' value '%s'", val);
            return -1;
        }
        seen->max_open_fds = true;
        return 0;
    }
    if (strcmp(key, "reference_solution") == 0) {
        if (seen->reference_solution) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'reference_solution'");
            return -1;
        }
        if (!challenge_is_safe_rel_path(val)) {
            set_err(err_buf, err_buf_size, "Unsafe 'reference_solution' path '%s'", val);
            return -1;
        }
        memcpy(ch->reference_rel_path, val, strlen(val) + 1);
        seen->reference_solution = true;
        return 0;
    }
    if (strcmp(key, "input_mode") == 0) {
        if (seen->input_mode) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'input_mode'");
            return -1;
        }
        if (strcmp(val, "stdin") == 0) {
            ch->input_mode = INPUT_MODE_STDIN;
        } else {
            set_err(err_buf, err_buf_size, "Unsupported 'input_mode' value '%s'", val);
            return -1;
        }
        seen->input_mode = true;
        return 0;
    }
    if (strcmp(key, "output_mode") == 0) {
        if (seen->output_mode) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'output_mode'");
            return -1;
        }
        if (strcmp(val, "stdout") == 0) {
            ch->output_mode = OUTPUT_MODE_STDOUT;
        } else if (strcmp(val, "stdout_files") == 0) {
            ch->output_mode = OUTPUT_MODE_STDOUT_FILES;
        } else {
            set_err(err_buf, err_buf_size, "Unknown 'output_mode' value '%s'", val);
            return -1;
        }
        seen->output_mode = true;
        return 0;
    }
    if (strcmp(key, "file_check_count") == 0) {
        if (seen->file_check_count) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'file_check_count'");
            return -1;
        }
        if (parse_strict_int(val, 0, LABCHECK_MAX_FILE_CHECKS, &ch->file_check_count) != 0) {
            set_err(err_buf, err_buf_size, "Invalid 'file_check_count' value '%s'", val);
            return -1;
        }
        seen->file_check_count = true;
        return 0;
    }
    if (strcmp(key, "source_status") == 0) {
        if (seen->source_status) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'source_status'");
            return -1;
        }
        if (strcmp(val, "professor_supplied") == 0) {
            ch->source_status = SOURCE_PROFESSOR_SUPPLIED;
        } else if (strcmp(val, "repaired") == 0) {
            ch->source_status = SOURCE_REPAIRED;
        } else if (strcmp(val, "generated") == 0) {
            ch->source_status = SOURCE_GENERATED;
        } else {
            set_err(err_buf, err_buf_size, "Unknown 'source_status' value '%s'", val);
            return -1;
        }
        seen->source_status = true;
        return 0;
    }
    if (strncmp(key, "file_check_", 11) == 0) {
        int idx = 0;

        if (strlen(key) != 13 || parse_two_digits(key + 11, &idx) != 0 ||
            idx < 1 || idx > LABCHECK_MAX_FILE_CHECKS) {
            set_err(err_buf, err_buf_size, "Invalid file check key '%s'", key);
            return -1;
        }
        if (seen->file_checks[idx - 1]) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key '%s'", key);
            return -1;
        }
        if (!challenge_is_safe_rel_path(val)) {
            set_err(err_buf, err_buf_size, "Unsafe path in '%s': '%s'", key, val);
            return -1;
        }
        memcpy(ch->file_checks[idx - 1], val, strlen(val) + 1);
        seen->file_checks[idx - 1] = true;
        return 0;
    }

    /* Unknown key: reject duplicates, emit non-fatal stderr warning otherwise. */
    for (int i = 0; i < *unknown_count; i++) {
        if (strcmp(unknown_keys[i], key) == 0) {
            set_err(err_buf, err_buf_size, "Duplicate unknown meta.cfg key '%s'", key);
            return -1;
        }
    }
    if (*unknown_count < MAX_UNKNOWN_KEYS) {
        size_t klen = strlen(key);
        memcpy(unknown_keys[*unknown_count], key, klen + 1);
        (*unknown_count)++;
    }
    fprintf(stderr, "LabCheck warning: ignoring unknown meta.cfg key '%s' in %s\n",
            key, bundle_dir);
    return 0;
}

static int parse_meta_cfg(const char *bundle_dir,
                          Challenge *ch,
                          SeenMetaKeys *seen,
                          char *err_buf,
                          size_t err_buf_size)
{
    char meta_path[LABCHECK_PATH_MAX];
    int fd;
    FILE *fp;
    char line[LABCHECK_CFG_LINE_MAX];
    char unknown_keys[MAX_UNKNOWN_KEYS][LABCHECK_CFG_LINE_MAX];
    int unknown_count = 0;
    int line_no = 0;

    if (verify_bundle_subpath(bundle_dir, "meta.cfg", false, meta_path, sizeof(meta_path),
                              err_buf, err_buf_size) != 0) {
        return -1;
    }

    fd = open_verified_regular_readonly(meta_path, NULL, err_buf, err_buf_size);
    if (fd < 0) {
        return -1;
    }
    fp = fdopen(fd, "r");
    if (fp == NULL) {
        set_err(err_buf, err_buf_size, "fdopen failed for meta.cfg: %s", strerror(errno));
        close(fd);
        return -1;
    }

    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        char *trimmed;
        char *eq;
        char *key;
        char *val;

        line_no++;
        if (strchr(line, '\n') == NULL) {
            int next_ch = fgetc(fp);
            if (next_ch != EOF) {
                while (next_ch != '\n' && next_ch != EOF) {
                    next_ch = fgetc(fp);
                }
                set_err(err_buf, err_buf_size,
                        "meta.cfg line %d exceeds maximum length (%d)",
                        line_no, LABCHECK_CFG_LINE_MAX - 1);
                fclose(fp);
                return -1;
            }
            if (ferror(fp)) {
                set_err(err_buf, err_buf_size, "Read error in meta.cfg");
                fclose(fp);
                return -1;
            }
        }

        trimmed = trim_ascii(line);
        if (trimmed[0] == '\0' || trimmed[0] == '#') {
            continue;
        }

        eq = strchr(trimmed, '=');
        if (eq == NULL) {
            set_err(err_buf, err_buf_size, "Malformed meta.cfg line %d (missing '=')", line_no);
            fclose(fp);
            return -1;
        }

        *eq = '\0';
        key = trim_ascii(trimmed);
        val = trim_ascii(eq + 1);
        if (key[0] == '\0') {
            set_err(err_buf, err_buf_size, "Empty key on meta.cfg line %d", line_no);
            fclose(fp);
            return -1;
        }

        if (apply_meta_key(ch, seen, unknown_keys, &unknown_count,
                           bundle_dir, key, val, err_buf, err_buf_size) != 0) {
            fclose(fp);
            return -1;
        }
    }

    if (ferror(fp)) {
        set_err(err_buf, err_buf_size, "I/O error while reading meta.cfg");
        fclose(fp);
        return -1;
    }
    fclose(fp);

    if (!seen->id || !seen->experiment || !seen->question || !seen->title ||
        !seen->marks || !seen->comparator || !seen->test_count || !seen->sample_count ||
        !seen->timeout_ms || !seen->memory_limit_mb || !seen->output_limit_bytes ||
        !seen->max_open_fds || !seen->reference_solution || !seen->input_mode ||
        !seen->output_mode || !seen->file_check_count || !seen->source_status) {
        set_err(err_buf, err_buf_size, "Missing required key(s) in meta.cfg");
        return -1;
    }

    if (ch->comparator == COMP_FLOAT_TOL && !seen->float_tolerance) {
        set_err(err_buf, err_buf_size, "comparator=float_tol requires 'float_tolerance'");
        return -1;
    }

    if (ch->output_mode == OUTPUT_MODE_STDOUT) {
        if (ch->file_check_count != 0) {
            set_err(err_buf, err_buf_size, "output_mode=stdout requires file_check_count=0");
            return -1;
        }
        for (int i = 0; i < LABCHECK_MAX_FILE_CHECKS; i++) {
            if (seen->file_checks[i]) {
                set_err(err_buf, err_buf_size,
                        "file_check_%02d is not allowed when output_mode=stdout", i + 1);
                return -1;
            }
        }
    } else {
        if (ch->file_check_count < 1) {
            set_err(err_buf, err_buf_size,
                    "output_mode=stdout_files requires file_check_count >= 1");
            return -1;
        }
        for (int i = 0; i < LABCHECK_MAX_FILE_CHECKS; i++) {
            bool expected = (i < ch->file_check_count);
            if (expected && !seen->file_checks[i]) {
                set_err(err_buf, err_buf_size, "Missing file_check_%02d in meta.cfg", i + 1);
                return -1;
            }
            if (!expected && seen->file_checks[i]) {
                set_err(err_buf, err_buf_size,
                        "Unexpected file_check_%02d beyond file_check_count=%d",
                        i + 1, ch->file_check_count);
                return -1;
            }
        }
    }

    return 0;
}

static int compare_discovered_bundles(const void *a, const void *b)
{
    const DiscoveredBundle *da = (const DiscoveredBundle *)a;
    const DiscoveredBundle *db = (const DiscoveredBundle *)b;

    if (da->exp_num != db->exp_num) {
        return (da->exp_num < db->exp_num) ? -1 : 1;
    }
    if (da->q_num != db->q_num) {
        return (da->q_num < db->q_num) ? -1 : 1;
    }
    return strcmp(da->rel_dir, db->rel_dir);
}

int challenge_load_bundle(const char *bundle_dir,
                          const char *rel_dir,
                          Challenge *out_challenge,
                          char *err_buf,
                          size_t err_buf_size)
{
    SeenMetaKeys seen;
    size_t bdir_len;

    if (bundle_dir == NULL || bundle_dir[0] == '\0' || out_challenge == NULL) {
        set_err(err_buf, err_buf_size, "Invalid arguments to challenge_load_bundle");
        return -1;
    }

    memset(out_challenge, 0, sizeof(*out_challenge));
    memset(&seen, 0, sizeof(seen));

    bdir_len = strlen(bundle_dir);
    if (bdir_len >= sizeof(out_challenge->bundle_dir)) {
        set_err(err_buf, err_buf_size, "bundle_dir exceeds LABCHECK_PATH_MAX");
        return -1;
    }
    memcpy(out_challenge->bundle_dir, bundle_dir, bdir_len + 1);

    if (rel_dir != NULL && rel_dir[0] != '\0') {
        size_t rlen = strlen(rel_dir);
        if (rlen >= sizeof(out_challenge->rel_dir)) {
            set_err(err_buf, err_buf_size, "rel_dir exceeds LABCHECK_REL_PATH_MAX");
            return -1;
        }
        memcpy(out_challenge->rel_dir, rel_dir, rlen + 1);
    }

    if (parse_meta_cfg(bundle_dir, out_challenge, &seen, err_buf, err_buf_size) != 0) {
        challenge_free(out_challenge);
        return -1;
    }

    if (read_bundle_text_file(bundle_dir, "problem.txt", &out_challenge->problem_text,
                              err_buf, err_buf_size) != 0) {
        challenge_free(out_challenge);
        return -1;
    }

    if (read_bundle_text_file(bundle_dir, "source_note.txt", &out_challenge->source_note,
                              err_buf, err_buf_size) != 0) {
        challenge_free(out_challenge);
        return -1;
    }

    if (join_path(out_challenge->reference_path, sizeof(out_challenge->reference_path),
                  out_challenge->bundle_dir, out_challenge->reference_rel_path) != 0) {
        set_err(err_buf, err_buf_size, "Resolved reference_path too long");
        challenge_free(out_challenge);
        return -1;
    }

    for (int i = 0; i < out_challenge->sample_count; i++) {
        char rel_in[LABCHECK_REL_PATH_MAX];
        char rel_out[LABCHECK_REL_PATH_MAX];
        ChallengeSample *s = &out_challenge->samples[i];

        s->index = i + 1;
        snprintf(rel_in, sizeof(rel_in), "samples/%02d.in", i + 1);
        snprintf(rel_out, sizeof(rel_out), "samples/%02d.out", i + 1);

        if (join_path(s->input_path, sizeof(s->input_path), out_challenge->bundle_dir, rel_in) != 0 ||
            join_path(s->expected_path, sizeof(s->expected_path), out_challenge->bundle_dir, rel_out) != 0) {
            set_err(err_buf, err_buf_size, "Sample path exceeds LABCHECK_PATH_MAX");
            challenge_free(out_challenge);
            return -1;
        }
        if (read_bundle_text_file(bundle_dir, rel_in, &s->input_text, err_buf, err_buf_size) != 0 ||
            read_bundle_text_file(bundle_dir, rel_out, &s->expected_text, err_buf, err_buf_size) != 0) {
            challenge_free(out_challenge);
            return -1;
        }
    }

    for (int i = 0; i < out_challenge->test_count; i++) {
        char rel_in[LABCHECK_REL_PATH_MAX];
        char rel_out[LABCHECK_REL_PATH_MAX];
        ChallengeTestCase *tc = &out_challenge->tests[i];

        tc->index = i + 1;
        snprintf(rel_in, sizeof(rel_in), "tests/%02d.in", i + 1);
        snprintf(rel_out, sizeof(rel_out), "tests/%02d.out", i + 1);

        if (join_path(tc->input_path, sizeof(tc->input_path), out_challenge->bundle_dir, rel_in) != 0 ||
            join_path(tc->expected_stdout_path, sizeof(tc->expected_stdout_path),
                      out_challenge->bundle_dir, rel_out) != 0) {
            set_err(err_buf, err_buf_size, "Test path exceeds LABCHECK_PATH_MAX");
            challenge_free(out_challenge);
            return -1;
        }

        if (out_challenge->output_mode == OUTPUT_MODE_STDOUT_FILES) {
            char rel_files[LABCHECK_REL_PATH_MAX];
            snprintf(rel_files, sizeof(rel_files), "tests/%02d.files", i + 1);
            if (join_path(tc->expected_files_dir, sizeof(tc->expected_files_dir),
                          out_challenge->bundle_dir, rel_files) != 0) {
                set_err(err_buf, err_buf_size, "Test files dir path exceeds LABCHECK_PATH_MAX");
                challenge_free(out_challenge);
                return -1;
            }
        }
    }

    if (challenge_validate_bundle(out_challenge, err_buf, err_buf_size) != 0) {
        challenge_free(out_challenge);
        return -1;
    }

    return 0;
}

int challenge_validate_bundle(const Challenge *challenge,
                              char *err_buf,
                              size_t err_buf_size)
{
    int id_exp = 0;
    int id_q = 0;
    int dir_exp = 0;
    int dir_q = 0;

    if (challenge == NULL) {
        set_err(err_buf, err_buf_size, "Challenge pointer is NULL");
        return -1;
    }
    if (challenge->experiment < 1 || challenge->experiment > LABCHECK_MAX_EXPERIMENTS) {
        set_err(err_buf, err_buf_size, "Invalid experiment number %d", challenge->experiment);
        return -1;
    }
    if (challenge->marks <= 0) {
        set_err(err_buf, err_buf_size, "Marks must be positive");
        return -1;
    }
    if (challenge->question[0] == '\0' || challenge->title[0] == '\0') {
        set_err(err_buf, err_buf_size, "Question and title must be non-empty");
        return -1;
    }
    if (parse_challenge_id(challenge->id, &id_exp, &id_q) != 0) {
        set_err(err_buf, err_buf_size, "Invalid challenge id format '%s'", challenge->id);
        return -1;
    }
    if (id_exp != challenge->experiment) {
        set_err(err_buf, err_buf_size, "Challenge id '%s' disagrees with experiment=%d",
                challenge->id, challenge->experiment);
        return -1;
    }
    if (extract_dir_ordinals(challenge->rel_dir, &dir_exp, &dir_q) == 0 ||
        extract_dir_ordinals(challenge->bundle_dir, &dir_exp, &dir_q) == 0) {
        if (dir_exp != challenge->experiment || dir_q != id_q) {
            set_err(err_buf, err_buf_size,
                    "Challenge id '%s' disagrees with directory experiment_%02d/Q%02d",
                    challenge->id, dir_exp, dir_q);
            return -1;
        }
    }

    if (challenge->comparator < COMP_EXACT || challenge->comparator > COMP_FLOAT_TOL) {
        set_err(err_buf, err_buf_size, "Invalid comparator enum");
        return -1;
    }
    if (challenge->comparator == COMP_FLOAT_TOL &&
        (!isfinite(challenge->float_tolerance) || challenge->float_tolerance <= 0.0)) {
        set_err(err_buf, err_buf_size, "float_tol requires finite positive float_tolerance");
        return -1;
    }
    if (challenge->input_mode != INPUT_MODE_STDIN) {
        set_err(err_buf, err_buf_size, "Unsupported input_mode");
        return -1;
    }
    if (challenge->output_mode != OUTPUT_MODE_STDOUT &&
        challenge->output_mode != OUTPUT_MODE_STDOUT_FILES) {
        set_err(err_buf, err_buf_size, "Invalid output_mode");
        return -1;
    }
    if (challenge->source_status < SOURCE_PROFESSOR_SUPPLIED ||
        challenge->source_status > SOURCE_GENERATED) {
        set_err(err_buf, err_buf_size, "Invalid source_status");
        return -1;
    }
    if (challenge->limits.timeout_ms <= 0 || challenge->limits.memory_limit_mb <= 0 ||
        challenge->limits.output_limit_bytes <= 0 || challenge->limits.max_open_fds <= 0) {
        set_err(err_buf, err_buf_size, "Resource limits must all be positive");
        return -1;
    }
    if (challenge->test_count < 1 || challenge->test_count > LABCHECK_MAX_TESTS) {
        set_err(err_buf, err_buf_size, "Invalid test_count %d", challenge->test_count);
        return -1;
    }
    if (challenge->sample_count < 0 || challenge->sample_count > LABCHECK_MAX_SAMPLES) {
        set_err(err_buf, err_buf_size, "Invalid sample_count %d", challenge->sample_count);
        return -1;
    }
    if (challenge->output_mode == OUTPUT_MODE_STDOUT && challenge->file_check_count != 0) {
        set_err(err_buf, err_buf_size, "stdout mode requires file_check_count == 0");
        return -1;
    }
    if (challenge->output_mode == OUTPUT_MODE_STDOUT_FILES &&
        (challenge->file_check_count < 1 || challenge->file_check_count > LABCHECK_MAX_FILE_CHECKS)) {
        set_err(err_buf, err_buf_size, "Invalid file_check_count %d for stdout_files",
                challenge->file_check_count);
        return -1;
    }

    if (verify_bundle_subpath(challenge->bundle_dir, "meta.cfg", false, NULL, 0,
                              err_buf, err_buf_size) != 0 ||
        verify_bundle_subpath(challenge->bundle_dir, "problem.txt", false, NULL, 0,
                              err_buf, err_buf_size) != 0 ||
        verify_bundle_subpath(challenge->bundle_dir, "source_note.txt", false, NULL, 0,
                              err_buf, err_buf_size) != 0 ||
        verify_bundle_subpath(challenge->bundle_dir, challenge->reference_rel_path, false,
                              NULL, 0, err_buf, err_buf_size) != 0) {
        return -1;
    }

    if (challenge->sample_count > 0) {
        if (verify_bundle_subpath(challenge->bundle_dir, "samples", true, NULL, 0,
                                  err_buf, err_buf_size) != 0) {
            return -1;
        }
        for (int i = 0; i < challenge->sample_count; i++) {
            char rel_in[LABCHECK_REL_PATH_MAX];
            char rel_out[LABCHECK_REL_PATH_MAX];
            snprintf(rel_in, sizeof(rel_in), "samples/%02d.in", i + 1);
            snprintf(rel_out, sizeof(rel_out), "samples/%02d.out", i + 1);
            if (verify_bundle_subpath(challenge->bundle_dir, rel_in, false, NULL, 0,
                                      err_buf, err_buf_size) != 0 ||
                verify_bundle_subpath(challenge->bundle_dir, rel_out, false, NULL, 0,
                                      err_buf, err_buf_size) != 0) {
                return -1;
            }
        }
    }

    if (verify_bundle_subpath(challenge->bundle_dir, "tests", true, NULL, 0,
                              err_buf, err_buf_size) != 0) {
        return -1;
    }
    for (int i = 0; i < challenge->test_count; i++) {
        char rel_in[LABCHECK_REL_PATH_MAX];
        char rel_out[LABCHECK_REL_PATH_MAX];
        snprintf(rel_in, sizeof(rel_in), "tests/%02d.in", i + 1);
        snprintf(rel_out, sizeof(rel_out), "tests/%02d.out", i + 1);
        if (verify_bundle_subpath(challenge->bundle_dir, rel_in, false, NULL, 0,
                                  err_buf, err_buf_size) != 0 ||
            verify_bundle_subpath(challenge->bundle_dir, rel_out, false, NULL, 0,
                                  err_buf, err_buf_size) != 0) {
            return -1;
        }

        if (challenge->output_mode == OUTPUT_MODE_STDOUT_FILES) {
            char rel_files_dir[LABCHECK_REL_PATH_MAX];
            snprintf(rel_files_dir, sizeof(rel_files_dir), "tests/%02d.files", i + 1);
            if (verify_bundle_subpath(challenge->bundle_dir, rel_files_dir, true, NULL, 0,
                                      err_buf, err_buf_size) != 0) {
                return -1;
            }
            for (int f = 0; f < challenge->file_check_count; f++) {
                char rel_file_path[LABCHECK_REL_PATH_MAX];
                int written;
                if (!challenge_is_safe_rel_path(challenge->file_checks[f])) {
                    set_err(err_buf, err_buf_size, "Unsafe file check path '%s'",
                            challenge->file_checks[f]);
                    return -1;
                }
                written = snprintf(rel_file_path, sizeof(rel_file_path), "%s/%s",
                                   rel_files_dir, challenge->file_checks[f]);
                if (written < 0 || (size_t)written >= sizeof(rel_file_path)) {
                    set_err(err_buf, err_buf_size, "Expected file path exceeds LABCHECK_REL_PATH_MAX");
                    return -1;
                }
                if (verify_bundle_subpath(challenge->bundle_dir, rel_file_path, false, NULL, 0,
                                          err_buf, err_buf_size) != 0) {
                    return -1;
                }
            }
        }
    }

    return 0;
}

int challenge_load_all(const char *challenges_root,
                       ChallengeList *out_list,
                       char *err_buf,
                       size_t err_buf_size)
{
    DIR *root_dir;
    struct dirent *exp_ent;
    DiscoveredBundle found[LABCHECK_MAX_CHALLENGES];
    size_t found_count = 0;

    if (challenges_root == NULL || challenges_root[0] == '\0' || out_list == NULL) {
        set_err(err_buf, err_buf_size, "Invalid arguments to challenge_load_all");
        return -1;
    }

    out_list->items = NULL;
    out_list->count = 0;

    root_dir = opendir(challenges_root);
    if (root_dir == NULL) {
        set_err(err_buf, err_buf_size, "Cannot open challenges root '%s': %s",
                challenges_root, strerror(errno));
        return -1;
    }

    while ((exp_ent = readdir(root_dir)) != NULL) {
        int exp_num = 0;
        char exp_path[LABCHECK_PATH_MAX];
        struct stat exp_st;
        DIR *exp_dir;
        struct dirent *q_ent;

        if (strcmp(exp_ent->d_name, ".") == 0 || strcmp(exp_ent->d_name, "..") == 0) {
            continue;
        }
        if (parse_experiment_dirname(exp_ent->d_name, &exp_num) != 0) {
            continue;
        }
        if (join_path(exp_path, sizeof(exp_path), challenges_root, exp_ent->d_name) != 0) {
            set_err(err_buf, err_buf_size, "Experiment path exceeds LABCHECK_PATH_MAX");
            closedir(root_dir);
            return -1;
        }
        if (lstat(exp_path, &exp_st) != 0 || S_ISLNK(exp_st.st_mode) || !S_ISDIR(exp_st.st_mode)) {
            set_err(err_buf, err_buf_size, "Experiment entry '%s' is not a valid directory",
                    exp_path);
            closedir(root_dir);
            return -1;
        }

        exp_dir = opendir(exp_path);
        if (exp_dir == NULL) {
            set_err(err_buf, err_buf_size, "Cannot open '%s': %s", exp_path, strerror(errno));
            closedir(root_dir);
            return -1;
        }

        while ((q_ent = readdir(exp_dir)) != NULL) {
            int q_num = 0;
            char q_path[LABCHECK_PATH_MAX];
            struct stat q_st;
            DiscoveredBundle *entry;

            if (strcmp(q_ent->d_name, ".") == 0 || strcmp(q_ent->d_name, "..") == 0) {
                continue;
            }
            if (parse_question_dirname(q_ent->d_name, &q_num) != 0) {
                continue;
            }
            if (join_path(q_path, sizeof(q_path), exp_path, q_ent->d_name) != 0) {
                set_err(err_buf, err_buf_size, "Question path exceeds LABCHECK_PATH_MAX");
                closedir(exp_dir);
                closedir(root_dir);
                return -1;
            }
            if (lstat(q_path, &q_st) != 0 || S_ISLNK(q_st.st_mode) || !S_ISDIR(q_st.st_mode)) {
                set_err(err_buf, err_buf_size, "Question entry '%s' is not a valid directory",
                        q_path);
                closedir(exp_dir);
                closedir(root_dir);
                return -1;
            }
            if (found_count >= LABCHECK_MAX_CHALLENGES) {
                set_err(err_buf, err_buf_size, "Challenge count exceeds LABCHECK_MAX_CHALLENGES (%d)",
                        LABCHECK_MAX_CHALLENGES);
                closedir(exp_dir);
                closedir(root_dir);
                return -1;
            }

            entry = &found[found_count];
            entry->exp_num = exp_num;
            entry->q_num = q_num;
            memcpy(entry->bundle_dir, q_path, strlen(q_path) + 1);
            if (snprintf(entry->rel_dir, sizeof(entry->rel_dir), "%s/%s",
                         exp_ent->d_name, q_ent->d_name) >= (int)sizeof(entry->rel_dir)) {
                set_err(err_buf, err_buf_size, "Relative challenge path exceeds LABCHECK_REL_PATH_MAX");
                closedir(exp_dir);
                closedir(root_dir);
                return -1;
            }
            found_count++;
        }
        closedir(exp_dir);
    }
    closedir(root_dir);

    if (found_count == 0) {
        return 0;
    }

    qsort(found, found_count, sizeof(found[0]), compare_discovered_bundles);

    out_list->items = calloc(found_count, sizeof(Challenge));
    if (out_list->items == NULL) {
        set_err(err_buf, err_buf_size, "Out of memory allocating ChallengeList");
        return -1;
    }
    out_list->count = found_count;

    for (size_t i = 0; i < found_count; i++) {
        if (challenge_load_bundle(found[i].bundle_dir, found[i].rel_dir,
                                  &out_list->items[i], err_buf, err_buf_size) != 0) {
            challenge_list_free(out_list);
            return -1;
        }
    }

    return 0;
}

void challenge_free(Challenge *challenge)
{
    if (challenge == NULL) {
        return;
    }
    free(challenge->problem_text);
    free(challenge->source_note);
    for (int i = 0; i < LABCHECK_MAX_SAMPLES; i++) {
        free(challenge->samples[i].input_text);
        free(challenge->samples[i].expected_text);
    }
    memset(challenge, 0, sizeof(*challenge));
}

void challenge_list_free(ChallengeList *list)
{
    if (list == NULL) {
        return;
    }
    if (list->items != NULL) {
        for (size_t i = 0; i < list->count; i++) {
            challenge_free(&list->items[i]);
        }
        free(list->items);
    }
    list->items = NULL;
    list->count = 0;
}
```

## `src/compiler.c` (680 lines)

```c
#include "compiler.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef O_NOFOLLOW
#define O_NOFOLLOW 0
#endif

static void record_first_errno(int *first_errno, int err)
{
    if (first_errno != NULL && *first_errno == 0 && err != 0) {
        *first_errno = err;
    }
}

static void init_compile_result(CompileResult *result)
{
    if (result == NULL) {
        return;
    }
    memset(result, 0, sizeof(*result));
    result->exit_code = -1;
}

static int join_two_paths(char *dst, size_t dst_size, const char *base, const char *leaf)
{
    size_t base_len;
    int written;

    if (dst == NULL || dst_size == 0 || base == NULL || leaf == NULL) {
        return -1;
    }
    base_len = strlen(base);
    if (base_len > 0 && base[base_len - 1] == '/') {
        written = snprintf(dst, dst_size, "%s%s", base, leaf);
    } else {
        written = snprintf(dst, dst_size, "%s/%s", base, leaf);
    }
    if (written < 0 || (size_t)written >= dst_size) {
        return -1;
    }
    return 0;
}

static int write_all_fd(int fd, const void *buf, size_t len)
{
    const unsigned char *p = (const unsigned char *)buf;
    size_t remaining = len;

    while (remaining > 0) {
        ssize_t n = write(fd, p, remaining);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        p += (size_t)n;
        remaining -= (size_t)n;
    }
    return 0;
}

static int read_exact_or_eof(int fd, void *buf, size_t len, size_t *out_read)
{
    unsigned char *p = (unsigned char *)buf;
    size_t total = 0;

    while (total < len) {
        ssize_t n = read(fd, p + total, len - total);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (n == 0) {
            break;
        }
        total += (size_t)n;
    }
    if (out_read != NULL) {
        *out_read = total;
    }
    return 0;
}

static void close_inherited_fds_except(int keep_fd)
{
    /*
     * Close all inherited descriptors in [3, LABCHECK_MAX_FD_CLOSE) except
     * keep_fd (the FD_CLOEXEC child-exec error pipe write end).
     */
    for (int fd = 3; fd < LABCHECK_MAX_FD_CLOSE; fd++) {
        if (fd == keep_fd) {
            continue;
        }
        (void)close(fd);
    }
}

static void add_ms_to_timespec(struct timespec *ts, long ms)
{
    long add_sec = ms / 1000L;
    long add_nsec = (ms % 1000L) * 1000000L;

    ts->tv_sec += add_sec;
    ts->tv_nsec += add_nsec;
    if (ts->tv_nsec >= 1000000000L) {
        ts->tv_sec += 1;
        ts->tv_nsec -= 1000000000L;
    }
}

static bool timespec_reached(const struct timespec *now, const struct timespec *deadline)
{
    if (now->tv_sec > deadline->tv_sec) {
        return true;
    }
    if (now->tv_sec == deadline->tv_sec && now->tv_nsec >= deadline->tv_nsec) {
        return true;
    }
    return false;
}

static long elapsed_ms_between(const struct timespec *start, const struct timespec *end)
{
    long sec_diff = (long)(end->tv_sec - start->tv_sec);
    long nsec_diff = end->tv_nsec - start->tv_nsec;
    long ms = sec_diff * 1000L + nsec_diff / 1000000L;
    return (ms < 0) ? 0L : ms;
}

static void sleep_poll_interval(const struct timespec *now, const struct timespec *deadline)
{
    struct timespec req;
    struct timespec rem;
    long rem_sec = (long)(deadline->tv_sec - now->tv_sec);
    long rem_nsec = deadline->tv_nsec - now->tv_nsec;

    if (rem_nsec < 0) {
        rem_sec -= 1;
        rem_nsec += 1000000000L;
    }
    if (rem_sec < 0 || (rem_sec == 0 && rem_nsec <= 0)) {
        return;
    }
    if (rem_sec > 0 || rem_nsec > LABCHECK_POLL_INTERVAL_NS) {
        req.tv_sec = 0;
        req.tv_nsec = LABCHECK_POLL_INTERVAL_NS;
    } else {
        req.tv_sec = rem_sec;
        req.tv_nsec = rem_nsec;
    }

    while (nanosleep(&req, &rem) == -1) {
        if (errno == EINTR) {
            req = rem;
        } else {
            break;
        }
    }
}

static int append_bounded_file(const char *path,
                               char *dst,
                               size_t cap,
                               size_t *inout_len,
                               bool *inout_truncated)
{
    struct stat st;
    int fd;
    size_t remaining;
    unsigned char discard[512];

    if (lstat(path, &st) != 0) {
        return -1;
    }
    if (!S_ISREG(st.st_mode)) {
        return -1;
    }

    fd = open(path, O_RDONLY | O_NOFOLLOW);
    if (fd < 0) {
        return -1;
    }
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        (void)close(fd);
        return -1;
    }

    remaining = cap - *inout_len;
    if (remaining > 0) {
        size_t got = 0;
        if (read_exact_or_eof(fd, dst + *inout_len, remaining, &got) != 0) {
            (void)close(fd);
            return -1;
        }
        *inout_len += got;
    }

    if (*inout_len == cap) {
        for (;;) {
            ssize_t extra = read(fd, discard, sizeof(discard));
            if (extra < 0) {
                if (errno == EINTR) {
                    continue;
                }
                (void)close(fd);
                return -1;
            }
            if (extra > 0) {
                *inout_truncated = true;
            }
            break;
        }
    }

    if (close(fd) != 0) {
        return -1;
    }
    return 0;
}

static int cleanup_diag_dir(const char *diag_subdir,
                            const char *stdout_path,
                            const char *stderr_path)
{
    int first_errno = 0;

    if (stdout_path != NULL && stdout_path[0] != '\0') {
        if (unlink(stdout_path) != 0 && errno != ENOENT) {
            record_first_errno(&first_errno, errno);
        }
    }
    if (stderr_path != NULL && stderr_path[0] != '\0') {
        if (unlink(stderr_path) != 0 && errno != ENOENT) {
            record_first_errno(&first_errno, errno);
        }
    }
    if (diag_subdir != NULL && diag_subdir[0] != '\0') {
        if (rmdir(diag_subdir) != 0 && errno != ENOENT) {
            record_first_errno(&first_errno, errno);
        }
    }
    if (first_errno != 0) {
        errno = first_errno;
        return -1;
    }
    return 0;
}

static int wait_child_with_timeout(pid_t pid,
                                   long timeout_ms,
                                   const struct timespec *t_start,
                                   int *out_status,
                                   bool *out_timed_out,
                                   long *out_elapsed_ms)
{
    struct timespec deadline = *t_start;
    int status = 0;

    add_ms_to_timespec(&deadline, timeout_ms);
    *out_timed_out = false;

    for (;;) {
        pid_t w = waitpid(pid, &status, WNOHANG);
        if (w == pid) {
            struct timespec t_end;
            if (clock_gettime(CLOCK_MONOTONIC, &t_end) == 0) {
                *out_elapsed_ms = elapsed_ms_between(t_start, &t_end);
            }
            *out_status = status;
            return 0;
        }
        if (w == -1) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }

        struct timespec now;
        if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
            (void)kill(-pid, SIGKILL);
            while (waitpid(pid, &status, 0) == -1 && errno == EINTR) {
            }
            return -1;
        }

        if (timespec_reached(&now, &deadline)) {
            *out_timed_out = true;
            if (kill(-pid, SIGKILL) != 0 && errno != ESRCH) {
                while (waitpid(pid, &status, 0) == -1 && errno == EINTR) {
                }
                return -1;
            }
            for (;;) {
                pid_t reaped = waitpid(pid, &status, 0);
                if (reaped == pid) {
                    break;
                }
                if (reaped == -1 && errno == EINTR) {
                    continue;
                }
                return -1;
            }
            struct timespec t_end;
            if (clock_gettime(CLOCK_MONOTONIC, &t_end) == 0) {
                *out_elapsed_ms = elapsed_ms_between(t_start, &t_end);
            }
            *out_status = status;
            return 0;
        }

        sleep_poll_interval(&now, &deadline);
    }
}

bool compiler_check_available(void)
{
    const char *path_env = getenv("PATH");
    const char *cur;

    if (path_env == NULL || path_env[0] == '\0') {
        return false;
    }

    cur = path_env;
    for (;;) {
        const char *colon = strchr(cur, ':');
        size_t seg_len = (colon != NULL) ? (size_t)(colon - cur) : strlen(cur);
        char dir_buf[LABCHECK_PATH_MAX];
        char cand[LABCHECK_PATH_MAX + 8];
        struct stat st;

        if (seg_len == 0) {
            dir_buf[0] = '.';
            dir_buf[1] = '\0';
        } else if (seg_len < sizeof(dir_buf)) {
            memcpy(dir_buf, cur, seg_len);
            dir_buf[seg_len] = '\0';
        } else {
            dir_buf[0] = '\0';
        }

        if (dir_buf[0] != '\0' &&
            join_two_paths(cand, sizeof(cand), dir_buf, "gcc") == 0) {
            if (stat(cand, &st) == 0 && S_ISREG(st.st_mode) &&
                access(cand, X_OK) == 0) {
                return true;
            }
        }

        if (colon == NULL) {
            break;
        }
        cur = colon + 1;
    }

    return false;
}

int compiler_compile(const CompileRequest *req, CompileResult *out_result)
{
    char src_buf[LABCHECK_PATH_MAX];
    char out_buf[LABCHECK_PATH_MAX];
    char diag_base[LABCHECK_DIR_MAX];
    char diag_subdir[LABCHECK_DIR_MAX + 32];
    char stdout_path[LABCHECK_PATH_MAX];
    char stderr_path[LABCHECK_PATH_MAX];
    const char *base_dir;
    long timeout_ms;
    int devnull_fd = -1;
    int out_fd = -1;
    int err_fd = -1;
    int err_pipe[2] = {-1, -1};
    bool dir_created = false;
    struct timespec t_start;
    pid_t pid;
    int child_errno = 0;
    size_t pipe_bytes = 0;
    int status = 0;
    bool timed_out = false;
    long elapsed_ms = 0;
    int rc = -1;

    if (out_result == NULL) {
        return -1;
    }
    init_compile_result(out_result);

    if (req == NULL || req->source_path == NULL || req->output_path == NULL) {
        out_result->infra_error = true;
        return -1;
    }
    if (req->source_path[0] != '/' || req->output_path[0] != '/') {
        out_result->infra_error = true;
        return -1;
    }
    if (strlen(req->source_path) >= sizeof(src_buf) ||
        strlen(req->output_path) >= sizeof(out_buf)) {
        out_result->infra_error = true;
        return -1;
    }
    memcpy(src_buf, req->source_path, strlen(req->source_path) + 1);
    memcpy(out_buf, req->output_path, strlen(req->output_path) + 1);

    base_dir = (req->diag_dir != NULL) ? req->diag_dir : "/tmp";
    if (base_dir[0] == '\0' || strlen(base_dir) >= sizeof(diag_base)) {
        out_result->infra_error = true;
        return -1;
    }
    memcpy(diag_base, base_dir, strlen(base_dir) + 1);

    timeout_ms = (req->timeout_ms > 0) ? (long)req->timeout_ms
                                       : (long)LABCHECK_COMPILE_TIMEOUT_MS;

    if (join_two_paths(diag_subdir, sizeof(diag_subdir), diag_base, "labcheck_diag_XXXXXX") != 0) {
        out_result->infra_error = true;
        return -1;
    }
    if (mkdtemp(diag_subdir) == NULL) {
        out_result->infra_error = true;
        return -1;
    }
    dir_created = true;

    if (join_two_paths(stdout_path, sizeof(stdout_path), diag_subdir, "stdout.txt") != 0 ||
        join_two_paths(stderr_path, sizeof(stderr_path), diag_subdir, "stderr.txt") != 0) {
        out_result->infra_error = true;
        goto cleanup;
    }

    devnull_fd = open("/dev/null", O_RDONLY);
    if (devnull_fd < 0) {
        out_result->infra_error = true;
        goto cleanup;
    }
    out_fd = open(stdout_path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (out_fd < 0) {
        out_result->infra_error = true;
        goto cleanup;
    }
    err_fd = open(stderr_path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (err_fd < 0) {
        out_result->infra_error = true;
        goto cleanup;
    }

    if (pipe(err_pipe) != 0) {
        out_result->infra_error = true;
        goto cleanup;
    }
    if (fcntl(err_pipe[0], F_SETFD, FD_CLOEXEC) != 0 ||
        fcntl(err_pipe[1], F_SETFD, FD_CLOEXEC) != 0) {
        out_result->infra_error = true;
        goto cleanup;
    }

    if (clock_gettime(CLOCK_MONOTONIC, &t_start) != 0) {
        out_result->infra_error = true;
        goto cleanup;
    }

    pid = fork();
    if (pid < 0) {
        out_result->infra_error = true;
        goto cleanup;
    }

    if (pid == 0) {
        /* Child: isolate into its own process group so timeouts kill cc1/ld too. */
        char arg_gcc[] = "gcc";
        char arg_std[] = "-std=c11";
        char arg_wall[] = "-Wall";
        char arg_wextra[] = "-Wextra";
        char arg_pedantic[] = "-pedantic";
        char arg_o0[] = "-O0";
        char arg_g[] = "-g";
        char arg_ssp[] = "-fstack-protector-strong";
        char arg_o[] = "-o";
        char arg_lm[] = "-lm";
        char *const argv[] = {
            arg_gcc, arg_std, arg_wall, arg_wextra, arg_pedantic,
            arg_o0, arg_g, arg_ssp, src_buf, arg_o, out_buf, arg_lm, NULL
        };

        (void)close(err_pipe[0]);
        if (setpgid(0, 0) != 0) {
            int e = errno;
            (void)write_all_fd(err_pipe[1], &e, sizeof(e));
            _exit(127);
        }

        while (dup2(devnull_fd, STDIN_FILENO) == -1) {
            if (errno != EINTR) {
                int e = errno;
                (void)write_all_fd(err_pipe[1], &e, sizeof(e));
                _exit(127);
            }
        }
        while (dup2(out_fd, STDOUT_FILENO) == -1) {
            if (errno != EINTR) {
                int e = errno;
                (void)write_all_fd(err_pipe[1], &e, sizeof(e));
                _exit(127);
            }
        }
        while (dup2(err_fd, STDERR_FILENO) == -1) {
            if (errno != EINTR) {
                int e = errno;
                (void)write_all_fd(err_pipe[1], &e, sizeof(e));
                _exit(127);
            }
        }

        close_inherited_fds_except(err_pipe[1]);

        (void)execvp("gcc", argv);
        {
            int e = errno;
            (void)write_all_fd(err_pipe[1], &e, sizeof(e));
        }
        _exit(127);
    }

    /* Parent: close child-side pipe and race-fix process group assignment. */
    (void)close(err_pipe[1]);
    err_pipe[1] = -1;
    (void)close(devnull_fd);
    devnull_fd = -1;
    (void)close(out_fd);
    out_fd = -1;
    (void)close(err_fd);
    err_fd = -1;

    if (setpgid(pid, pid) != 0) {
        if (errno != EACCES && errno != ESRCH) {
            (void)kill(-pid, SIGKILL);
            while (waitpid(pid, &status, 0) == -1 && errno == EINTR) {
            }
            out_result->infra_error = true;
            goto cleanup;
        }
    }

    if (read_exact_or_eof(err_pipe[0], &child_errno, sizeof(child_errno), &pipe_bytes) != 0) {
        (void)kill(-pid, SIGKILL);
        while (waitpid(pid, &status, 0) == -1 && errno == EINTR) {
        }
        out_result->infra_error = true;
        goto cleanup;
    }
    (void)close(err_pipe[0]);
    err_pipe[0] = -1;

    if (pipe_bytes > 0) {
        while (waitpid(pid, &status, 0) == -1 && errno == EINTR) {
        }
        out_result->infra_error = true;
        goto cleanup;
    }

    if (wait_child_with_timeout(pid, timeout_ms, &t_start, &status, &timed_out, &elapsed_ms) != 0) {
        out_result->infra_error = true;
        goto cleanup;
    }

    out_result->elapsed_ms = elapsed_ms;
    out_result->timed_out = timed_out;

    if (timed_out) {
        out_result->exit_code = -1;
        out_result->term_signal = WIFSIGNALED(status) ? WTERMSIG(status) : SIGKILL;
    } else if (WIFEXITED(status)) {
        out_result->exit_code = WEXITSTATUS(status);
        out_result->term_signal = 0;
    } else if (WIFSIGNALED(status)) {
        out_result->exit_code = -1;
        out_result->term_signal = WTERMSIG(status);
    } else {
        out_result->infra_error = true;
        goto cleanup;
    }

    /* Capture bounded diagnostics (stderr first, then stdout) from regular files. */
    {
        char *diag_buf = malloc(LABCHECK_DIAG_MAX + 1);
        size_t diag_len = 0;
        bool diag_trunc = false;

        if (diag_buf == NULL) {
            out_result->infra_error = true;
            goto cleanup;
        }
        if (append_bounded_file(stderr_path, diag_buf, LABCHECK_DIAG_MAX, &diag_len, &diag_trunc) != 0 ||
            append_bounded_file(stdout_path, diag_buf, LABCHECK_DIAG_MAX, &diag_len, &diag_trunc) != 0) {
            free(diag_buf);
            out_result->infra_error = true;
            goto cleanup;
        }

        if (diag_len == 0) {
            free(diag_buf);
            out_result->diagnostics = NULL;
            out_result->diagnostics_len = 0;
            out_result->diagnostics_truncated = false;
        } else {
            char *shrunk = realloc(diag_buf, diag_len + 1);
            if (shrunk != NULL) {
                diag_buf = shrunk;
            }
            diag_buf[diag_len] = '\0';
            out_result->diagnostics = diag_buf;
            out_result->diagnostics_len = diag_len;
            out_result->diagnostics_truncated = diag_trunc;
        }
    }

    if (!out_result->timed_out && out_result->exit_code == 0) {
        struct stat out_st;
        if (lstat(out_buf, &out_st) == 0 && S_ISREG(out_st.st_mode) &&
            access(out_buf, X_OK) == 0) {
            out_result->compiled_ok = true;
        }
    }

    rc = 0;

cleanup:
    if (devnull_fd >= 0) {
        (void)close(devnull_fd);
    }
    if (out_fd >= 0) {
        (void)close(out_fd);
    }
    if (err_fd >= 0) {
        (void)close(err_fd);
    }
    if (err_pipe[0] >= 0) {
        (void)close(err_pipe[0]);
    }
    if (err_pipe[1] >= 0) {
        (void)close(err_pipe[1]);
    }
    if (dir_created) {
        if (cleanup_diag_dir(diag_subdir, stdout_path, stderr_path) != 0) {
            out_result->infra_error = true;
            out_result->compiled_ok = false;
            rc = -1;
        }
    }
    if (rc != 0) {
        out_result->compiled_ok = false;
    }
    return rc;
}

void compiler_result_free(CompileResult *result)
{
    if (result == NULL) {
        return;
    }
    free(result->diagnostics);
    init_compile_result(result);
}
```

## `src/editor.c` (485 lines)

```c
#include "editor.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#ifndef O_NOFOLLOW
#define O_NOFOLLOW 0
#endif

static void set_msg(char *buf, size_t buf_size, const char *fmt, ...)
{
    va_list ap;

    if (buf == NULL || buf_size == 0) {
        return;
    }
    va_start(ap, fmt);
    (void)vsnprintf(buf, buf_size, fmt, ap);
    va_end(ap);
}

static bool has_control_chars(const char *s)
{
    if (s == NULL) {
        return true;
    }
    for (size_t i = 0; s[i] != '\0'; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x20U || c == 0x7fU) {
            return true;
        }
    }
    return false;
}

static bool is_valid_abs_path(const char *path)
{
    size_t len;

    if (path == NULL || path[0] != '/') {
        return false;
    }
    len = strlen(path);
    if (len == 0 || len >= LABCHECK_PATH_MAX) {
        return false;
    }
    if (has_control_chars(path)) {
        return false;
    }
    return true;
}

static int join_two_paths(char *dst, size_t dst_size, const char *base, const char *leaf)
{
    size_t blen;
    size_t llen;
    bool has_slash;
    size_t need;

    if (dst == NULL || dst_size == 0 || base == NULL || leaf == NULL) {
        return -1;
    }
    blen = strlen(base);
    llen = strlen(leaf);
    has_slash = (blen > 0 && base[blen - 1U] == '/');
    need = blen + (has_slash ? 0U : 1U) + llen + 1U;
    if (need > dst_size) {
        return -1;
    }
    memcpy(dst, base, blen);
    if (!has_slash) {
        dst[blen++] = '/';
    }
    memcpy(dst + blen, leaf, llen + 1U);
    return 0;
}

static int write_all_fd(int fd, const void *buf, size_t len)
{
    const unsigned char *p = (const unsigned char *)buf;
    size_t remaining = len;

    while (remaining > 0) {
        ssize_t n = write(fd, p, remaining);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        p += (size_t)n;
        remaining -= (size_t)n;
    }
    return 0;
}

static int read_exact_or_eof(int fd, void *buf, size_t len, size_t *out_read)
{
    unsigned char *p = (unsigned char *)buf;
    size_t total = 0;

    while (total < len) {
        ssize_t n = read(fd, p + total, len - total);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (n == 0) {
            break;
        }
        total += (size_t)n;
    }
    if (out_read != NULL) {
        *out_read = total;
    }
    return 0;
}

static void close_inherited_fds_except(int keep_fd)
{
    for (int fd = 3; fd < LABCHECK_MAX_FD_CLOSE; fd++) {
        if (fd == keep_fd) {
            continue;
        }
        (void)close(fd);
    }
}

static void init_editor_result(EditorResult *result)
{
    if (result == NULL) {
        return;
    }
    memset(result, 0, sizeof(*result));
    result->kind = EDITOR_EXIT_INFRA_ERROR;
    result->exit_code = -1;
    result->term_signal = 0;
}

bool editor_check_vim_available(void)
{
    const char *path_env = getenv("PATH");
    const char *cur;

    if (path_env == NULL || path_env[0] == '\0') {
        return false;
    }

    cur = path_env;
    for (;;) {
        const char *colon = strchr(cur, ':');
        size_t seg_len = (colon != NULL) ? (size_t)(colon - cur) : strlen(cur);
        char dir_buf[LABCHECK_PATH_MAX];
        char cand[LABCHECK_PATH_MAX + 8];
        struct stat st;

        if (seg_len == 0) {
            dir_buf[0] = '.';
            dir_buf[1] = '\0';
        } else if (seg_len < sizeof(dir_buf)) {
            memcpy(dir_buf, cur, seg_len);
            dir_buf[seg_len] = '\0';
        } else {
            dir_buf[0] = '\0';
        }

        if (dir_buf[0] != '\0' &&
            join_two_paths(cand, sizeof(cand), dir_buf, "vim") == 0) {
            if (stat(cand, &st) == 0 && S_ISREG(st.st_mode) &&
                access(cand, X_OK) == 0) {
                return true;
            }
        }

        if (colon == NULL) {
            break;
        }
        cur = colon + 1;
    }

    return false;
}

int editor_ensure_source_file(const char *abs_source_path,
                              char *err_buf,
                              size_t err_buf_size)
{
    struct stat lst;
    struct stat fst;
    int fd;

    if (err_buf != NULL && err_buf_size > 0) {
        err_buf[0] = '\0';
    }
    if (!is_valid_abs_path(abs_source_path)) {
        set_msg(err_buf, err_buf_size, "Invalid absolute source file path");
        return -1;
    }

    if (lstat(abs_source_path, &lst) == 0) {
        if (S_ISLNK(lst.st_mode)) {
            set_msg(err_buf, err_buf_size, "Refusing symlink source file path");
            return -1;
        }
        if (!S_ISREG(lst.st_mode)) {
            set_msg(err_buf, err_buf_size, "Source path exists but is not a regular file");
            return -1;
        }
        do {
            fd = open(abs_source_path, O_RDONLY | O_NOFOLLOW);
        } while (fd == -1 && errno == EINTR);
        if (fd < 0) {
            set_msg(err_buf, err_buf_size, "Cannot access source file: %s", strerror(errno));
            return -1;
        }
        if (fstat(fd, &fst) != 0 || !S_ISREG(fst.st_mode) ||
            fst.st_dev != lst.st_dev || fst.st_ino != lst.st_ino) {
            (void)close(fd);
            set_msg(err_buf, err_buf_size, "Source file changed or is not a regular file");
            return -1;
        }
        if (close(fd) != 0) {
            set_msg(err_buf, err_buf_size, "Failed to close source file: %s", strerror(errno));
            return -1;
        }
        return 0;
    }

    if (errno != ENOENT) {
        set_msg(err_buf, err_buf_size, "Failed to stat source file: %s", strerror(errno));
        return -1;
    }

    do {
        fd = open(abs_source_path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    } while (fd == -1 && errno == EINTR);

    if (fd < 0) {
        if (errno == EEXIST) {
            if (lstat(abs_source_path, &lst) == 0 && !S_ISLNK(lst.st_mode) &&
                S_ISREG(lst.st_mode)) {
                return 0;
            }
        }
        set_msg(err_buf, err_buf_size, "Failed to create source file: %s", strerror(errno));
        return -1;
    }

    if (fstat(fd, &fst) != 0 || !S_ISREG(fst.st_mode)) {
        (void)close(fd);
        set_msg(err_buf, err_buf_size, "Created source path is not a regular file");
        return -1;
    }
    if (close(fd) != 0) {
        set_msg(err_buf, err_buf_size, "Failed to close new source file: %s", strerror(errno));
        return -1;
    }
    return 0;
}

int editor_open_vim(const char *abs_source_path,
                    EditorResult *out_result)
{
    struct stat pre_st;
    struct stat post_st;
    bool had_pre = false;
    int err_pipe[2] = {-1, -1};
    struct sigaction ign_sa;
    struct sigaction old_int;
    struct sigaction old_quit;
    pid_t pid;
    int child_errno = 0;
    size_t pipe_bytes = 0;
    bool pipe_read_err = false;
    int status = 0;
    pid_t waited;
    int wait_errno = 0;
    bool restore_failed = false;

    if (out_result == NULL) {
        return -1;
    }
    init_editor_result(out_result);

    if (!is_valid_abs_path(abs_source_path)) {
        set_msg(out_result->message, sizeof(out_result->message),
                "Invalid absolute source file path");
        return -1;
    }

    if (stat(abs_source_path, &pre_st) == 0 && S_ISREG(pre_st.st_mode)) {
        had_pre = true;
    }

    if (pipe(err_pipe) != 0) {
        set_msg(out_result->message, sizeof(out_result->message),
                "Failed to create exec status pipe: %s", strerror(errno));
        return -1;
    }
    if (fcntl(err_pipe[0], F_SETFD, FD_CLOEXEC) != 0 ||
        fcntl(err_pipe[1], F_SETFD, FD_CLOEXEC) != 0) {
        set_msg(out_result->message, sizeof(out_result->message),
                "Failed to configure exec status pipe: %s", strerror(errno));
        (void)close(err_pipe[0]);
        (void)close(err_pipe[1]);
        return -1;
    }

    memset(&ign_sa, 0, sizeof(ign_sa));
    ign_sa.sa_handler = SIG_IGN;
    (void)sigemptyset(&ign_sa.sa_mask);

    if (sigaction(SIGINT, &ign_sa, &old_int) != 0) {
        set_msg(out_result->message, sizeof(out_result->message),
                "Failed to ignore SIGINT: %s", strerror(errno));
        (void)close(err_pipe[0]);
        (void)close(err_pipe[1]);
        return -1;
    }
    if (sigaction(SIGQUIT, &ign_sa, &old_quit) != 0) {
        int saved = errno;
        (void)sigaction(SIGINT, &old_int, NULL);
        set_msg(out_result->message, sizeof(out_result->message),
                "Failed to ignore SIGQUIT: %s", strerror(saved));
        (void)close(err_pipe[0]);
        (void)close(err_pipe[1]);
        return -1;
    }

    pid = fork();
    if (pid < 0) {
        int saved = errno;
        (void)sigaction(SIGINT, &old_int, NULL);
        (void)sigaction(SIGQUIT, &old_quit, NULL);
        (void)close(err_pipe[0]);
        (void)close(err_pipe[1]);
        set_msg(out_result->message, sizeof(out_result->message),
                "fork() failed: %s", strerror(saved));
        return -1;
    }

    if (pid == 0) {
        /* Keep Vim in LabCheck's foreground process group for terminal access. */
        char path_buf[LABCHECK_PATH_MAX];
        char arg_vim[] = "vim";
        char arg_dashdash[] = "--";
        char *const argv[] = { arg_vim, arg_dashdash, path_buf, NULL };
        struct sigaction dfl_sa;

        (void)close(err_pipe[0]);

        memset(&dfl_sa, 0, sizeof(dfl_sa));
        dfl_sa.sa_handler = SIG_DFL;
        (void)sigemptyset(&dfl_sa.sa_mask);
        if (sigaction(SIGINT, &dfl_sa, NULL) != 0 ||
            sigaction(SIGQUIT, &dfl_sa, NULL) != 0) {
            int e = errno;
            (void)write_all_fd(err_pipe[1], &e, sizeof(e));
            _exit(126);
        }

        if (strlen(abs_source_path) >= sizeof(path_buf)) {
            int e = ENAMETOOLONG;
            (void)write_all_fd(err_pipe[1], &e, sizeof(e));
            _exit(126);
        }
        memcpy(path_buf, abs_source_path, strlen(abs_source_path) + 1U);

        close_inherited_fds_except(err_pipe[1]);

        (void)execvp("vim", argv);
        {
            int e = errno;
            (void)write_all_fd(err_pipe[1], &e, sizeof(e));
        }
        _exit(127);
    }

    (void)close(err_pipe[1]);
    if (read_exact_or_eof(err_pipe[0], &child_errno, sizeof(child_errno), &pipe_bytes) != 0) {
        child_errno = errno;
        pipe_bytes = 0;
        pipe_read_err = true;
    }
    (void)close(err_pipe[0]);

    do {
        waited = waitpid(pid, &status, 0);
    } while (waited == -1 && errno == EINTR);
    if (waited != pid) {
        wait_errno = errno;
    }

    if (sigaction(SIGINT, &old_int, NULL) != 0) {
        restore_failed = true;
    }
    if (sigaction(SIGQUIT, &old_quit, NULL) != 0) {
        restore_failed = true;
    }

    if (stat(abs_source_path, &post_st) == 0 && S_ISREG(post_st.st_mode)) {
        out_result->file_exists_after = true;
        out_result->file_non_empty = (post_st.st_size > 0);
        if (!had_pre) {
            out_result->file_modified = true;
        } else {
            out_result->file_modified =
                (post_st.st_size != pre_st.st_size) ||
                (post_st.st_mtim.tv_sec != pre_st.st_mtim.tv_sec) ||
                (post_st.st_mtim.tv_nsec != pre_st.st_mtim.tv_nsec);
        }
    } else {
        out_result->file_exists_after = false;
        out_result->file_non_empty = false;
        out_result->file_modified = had_pre;
    }

    if (waited != pid) {
        out_result->kind = EDITOR_EXIT_INFRA_ERROR;
        out_result->exit_code = -1;
        out_result->term_signal = 0;
        set_msg(out_result->message, sizeof(out_result->message),
                "waitpid() failed: %s%s", strerror(wait_errno),
                restore_failed ? " (signal restore failed)" : "");
        return -1;
    }

    if (pipe_read_err) {
        out_result->kind = EDITOR_EXIT_INFRA_ERROR;
        out_result->exit_code = -1;
        out_result->term_signal = 0;
        set_msg(out_result->message, sizeof(out_result->message),
                "Failed to read child status pipe: %s%s", strerror(child_errno),
                restore_failed ? " (signal restore failed)" : "");
        return -1;
    }

    if (pipe_bytes > 0) {
        out_result->kind = EDITOR_EXIT_EXEC_FAILED;
        out_result->exit_code = -1;
        out_result->term_signal = 0;
        set_msg(out_result->message, sizeof(out_result->message),
                "Failed to execute vim: %s%s", strerror(child_errno),
                restore_failed ? " (signal restore failed)" : "");
        return 0;
    }

    if (WIFEXITED(status)) {
        out_result->kind = EDITOR_EXIT_NORMAL;
        out_result->exit_code = WEXITSTATUS(status);
        out_result->term_signal = 0;
        set_msg(out_result->message, sizeof(out_result->message),
                restore_failed ? "Vim exited with status %d (signal restore failed)"
                               : "Vim exited with status %d",
                out_result->exit_code);
    } else if (WIFSIGNALED(status)) {
        out_result->kind = EDITOR_EXIT_SIGNALED;
        out_result->exit_code = -1;
        out_result->term_signal = WTERMSIG(status);
        set_msg(out_result->message, sizeof(out_result->message),
                restore_failed ? "Vim terminated by signal %d (signal restore failed)"
                               : "Vim terminated by signal %d",
                out_result->term_signal);
    } else {
        out_result->kind = EDITOR_EXIT_INFRA_ERROR;
        out_result->exit_code = -1;
        out_result->term_signal = 0;
        set_msg(out_result->message, sizeof(out_result->message),
                "Unexpected child wait status");
    }

    return 0;
}
```

## `src/evaluator.c` (1029 lines)

```c
#include "evaluator.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef O_NOFOLLOW
#define O_NOFOLLOW 0
#endif

typedef struct {
    char *data;
    size_t len;
} NormLine;

typedef struct {
    NormLine *lines;
    size_t count;
} NormLines;

static void set_buf_msg(char *buf, size_t buf_size, const char *fmt, ...)
{
    va_list ap;

    if (buf == NULL || buf_size == 0) {
        return;
    }
    va_start(ap, fmt);
    (void)vsnprintf(buf, buf_size, fmt, ap);
    va_end(ap);
}

static int join_two_paths(char *dst, size_t dst_size, const char *base, const char *leaf)
{
    size_t blen;
    size_t llen;
    bool has_slash;
    size_t need;

    if (dst == NULL || dst_size == 0 || base == NULL || leaf == NULL) {
        return -1;
    }
    blen = strlen(base);
    llen = strlen(leaf);
    has_slash = (blen > 0 && base[blen - 1] == '/');
    need = blen + (has_slash ? 0U : 1U) + llen + 1U;
    if (need > dst_size) {
        return -1;
    }
    memcpy(dst, base, blen);
    if (!has_slash) {
        dst[blen++] = '/';
    }
    memcpy(dst + blen, leaf, llen + 1U);
    return 0;
}

static char *normalize_crlf_alloc(const char *src, size_t len, size_t *out_len)
{
    char *out = malloc(len + 1U);
    size_t j = 0;

    if (out == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < len; i++) {
        if (src[i] == '\r' && i + 1U < len && src[i + 1U] == '\n') {
            continue;
        }
        out[j++] = src[i];
    }
    out[j] = '\0';
    *out_len = j;
    return out;
}

static void free_norm_lines(NormLines *nl)
{
    if (nl == NULL) {
        return;
    }
    for (size_t i = 0; i < nl->count; i++) {
        free(nl->lines[i].data);
    }
    free(nl->lines);
    nl->lines = NULL;
    nl->count = 0;
}

/*
 * Normalize CRLF -> LF, trim and collapse horizontal spaces/tabs per line,
 * and strip trailing empty lines only after per-line normalization.
 */
static int build_norm_lines(const char *src, size_t src_len, NormLines *out_nl)
{
    size_t lf_len = 0;
    char *lf = NULL;
    size_t cap = 0;
    size_t start = 0;

    out_nl->lines = NULL;
    out_nl->count = 0;

    if (src_len == 0) {
        return 0;
    }

    lf = normalize_crlf_alloc(src, src_len, &lf_len);
    if (lf == NULL) {
        return -1;
    }

    for (size_t i = 0; i <= lf_len; i++) {
        if (i == lf_len || lf[i] == '\n') {
            size_t raw_len = i - start;
            const char *raw = lf + start;
            size_t left = 0;
            size_t right = raw_len;
            char *norm = NULL;
            size_t norm_len = 0;
            bool in_space = false;

            while (left < right && (raw[left] == ' ' || raw[left] == '\t')) {
                left++;
            }
            while (right > left && (raw[right - 1U] == ' ' || raw[right - 1U] == '\t')) {
                right--;
            }

            norm = malloc((right - left) + 1U);
            if (norm == NULL) {
                free(lf);
                free_norm_lines(out_nl);
                return -1;
            }
            for (size_t k = left; k < right; k++) {
                if (raw[k] == ' ' || raw[k] == '\t') {
                    if (!in_space) {
                        norm[norm_len++] = ' ';
                        in_space = true;
                    }
                } else {
                    norm[norm_len++] = raw[k];
                    in_space = false;
                }
            }
            norm[norm_len] = '\0';

            if (out_nl->count == cap) {
                size_t new_cap = (cap == 0) ? 16U : cap * 2U;
                NormLine *grown = realloc(out_nl->lines, new_cap * sizeof(NormLine));
                if (grown == NULL) {
                    free(norm);
                    free(lf);
                    free_norm_lines(out_nl);
                    return -1;
                }
                out_nl->lines = grown;
                cap = new_cap;
            }

            out_nl->lines[out_nl->count].data = norm;
            out_nl->lines[out_nl->count].len = norm_len;
            out_nl->count++;
            start = i + 1U;
        }
    }

    free(lf);

    while (out_nl->count > 0 && out_nl->lines[out_nl->count - 1U].len == 0) {
        free(out_nl->lines[out_nl->count - 1U].data);
        out_nl->count--;
    }

    return 0;
}

static bool compare_exact_impl(const char *expected,
                               size_t expected_len,
                               const char *actual,
                               size_t actual_len,
                               char *diff_buf,
                               size_t diff_buf_size)
{
    size_t exp_lf_len = 0;
    size_t act_lf_len = 0;
    char *exp_lf = normalize_crlf_alloc(expected, expected_len, &exp_lf_len);
    char *act_lf = normalize_crlf_alloc(actual, actual_len, &act_lf_len);
    bool equal = false;

    if (exp_lf == NULL || act_lf == NULL) {
        free(exp_lf);
        free(act_lf);
        set_buf_msg(diff_buf, diff_buf_size, "Out of memory during exact comparison");
        return false;
    }

    if (exp_lf_len == act_lf_len &&
        (exp_lf_len == 0 || memcmp(exp_lf, act_lf, exp_lf_len) == 0)) {
        equal = true;
    } else {
        size_t min_len = (exp_lf_len < act_lf_len) ? exp_lf_len : act_lf_len;
        size_t pos = 0;
        size_t line = 1;
        size_t col = 1;

        while (pos < min_len && exp_lf[pos] == act_lf[pos]) {
            if (exp_lf[pos] == '\n') {
                line++;
                col = 1;
            } else {
                col++;
            }
            pos++;
        }
        if (pos == min_len) {
            set_buf_msg(diff_buf, diff_buf_size,
                        "Exact mismatch at line %zu (expected %zu bytes, got %zu bytes)",
                        line, exp_lf_len, act_lf_len);
        } else {
            set_buf_msg(diff_buf, diff_buf_size,
                        "Exact mismatch at line %zu, col %zu", line, col);
        }
    }

    free(exp_lf);
    free(act_lf);
    return equal;
}

static bool compare_norm_ws_impl(const char *expected,
                                 size_t expected_len,
                                 const char *actual,
                                 size_t actual_len,
                                 char *diff_buf,
                                 size_t diff_buf_size)
{
    NormLines exp_lines;
    NormLines act_lines;
    bool equal = true;

    if (build_norm_lines(expected, expected_len, &exp_lines) != 0 ||
        build_norm_lines(actual, actual_len, &act_lines) != 0) {
        free_norm_lines(&exp_lines);
        free_norm_lines(&act_lines);
        set_buf_msg(diff_buf, diff_buf_size, "Out of memory during whitespace normalization");
        return false;
    }

    if (exp_lines.count != act_lines.count) {
        set_buf_msg(diff_buf, diff_buf_size,
                    "Line count mismatch (expected %zu, got %zu)",
                    exp_lines.count, act_lines.count);
        equal = false;
    } else {
        for (size_t i = 0; i < exp_lines.count; i++) {
            if (exp_lines.lines[i].len != act_lines.lines[i].len ||
                (exp_lines.lines[i].len > 0 &&
                 memcmp(exp_lines.lines[i].data, act_lines.lines[i].data,
                        exp_lines.lines[i].len) != 0)) {
                set_buf_msg(diff_buf, diff_buf_size,
                            "Line %zu content mismatch", i + 1U);
                equal = false;
                break;
            }
        }
    }

    free_norm_lines(&exp_lines);
    free_norm_lines(&act_lines);
    return equal;
}

static bool parse_decimal_numeric_prefix(const char *tok,
                                         size_t len,
                                         double *out_val,
                                         const char **out_suffix,
                                         size_t *out_suffix_len)
{
    const char *p;
    char *end = NULL;
    double val;

    if (tok == NULL || len == 0) {
        return false;
    }
    if (memchr(tok, '\0', len) != NULL) {
        return false;
    }
    if (isspace((unsigned char)tok[0])) {
        return false;
    }

    p = tok;
    if (*p == '+' || *p == '-') {
        p++;
    }
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
        return false;
    }

    errno = 0;
    val = strtod(tok, &end);
    if (errno != 0 || end == tok || !isfinite(val)) {
        return false;
    }

    *out_val = val;
    *out_suffix = end;
    *out_suffix_len = len - (size_t)(end - tok);
    return true;
}

static size_t split_norm_line_tokens(char *line_buf,
                                     size_t line_len,
                                     const char **tokens,
                                     size_t *tok_lens,
                                     size_t max_tokens)
{
    size_t count = 0;
    size_t start = 0;

    if (line_len == 0) {
        return 0;
    }

    for (size_t i = 0; i <= line_len; i++) {
        if (i == line_len || line_buf[i] == ' ') {
            if (count < max_tokens) {
                line_buf[i] = '\0';
                tokens[count] = line_buf + start;
                tok_lens[count] = i - start;
            }
            count++;
            start = i + 1U;
        }
    }
    return count;
}

static bool compare_float_tol_line(const NormLine *exp_line,
                                   const NormLine *act_line,
                                   size_t line_num,
                                   double float_tolerance,
                                   char *diff_buf,
                                   size_t diff_buf_size)
{
    size_t max_toks;
    char *exp_copy;
    char *act_copy;
    const char **exp_toks = NULL;
    const char **act_toks = NULL;
    size_t *exp_lens = NULL;
    size_t *act_lens = NULL;
    size_t exp_count = 0;
    size_t act_count = 0;
    bool equal = true;

    if (exp_line->len == 0 && act_line->len == 0) {
        return true;
    }

    max_toks = ((exp_line->len > act_line->len) ? exp_line->len : act_line->len) + 1U;
    exp_copy = malloc(exp_line->len + 1U);
    act_copy = malloc(act_line->len + 1U);
    exp_toks = malloc(max_toks * sizeof(const char *));
    act_toks = malloc(max_toks * sizeof(const char *));
    exp_lens = malloc(max_toks * sizeof(size_t));
    act_lens = malloc(max_toks * sizeof(size_t));

    if (exp_copy == NULL || act_copy == NULL || exp_toks == NULL ||
        act_toks == NULL || exp_lens == NULL || act_lens == NULL) {
        free(exp_copy);
        free(act_copy);
        free(exp_toks);
        free(act_toks);
        free(exp_lens);
        free(act_lens);
        set_buf_msg(diff_buf, diff_buf_size, "Out of memory during float comparison");
        return false;
    }

    memcpy(exp_copy, exp_line->data, exp_line->len + 1U);
    memcpy(act_copy, act_line->data, act_line->len + 1U);

    exp_count = split_norm_line_tokens(exp_copy, exp_line->len, exp_toks, exp_lens, max_toks);
    act_count = split_norm_line_tokens(act_copy, act_line->len, act_toks, act_lens, max_toks);

    if (exp_count != act_count) {
        set_buf_msg(diff_buf, diff_buf_size,
                    "Line %zu: token count mismatch (expected %zu, got %zu)",
                    line_num, exp_count, act_count);
        equal = false;
    } else {
        for (size_t t = 0; t < exp_count; t++) {
            double ev = 0.0;
            double av = 0.0;
            const char *esuf = NULL;
            const char *asuf = NULL;
            size_t esuf_len = 0;
            size_t asuf_len = 0;

            bool e_num = parse_decimal_numeric_prefix(exp_toks[t], exp_lens[t],
                                                      &ev, &esuf, &esuf_len);
            bool a_num = parse_decimal_numeric_prefix(act_toks[t], act_lens[t],
                                                      &av, &asuf, &asuf_len);

            if (e_num && a_num && esuf_len == asuf_len &&
                (esuf_len == 0 || memcmp(esuf, asuf, esuf_len) == 0)) {
                if (fabs(ev - av) > float_tolerance) {
                    set_buf_msg(diff_buf, diff_buf_size,
                                "Line %zu token %zu: float mismatch (expected '%s', got '%s')",
                                line_num, t + 1U, exp_toks[t], act_toks[t]);
                    equal = false;
                    break;
                }
            } else {
                if (exp_lens[t] != act_lens[t] ||
                    (exp_lens[t] > 0 && memcmp(exp_toks[t], act_toks[t], exp_lens[t]) != 0)) {
                    set_buf_msg(diff_buf, diff_buf_size,
                                "Line %zu token %zu: mismatch (expected '%s', got '%s')",
                                line_num, t + 1U, exp_toks[t], act_toks[t]);
                    equal = false;
                    break;
                }
            }
        }
    }

    free(exp_copy);
    free(act_copy);
    free(exp_toks);
    free(act_toks);
    free(exp_lens);
    free(act_lens);
    return equal;
}

static bool compare_float_tol_impl(const char *expected,
                                   size_t expected_len,
                                   const char *actual,
                                   size_t actual_len,
                                   double float_tolerance,
                                   char *diff_buf,
                                   size_t diff_buf_size)
{
    NormLines exp_lines;
    NormLines act_lines;
    bool equal = true;

    if (!isfinite(float_tolerance) || float_tolerance <= 0.0) {
        set_buf_msg(diff_buf, diff_buf_size, "Invalid float tolerance");
        return false;
    }

    if (build_norm_lines(expected, expected_len, &exp_lines) != 0 ||
        build_norm_lines(actual, actual_len, &act_lines) != 0) {
        free_norm_lines(&exp_lines);
        free_norm_lines(&act_lines);
        set_buf_msg(diff_buf, diff_buf_size, "Out of memory during float comparison");
        return false;
    }

    if (exp_lines.count != act_lines.count) {
        set_buf_msg(diff_buf, diff_buf_size,
                    "Line count mismatch (expected %zu, got %zu)",
                    exp_lines.count, act_lines.count);
        equal = false;
    } else {
        for (size_t i = 0; i < exp_lines.count; i++) {
            if (!compare_float_tol_line(&exp_lines.lines[i], &act_lines.lines[i],
                                        i + 1U, float_tolerance, diff_buf, diff_buf_size)) {
                equal = false;
                break;
            }
        }
    }

    free_norm_lines(&exp_lines);
    free_norm_lines(&act_lines);
    return equal;
}

static int read_verified_regular_file(const char *path,
                                      size_t max_bytes,
                                      char **out_buf,
                                      size_t *out_len)
{
    struct stat lst;
    struct stat fst;
    int fd;
    size_t file_size;
    char *buf;
    size_t got = 0;

    *out_buf = NULL;
    *out_len = 0;

    if (path == NULL || path[0] == '\0') {
        return -1;
    }
    if (lstat(path, &lst) != 0 || !S_ISREG(lst.st_mode)) {
        return -1;
    }
    fd = open(path, O_RDONLY | O_NOFOLLOW);
    if (fd < 0) {
        return -1;
    }
    if (fstat(fd, &fst) != 0 || !S_ISREG(fst.st_mode) ||
        fst.st_dev != lst.st_dev || fst.st_ino != lst.st_ino ||
        fst.st_size < 0 || (uint64_t)fst.st_size > (uint64_t)max_bytes) {
        (void)close(fd);
        return -1;
    }

    file_size = (size_t)fst.st_size;
    buf = malloc(file_size + 1U);
    if (buf == NULL) {
        (void)close(fd);
        return -1;
    }

    while (got < file_size) {
        ssize_t n = read(fd, buf + got, file_size - got);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            free(buf);
            (void)close(fd);
            return -1;
        }
        if (n == 0) {
            break;
        }
        got += (size_t)n;
    }
    buf[got] = '\0';

    if (close(fd) != 0) {
        free(buf);
        return -1;
    }

    *out_buf = buf;
    *out_len = got;
    return 0;
}

static int read_expected_artifact_file(const char *expected_dir,
                                       const char *rel_path,
                                       size_t max_bytes,
                                       char **out_buf,
                                       size_t *out_len)
{
    char full[LABCHECK_PATH_MAX];
    const char *p = rel_path;
    struct stat lst;

    *out_buf = NULL;
    *out_len = 0;

    if (expected_dir == NULL || !challenge_is_safe_rel_path(rel_path)) {
        return -1;
    }
    if (strlen(expected_dir) >= sizeof(full)) {
        return -1;
    }
    memcpy(full, expected_dir, strlen(expected_dir) + 1U);

    for (;;) {
        const char *slash = strchr(p, '/');
        if (slash == NULL) {
            break;
        }
        size_t clen = (size_t)(slash - p);
        char comp[LABCHECK_REL_PATH_MAX];
        if (clen == 0 || clen >= sizeof(comp)) {
            return -1;
        }
        memcpy(comp, p, clen);
        comp[clen] = '\0';
        if (join_two_paths(full, sizeof(full), full, comp) != 0) {
            return -1;
        }
        if (lstat(full, &lst) != 0 || S_ISLNK(lst.st_mode) || !S_ISDIR(lst.st_mode)) {
            return -1;
        }
        p = slash + 1;
    }

    if (join_two_paths(full, sizeof(full), full, p) != 0) {
        return -1;
    }
    return read_verified_regular_file(full, max_bytes, out_buf, out_len);
}

static void init_attempt_result(AttemptResult *result)
{
    if (result == NULL) {
        return;
    }
    memset(result, 0, sizeof(*result));
    result->status = ATTEMPT_INFRA_ERROR;
    for (int i = 0; i < LABCHECK_MAX_TESTS; i++) {
        result->tests[i].exit_code = -1;
    }
}

bool evaluator_compare_outputs(ComparatorType comparator,
                               double float_tolerance,
                               const char *expected,
                               size_t expected_len,
                               const char *actual,
                               size_t actual_len,
                               char *diff_buf,
                               size_t diff_buf_size)
{
    const char *safe_exp = (expected != NULL) ? expected : "";
    const char *safe_act = (actual != NULL) ? actual : "";

    if (diff_buf != NULL && diff_buf_size > 0) {
        diff_buf[0] = '\0';
    }
    if ((expected == NULL && expected_len > 0) ||
        (actual == NULL && actual_len > 0)) {
        set_buf_msg(diff_buf, diff_buf_size, "Invalid comparison buffer");
        return false;
    }

    switch (comparator) {
        case COMP_EXACT:
            return compare_exact_impl(safe_exp, expected_len, safe_act, actual_len,
                                      diff_buf, diff_buf_size);
        case COMP_NORM_WS:
            return compare_norm_ws_impl(safe_exp, expected_len, safe_act, actual_len,
                                        diff_buf, diff_buf_size);
        case COMP_FLOAT_TOL:
            return compare_float_tol_impl(safe_exp, expected_len, safe_act, actual_len,
                                          float_tolerance, diff_buf, diff_buf_size);
        default:
            set_buf_msg(diff_buf, diff_buf_size, "Unknown comparator mode");
            return false;
    }
}

AttemptStatus evaluator_rollup_status(bool compile_ok,
                                      bool infra_error,
                                      int passed_tests,
                                      int total_tests)
{
    if (infra_error) {
        return ATTEMPT_INFRA_ERROR;
    }
    if (!compile_ok) {
        return ATTEMPT_COMPILE_ERROR;
    }
    if (total_tests <= 0 || passed_tests < 0 || passed_tests > total_tests) {
        return ATTEMPT_INFRA_ERROR;
    }
    if (passed_tests == total_tests) {
        return ATTEMPT_ACCEPTED;
    }
    if (passed_tests > 0) {
        return ATTEMPT_PARTIAL;
    }
    return ATTEMPT_FAILED;
}

double evaluator_compute_marks(int max_marks, int passed_tests, int total_tests)
{
    if (max_marks <= 0 || total_tests <= 0 || passed_tests <= 0) {
        return 0.0;
    }
    if (passed_tests >= total_tests) {
        return (double)max_marks;
    }
    return ((double)max_marks * (double)passed_tests) / (double)total_tests;
}

static void evaluate_declared_artifacts(const Challenge *challenge,
                                        const ChallengeTestCase *tc,
                                        const ProcessRunResult *rres,
                                        size_t max_file_bytes,
                                        TestResult *tr,
                                        bool *out_infra_err)
{
    if (rres->artifact_count != challenge->file_check_count) {
        tr->status = TEST_INFRA_ERROR;
        *out_infra_err = true;
        set_buf_msg(tr->detail, sizeof(tr->detail),
                    "Artifact count mismatch from runner");
        return;
    }

    for (int f = 0; f < challenge->file_check_count; f++) {
        const CapturedArtifact *art = &rres->artifacts[f];
        char *exp_file_buf = NULL;
        size_t exp_file_len = 0;

        if (!art->exists) {
            tr->status = TEST_FILE_OUTPUT_MISMATCH;
            set_buf_msg(tr->detail, sizeof(tr->detail),
                        "Missing output file '%s'", challenge->file_checks[f]);
            return;
        }
        if (!art->is_regular_file) {
            tr->status = TEST_FILE_OUTPUT_MISMATCH;
            set_buf_msg(tr->detail, sizeof(tr->detail),
                        "Output file '%s' is not a regular file",
                        challenge->file_checks[f]);
            return;
        }
        if (art->size_exceeded || art->data == NULL) {
            tr->status = TEST_FILE_OUTPUT_MISMATCH;
            set_buf_msg(tr->detail, sizeof(tr->detail),
                        "Output file '%s' could not be captured",
                        challenge->file_checks[f]);
            return;
        }

        if (read_expected_artifact_file(tc->expected_files_dir,
                                        challenge->file_checks[f],
                                        max_file_bytes,
                                        &exp_file_buf,
                                        &exp_file_len) != 0) {
            tr->status = TEST_INFRA_ERROR;
            *out_infra_err = true;
            set_buf_msg(tr->detail, sizeof(tr->detail),
                        "Failed to read expected file '%s'",
                        challenge->file_checks[f]);
            return;
        }

        if (art->data_len != exp_file_len ||
            (exp_file_len > 0 && memcmp(art->data, exp_file_buf, exp_file_len) != 0)) {
            tr->status = TEST_FILE_OUTPUT_MISMATCH;
            set_buf_msg(tr->detail, sizeof(tr->detail),
                        "File '%s' content mismatch (expected %zu bytes, got %zu bytes)",
                        challenge->file_checks[f], exp_file_len, art->data_len);
            free(exp_file_buf);
            return;
        }

        free(exp_file_buf);
    }

    tr->status = TEST_PASS;
    set_buf_msg(tr->detail, sizeof(tr->detail), "Passed (%ld ms)", tr->elapsed_ms);
}

int evaluator_evaluate_submission(const Challenge *challenge,
                                  const char *source_path,
                                  const char *binary_path,
                                  const char *work_root_dir,
                                  AttemptResult *out_result)
{
    CompileRequest creq;
    CompileResult cres;
    int comp_rc;
    int passed_tests = 0;
    bool any_infra_error = false;
    size_t max_expected_bytes;

    if (out_result == NULL) {
        return -1;
    }
    init_attempt_result(out_result);

    if (challenge == NULL || source_path == NULL || binary_path == NULL ||
        work_root_dir == NULL) {
        set_buf_msg(out_result->summary, sizeof(out_result->summary),
                    "Invalid evaluator arguments");
        return -1;
    }
    if (strlen(challenge->id) >= sizeof(out_result->challenge_id)) {
        set_buf_msg(out_result->summary, sizeof(out_result->summary),
                    "Invalid challenge ID");
        return -1;
    }
    memcpy(out_result->challenge_id, challenge->id, strlen(challenge->id) + 1U);

    if (challenge->marks <= 0 || challenge->test_count <= 0 ||
        challenge->test_count > LABCHECK_MAX_TESTS) {
        set_buf_msg(out_result->summary, sizeof(out_result->summary),
                    "Invalid challenge marks or test count");
        return -1;
    }
    if (challenge->comparator == COMP_FLOAT_TOL &&
        (!isfinite(challenge->float_tolerance) || challenge->float_tolerance <= 0.0)) {
        set_buf_msg(out_result->summary, sizeof(out_result->summary),
                    "Invalid float tolerance for float_tol challenge");
        return -1;
    }
    if (challenge->output_mode != OUTPUT_MODE_STDOUT &&
        challenge->output_mode != OUTPUT_MODE_STDOUT_FILES) {
        set_buf_msg(out_result->summary, sizeof(out_result->summary),
                    "Invalid challenge output mode");
        return -1;
    }
    if (challenge->output_mode == OUTPUT_MODE_STDOUT_FILES &&
        (challenge->file_check_count < 0 ||
         challenge->file_check_count > LABCHECK_MAX_FILE_CHECKS)) {
        set_buf_msg(out_result->summary, sizeof(out_result->summary),
                    "Invalid challenge file check count");
        return -1;
    }

    out_result->max_marks = challenge->marks;
    out_result->total_tests = challenge->test_count;

    creq.source_path = source_path;
    creq.output_path = binary_path;
    creq.diag_dir = work_root_dir;
    creq.timeout_ms = LABCHECK_COMPILE_TIMEOUT_MS;

    comp_rc = compiler_compile(&creq, &cres);
    out_result->compile_diagnostics = cres.diagnostics;
    cres.diagnostics = NULL;

    if (comp_rc != 0 || cres.infra_error) {
        out_result->status = ATTEMPT_INFRA_ERROR;
        out_result->earned_marks = 0.0;
        out_result->passed_tests = 0;
        set_buf_msg(out_result->summary, sizeof(out_result->summary),
                    "Infrastructure error during compilation");
        compiler_result_free(&cres);
        return -1;
    }

    if (!cres.compiled_ok) {
        out_result->status = ATTEMPT_COMPILE_ERROR;
        out_result->earned_marks = 0.0;
        out_result->passed_tests = 0;
        out_result->has_warnings = false;
        set_buf_msg(out_result->summary, sizeof(out_result->summary),
                    cres.timed_out ? "Compilation timed out (0/%d tests run)"
                                   : "Compilation failed (0/%d tests run)",
                    challenge->test_count);
        compiler_result_free(&cres);
        return 0;
    }

    out_result->has_warnings = (out_result->compile_diagnostics != NULL &&
                                out_result->compile_diagnostics[0] != '\0');
    compiler_result_free(&cres);

    max_expected_bytes = (challenge->limits.output_limit_bytes > 0)
                             ? (size_t)challenge->limits.output_limit_bytes
                             : (size_t)LABCHECK_TEXT_FILE_MAX;
    if (max_expected_bytes < LABCHECK_TEXT_FILE_MAX) {
        max_expected_bytes = LABCHECK_TEXT_FILE_MAX;
    }

    for (int i = 0; i < challenge->test_count; i++) {
        const ChallengeTestCase *tc = &challenge->tests[i];
        TestResult *tr = &out_result->tests[i];
        ProcessRunRequest rreq;
        ProcessRunResult rres;
        char *exp_stdout = NULL;
        size_t exp_stdout_len = 0;
        char diff_buf[LABCHECK_TEST_DETAIL_MAX];
        int run_rc;

        tr->test_index = (tc->index > 0) ? tc->index : (i + 1);

        if (read_verified_regular_file(tc->expected_stdout_path,
                                       max_expected_bytes,
                                       &exp_stdout,
                                       &exp_stdout_len) != 0) {
            tr->status = TEST_INFRA_ERROR;
            any_infra_error = true;
            set_buf_msg(tr->detail, sizeof(tr->detail),
                        "Failed to read expected stdout file");
            continue;
        }

        memset(&rreq, 0, sizeof(rreq));
        rreq.binary_path = binary_path;
        rreq.stdin_path = tc->input_path;
        rreq.temp_parent_dir = work_root_dir;
        rreq.limits = challenge->limits;
        if (challenge->output_mode == OUTPUT_MODE_STDOUT_FILES) {
            rreq.artifact_count = challenge->file_check_count;
            for (int f = 0; f < challenge->file_check_count; f++) {
                rreq.artifact_rel_paths[f] = challenge->file_checks[f];
            }
        }

        run_rc = process_runner_run(&rreq, &rres);
        tr->exit_code = rres.exited_normally ? rres.exit_code : -1;
        tr->term_signal = rres.term_signal;
        tr->elapsed_ms = rres.elapsed_ms;

        /* Mandatory fixed precedence: infra -> TLE -> OLE -> RE -> WA -> file -> PASS. */
        if (run_rc != 0 || rres.infra_error) {
            tr->status = TEST_INFRA_ERROR;
            any_infra_error = true;
            set_buf_msg(tr->detail, sizeof(tr->detail),
                        "Process runner infrastructure failure");
        } else if (rres.timed_out) {
            tr->status = TEST_TIME_LIMIT_EXCEEDED;
            set_buf_msg(tr->detail, sizeof(tr->detail),
                        "Time limit exceeded (%ld ms)", tr->elapsed_ms);
        } else if (rres.output_limit_exceeded) {
            tr->status = TEST_OUTPUT_LIMIT_EXCEEDED;
            set_buf_msg(tr->detail, sizeof(tr->detail),
                        "Output limit exceeded");
        } else if (!rres.exited_normally || rres.term_signal != 0 ||
                   rres.exit_code != 0) {
            tr->status = TEST_RUNTIME_ERROR;
            if (rres.term_signal != 0) {
                set_buf_msg(tr->detail, sizeof(tr->detail),
                            "Terminated by signal %d", rres.term_signal);
            } else {
                set_buf_msg(tr->detail, sizeof(tr->detail),
                            "Exited with non-zero status %d", rres.exit_code);
            }
        } else if (!evaluator_compare_outputs(challenge->comparator,
                                              challenge->float_tolerance,
                                              exp_stdout,
                                              exp_stdout_len,
                                              rres.stdout_data,
                                              rres.stdout_len,
                                              diff_buf,
                                              sizeof(diff_buf))) {
            tr->status = TEST_WRONG_ANSWER;
            set_buf_msg(tr->detail, sizeof(tr->detail), "%s", diff_buf);
        } else if (challenge->output_mode == OUTPUT_MODE_STDOUT_FILES) {
            evaluate_declared_artifacts(challenge, tc, &rres, max_expected_bytes,
                                        tr, &any_infra_error);
        } else {
            tr->status = TEST_PASS;
            set_buf_msg(tr->detail, sizeof(tr->detail),
                        "Passed (%ld ms)", tr->elapsed_ms);
        }

        if (tr->status == TEST_PASS) {
            passed_tests++;
        }

        free(exp_stdout);
        process_run_result_free(&rres);
    }

    out_result->passed_tests = passed_tests;
    out_result->status = evaluator_rollup_status(true, any_infra_error,
                                                 passed_tests,
                                                 challenge->test_count);
    if (out_result->status == ATTEMPT_INFRA_ERROR) {
        out_result->earned_marks = 0.0;
        set_buf_msg(out_result->summary, sizeof(out_result->summary),
                    "Infrastructure error during test execution");
        return -1;
    }

    out_result->earned_marks = evaluator_compute_marks(challenge->marks,
                                                       passed_tests,
                                                       challenge->test_count);
    set_buf_msg(out_result->summary, sizeof(out_result->summary),
                "%s (%d/%d tests passed, %.2f/%d marks)",
                evaluator_attempt_status_str(out_result->status),
                passed_tests, challenge->test_count,
                out_result->earned_marks, challenge->marks);
    return 0;
}

void attempt_result_free(AttemptResult *result)
{
    if (result == NULL) {
        return;
    }
    free(result->compile_diagnostics);
    memset(result, 0, sizeof(*result));
    result->status = ATTEMPT_COMPILE_ERROR;
    for (int i = 0; i < LABCHECK_MAX_TESTS; i++) {
        result->tests[i].exit_code = -1;
    }
}

const char *evaluator_test_status_str(TestStatus status)
{
    switch (status) {
        case TEST_PASS:
            return "PASS";
        case TEST_WRONG_ANSWER:
            return "WRONG_ANSWER";
        case TEST_RUNTIME_ERROR:
            return "RUNTIME_ERROR";
        case TEST_TIME_LIMIT_EXCEEDED:
            return "TIME_LIMIT_EXCEEDED";
        case TEST_OUTPUT_LIMIT_EXCEEDED:
            return "OUTPUT_LIMIT_EXCEEDED";
        case TEST_FILE_OUTPUT_MISMATCH:
            return "FILE_OUTPUT_MISMATCH";
        case TEST_INFRA_ERROR:
            return "INFRA_ERROR";
        default:
            return "UNKNOWN";
    }
}

const char *evaluator_attempt_status_str(AttemptStatus status)
{
    switch (status) {
        case ATTEMPT_COMPILE_ERROR:
            return "COMPILE_ERROR";
        case ATTEMPT_ACCEPTED:
            return "ACCEPTED";
        case ATTEMPT_PARTIAL:
            return "PARTIAL";
        case ATTEMPT_FAILED:
            return "FAILED";
        case ATTEMPT_INFRA_ERROR:
            return "INFRA_ERROR";
        default:
            return "UNKNOWN";
    }
}
```

## `src/main.c` (73 lines)

```c
#include "app.h"
#include "compiler.h"
#include "editor.h"
#include "storage.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void print_usage(FILE *stream, const char *prog)
{
    fprintf(stream,
            "Usage: %s [--help]\n\n"
            "LabCheck — Offline C11 Lab Practice Terminal Application\n"
            "Dependencies: interactive TTY, Vim, GCC, and terminal curses runtime.\n"
            "Default paths: data/challenges and user_data.\n",
            (prog != NULL && prog[0] != '\0') ? prog : "labcheck");
}

int main(int argc, char **argv)
{
    AppConfig config;
    char err_buf[LABCHECK_TEST_DETAIL_MAX];

    if (argc == 2 && strcmp(argv[1], "--help") == 0) {
        print_usage(stdout, argv[0]);
        return 0;
    }
    if (argc != 1) {
        fprintf(stderr, "Error: unsupported arguments.\n");
        print_usage(stderr, argv[0]);
        return 1;
    }

    if (geteuid() == 0) {
        fprintf(stderr,
                "Error: LabCheck must not be run as root. "
                "Please run under a normal user account.\n");
        return 1;
    }

    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) {
        fprintf(stderr,
                "Error: LabCheck requires an interactive terminal "
                "(both stdin and stdout must be TTYs).\n");
        return 1;
    }

    if (!editor_check_vim_available()) {
        fprintf(stderr,
                "Error: Vim was not found in PATH. "
                "Install Vim on Ubuntu with: sudo apt install vim\n");
        return 1;
    }

    if (!compiler_check_available()) {
        fprintf(stderr,
                "Error: GCC was not found in PATH. "
                "Install build tools on Ubuntu with: sudo apt install build-essential\n");
        return 1;
    }

    config.challenges_dir = "data/challenges";
    config.user_data_dir = "user_data";

    if (storage_init_dirs(config.user_data_dir, err_buf, sizeof(err_buf)) != 0) {
        fprintf(stderr, "Error: failed to initialize user data directories: %s\n",
                (err_buf[0] != '\0') ? err_buf : "unknown storage error");
        return 1;
    }

    return app_run(&config);
}
```

## `src/process_runner.c` (947 lines)

```c
#include "process_runner.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef O_NOFOLLOW
#define O_NOFOLLOW 0
#endif

static void record_first_errno(int *first_errno, int err)
{
    if (first_errno != NULL && *first_errno == 0 && err != 0) {
        *first_errno = err;
    }
}

static void init_process_run_result(ProcessRunResult *result)
{
    if (result == NULL) {
        return;
    }
    memset(result, 0, sizeof(*result));
    result->exit_code = -1;
}

static int join_two_paths(char *dst, size_t dst_size, const char *base, const char *leaf)
{
    size_t base_len;
    size_t leaf_len;
    bool has_slash;
    size_t needed;

    if (dst == NULL || dst_size == 0 || base == NULL || leaf == NULL) {
        return -1;
    }
    base_len = strlen(base);
    leaf_len = strlen(leaf);
    has_slash = (base_len > 0 && base[base_len - 1] == '/');
    needed = base_len + (has_slash ? 0U : 1U) + leaf_len + 1U;
    if (needed > dst_size) {
        return -1;
    }
    memcpy(dst, base, base_len);
    if (!has_slash) {
        dst[base_len++] = '/';
    }
    memcpy(dst + base_len, leaf, leaf_len + 1U);
    return 0;
}

static bool is_safe_rel_path(const char *rel_path)
{
    size_t len;
    size_t seg_start = 0;

    if (rel_path == NULL || rel_path[0] == '\0') {
        return false;
    }
    len = strlen(rel_path);
    if (len >= LABCHECK_REL_PATH_MAX) {
        return false;
    }
    if (rel_path[0] == '/' || rel_path[len - 1] == '/') {
        return false;
    }

    for (size_t i = 0; i <= len; i++) {
        unsigned char ch = (unsigned char)rel_path[i];
        if (ch != '\0' && (ch < 0x20U || ch == 0x7fU)) {
            return false;
        }
        if (ch == '/' || ch == '\0') {
            size_t seg_len = i - seg_start;
            if (seg_len == 0) {
                return false;
            }
            if (seg_len == 1 && rel_path[seg_start] == '.') {
                return false;
            }
            if (seg_len == 2 && rel_path[seg_start] == '.' &&
                rel_path[seg_start + 1] == '.') {
                return false;
            }
            seg_start = i + 1;
        }
    }
    return true;
}

static int write_all_fd(int fd, const void *buf, size_t len)
{
    const unsigned char *p = (const unsigned char *)buf;
    size_t remaining = len;

    while (remaining > 0) {
        ssize_t n = write(fd, p, remaining);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        p += (size_t)n;
        remaining -= (size_t)n;
    }
    return 0;
}

static int read_exact_or_eof(int fd, void *buf, size_t len, size_t *out_read)
{
    unsigned char *p = (unsigned char *)buf;
    size_t total = 0;

    while (total < len) {
        ssize_t n = read(fd, p + total, len - total);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (n == 0) {
            break;
        }
        total += (size_t)n;
    }
    if (out_read != NULL) {
        *out_read = total;
    }
    return 0;
}

static void close_inherited_fds_except(int keep_fd)
{
    /*
     * Close all inherited descriptors in [3, LABCHECK_MAX_FD_CLOSE) except
     * keep_fd (the FD_CLOEXEC child-exec status pipe write end).
     */
    for (int fd = 3; fd < LABCHECK_MAX_FD_CLOSE; fd++) {
        if (fd == keep_fd) {
            continue;
        }
        (void)close(fd);
    }
}

static void add_ms_to_timespec(struct timespec *ts, long ms)
{
    long add_sec = ms / 1000L;
    long add_nsec = (ms % 1000L) * 1000000L;

    ts->tv_sec += add_sec;
    ts->tv_nsec += add_nsec;
    if (ts->tv_nsec >= 1000000000L) {
        ts->tv_sec += 1;
        ts->tv_nsec -= 1000000000L;
    }
}

static bool timespec_reached(const struct timespec *now, const struct timespec *deadline)
{
    if (now->tv_sec > deadline->tv_sec) {
        return true;
    }
    if (now->tv_sec == deadline->tv_sec && now->tv_nsec >= deadline->tv_nsec) {
        return true;
    }
    return false;
}

static long elapsed_ms_between(const struct timespec *start, const struct timespec *end)
{
    long sec_diff = (long)(end->tv_sec - start->tv_sec);
    long nsec_diff = end->tv_nsec - start->tv_nsec;
    long ms = sec_diff * 1000L + nsec_diff / 1000000L;
    return (ms < 0) ? 0L : ms;
}

static void sleep_poll_interval(const struct timespec *now, const struct timespec *deadline)
{
    struct timespec req;
    struct timespec rem;
    long rem_sec = (long)(deadline->tv_sec - now->tv_sec);
    long rem_nsec = deadline->tv_nsec - now->tv_nsec;

    if (rem_nsec < 0) {
        rem_sec -= 1;
        rem_nsec += 1000000000L;
    }
    if (rem_sec < 0 || (rem_sec == 0 && rem_nsec <= 0)) {
        return;
    }
    if (rem_sec > 0 || rem_nsec > LABCHECK_POLL_INTERVAL_NS) {
        req.tv_sec = 0;
        req.tv_nsec = LABCHECK_POLL_INTERVAL_NS;
    } else {
        req.tv_sec = rem_sec;
        req.tv_nsec = rem_nsec;
    }

    while (nanosleep(&req, &rem) == -1) {
        if (errno == EINTR) {
            req = rem;
        } else {
            break;
        }
    }
}

static int apply_rlimit(int resource, rlim_t val)
{
    struct rlimit rl;
    rl.rlim_cur = val;
    rl.rlim_max = val;
    return setrlimit(resource, &rl);
}

static int wait_child_with_timeout(pid_t pid,
                                   long timeout_ms,
                                   const struct timespec *t_start,
                                   int *out_status,
                                   bool *out_timed_out,
                                   long *out_elapsed_ms)
{
    struct timespec deadline = *t_start;
    int status = 0;

    add_ms_to_timespec(&deadline, timeout_ms);
    *out_timed_out = false;

    for (;;) {
        pid_t w = waitpid(pid, &status, WNOHANG);
        if (w == pid) {
            struct timespec t_end;
            if (clock_gettime(CLOCK_MONOTONIC, &t_end) == 0) {
                *out_elapsed_ms = elapsed_ms_between(t_start, &t_end);
            }
            *out_status = status;
            return 0;
        }
        if (w == -1) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }

        struct timespec now;
        if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
            (void)kill(-pid, SIGKILL);
            while (waitpid(pid, &status, 0) == -1 && errno == EINTR) {
            }
            return -1;
        }

        if (timespec_reached(&now, &deadline)) {
            *out_timed_out = true;
            if (kill(-pid, SIGKILL) != 0 && errno != ESRCH) {
                while (waitpid(pid, &status, 0) == -1 && errno == EINTR) {
                }
                return -1;
            }
            for (;;) {
                pid_t reaped = waitpid(pid, &status, 0);
                if (reaped == pid) {
                    break;
                }
                if (reaped == -1 && errno == EINTR) {
                    continue;
                }
                return -1;
            }
            struct timespec t_end;
            if (clock_gettime(CLOCK_MONOTONIC, &t_end) == 0) {
                *out_elapsed_ms = elapsed_ms_between(t_start, &t_end);
            }
            *out_status = status;
            return 0;
        }

        sleep_poll_interval(&now, &deadline);
    }
}

static int read_captured_stream(const char *path,
                                size_t limit_bytes,
                                char **out_buf,
                                size_t *out_len,
                                bool *out_truncated)
{
    struct stat lst;
    struct stat fst;
    int fd;
    size_t to_read;
    char *buf;
    size_t got = 0;
    bool truncated = false;

    *out_buf = NULL;
    *out_len = 0;
    *out_truncated = false;

    if (lstat(path, &lst) != 0 || !S_ISREG(lst.st_mode)) {
        return -1;
    }
    fd = open(path, O_RDONLY | O_NOFOLLOW);
    if (fd < 0) {
        return -1;
    }
    if (fstat(fd, &fst) != 0 || !S_ISREG(fst.st_mode) ||
        fst.st_dev != lst.st_dev || fst.st_ino != lst.st_ino ||
        fst.st_size < 0) {
        (void)close(fd);
        return -1;
    }

    if ((uint64_t)fst.st_size > (uint64_t)limit_bytes) {
        to_read = limit_bytes;
        truncated = true;
    } else {
        to_read = (size_t)fst.st_size;
    }

    buf = malloc(to_read + 1U);
    if (buf == NULL) {
        (void)close(fd);
        return -1;
    }
    if (to_read > 0 && read_exact_or_eof(fd, buf, to_read, &got) != 0) {
        free(buf);
        (void)close(fd);
        return -1;
    }
    buf[got] = '\0';

    if (!truncated && got == limit_bytes) {
        unsigned char probe;
        ssize_t extra;
        do {
            extra = read(fd, &probe, 1);
        } while (extra < 0 && errno == EINTR);
        if (extra < 0) {
            free(buf);
            (void)close(fd);
            return -1;
        }
        if (extra > 0) {
            truncated = true;
        }
    }

    if (close(fd) != 0) {
        free(buf);
        return -1;
    }

    *out_buf = buf;
    *out_len = got;
    *out_truncated = truncated;
    return 0;
}

static int capture_one_artifact(const char *work_dir,
                                const char *rel_path,
                                size_t output_limit_bytes,
                                CapturedArtifact *art,
                                bool *out_limit_exceeded)
{
    char cur_path[LABCHECK_PATH_MAX];
    const char *p = rel_path;
    struct stat lst;
    struct stat fst;
    int fd;

    memset(art, 0, sizeof(*art));
    if (strlen(rel_path) >= sizeof(art->rel_path)) {
        return -1;
    }
    memcpy(art->rel_path, rel_path, strlen(rel_path) + 1U);

    if (strlen(work_dir) >= sizeof(cur_path)) {
        return -1;
    }
    memcpy(cur_path, work_dir, strlen(work_dir) + 1U);

    /* Walk each parent directory component with lstat() to forbid symlink traversal. */
    for (;;) {
        const char *slash = strchr(p, '/');
        if (slash == NULL) {
            break;
        }
        size_t comp_len = (size_t)(slash - p);
        char comp[LABCHECK_REL_PATH_MAX];
        if (comp_len == 0 || comp_len >= sizeof(comp)) {
            return -1;
        }
        memcpy(comp, p, comp_len);
        comp[comp_len] = '\0';

        if (join_two_paths(cur_path, sizeof(cur_path), cur_path, comp) != 0) {
            return -1;
        }
        if (lstat(cur_path, &lst) != 0) {
            if (errno == ENOENT || errno == ENOTDIR) {
                return 0;
            }
            return -1;
        }
        if (S_ISLNK(lst.st_mode) || !S_ISDIR(lst.st_mode)) {
            return 0;
        }
        p = slash + 1;
    }

    if (join_two_paths(cur_path, sizeof(cur_path), cur_path, p) != 0) {
        return -1;
    }

    if (lstat(cur_path, &lst) != 0) {
        if (errno == ENOENT || errno == ENOTDIR) {
            return 0;
        }
        return -1;
    }

    art->exists = true;
    if (!S_ISREG(lst.st_mode)) {
        art->is_regular_file = false;
        return 0;
    }
    art->is_regular_file = true;

    fd = open(cur_path, O_RDONLY | O_NOFOLLOW);
    if (fd < 0) {
        if (errno == ELOOP) {
            art->is_regular_file = false;
            return 0;
        }
        return -1;
    }
    if (fstat(fd, &fst) != 0 || !S_ISREG(fst.st_mode) ||
        fst.st_dev != lst.st_dev || fst.st_ino != lst.st_ino ||
        fst.st_size < 0) {
        (void)close(fd);
        return -1;
    }

    art->size_bytes = (size_t)fst.st_size;
    if ((uint64_t)fst.st_size > (uint64_t)output_limit_bytes) {
        art->size_exceeded = true;
        *out_limit_exceeded = true;
        (void)close(fd);
        return 0;
    }

    {
        size_t expected_len = (size_t)fst.st_size;
        size_t got = 0;
        char *buf = malloc(expected_len + 1U);
        if (buf == NULL) {
            (void)close(fd);
            return -1;
        }
        if (expected_len > 0 && read_exact_or_eof(fd, buf, expected_len, &got) != 0) {
            free(buf);
            (void)close(fd);
            return -1;
        }
        if (got == output_limit_bytes) {
            unsigned char probe;
            ssize_t extra;
            do {
                extra = read(fd, &probe, 1);
            } while (extra < 0 && errno == EINTR);
            if (extra > 0) {
                free(buf);
                (void)close(fd);
                art->size_exceeded = true;
                *out_limit_exceeded = true;
                return 0;
            }
        }
        buf[got] = '\0';
        art->data = buf;
        art->data_len = got;
    }

    if (close(fd) != 0) {
        return -1;
    }
    return 0;
}

static int remove_tree_recursive(const char *path, int depth, int *first_errno)
{
    struct stat st;

    if (depth > LABCHECK_CLEANUP_MAX_DEPTH) {
        record_first_errno(first_errno, ELOOP);
        return -1;
    }
    if (lstat(path, &st) != 0) {
        if (errno == ENOENT) {
            return 0;
        }
        record_first_errno(first_errno, errno);
        return -1;
    }

    if (!S_ISDIR(st.st_mode)) {
        if (unlink(path) != 0 && errno != ENOENT) {
            record_first_errno(first_errno, errno);
            return -1;
        }
        return 0;
    }

    {
        DIR *dir = opendir(path);
        struct dirent *ent;
        int sub_rc = 0;

        if (dir == NULL) {
            if (errno == ENOENT) {
                return 0;
            }
            record_first_errno(first_errno, errno);
            return -1;
        }

        for (;;) {
            char child_path[LABCHECK_PATH_MAX + 512];
            errno = 0;
            ent = readdir(dir);
            if (ent == NULL) {
                if (errno != 0) {
                    record_first_errno(first_errno, errno);
                    sub_rc = -1;
                }
                break;
            }
            if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
                continue;
            }
            if (join_two_paths(child_path, sizeof(child_path), path, ent->d_name) != 0) {
                record_first_errno(first_errno, ENAMETOOLONG);
                sub_rc = -1;
                continue;
            }
            if (remove_tree_recursive(child_path, depth + 1, first_errno) != 0) {
                sub_rc = -1;
            }
        }

        if (closedir(dir) != 0) {
            record_first_errno(first_errno, errno);
            sub_rc = -1;
        }
        if (rmdir(path) != 0 && errno != ENOENT) {
            record_first_errno(first_errno, errno);
            sub_rc = -1;
        }
        return sub_rc;
    }
}

int process_runner_run(const ProcessRunRequest *req, ProcessRunResult *out_result)
{
    char bin_buf[LABCHECK_PATH_MAX];
    char parent_buf[LABCHECK_DIR_MAX];
    char temp_root[LABCHECK_DIR_MAX + 32];
    char capture_dir[LABCHECK_DIR_MAX + 64];
    char work_dir[LABCHECK_DIR_MAX + 64];
    char stdout_path[LABCHECK_PATH_MAX];
    char stderr_path[LABCHECK_PATH_MAX];
    long timeout_ms;
    int mem_limit_mb;
    int output_limit_bytes;
    int max_open_fds;
    uint64_t mem_limit_bytes;
    rlim_t rlim_as;
    rlim_t rlim_fsize;
    rlim_t rlim_nofile;
    rlim_t rlim_cpu;
    int stdin_fd = -1;
    int stdout_fd = -1;
    int stderr_fd = -1;
    int err_pipe[2] = {-1, -1};
    bool root_created = false;
    struct stat in_st;
    struct timespec t_start;
    pid_t pid;
    int child_errno = 0;
    size_t pipe_bytes = 0;
    int status = 0;
    bool timed_out = false;
    long elapsed_ms = 0;
    int rc = -1;
    int cleanup_errno = 0;

    if (out_result == NULL) {
        return -1;
    }
    init_process_run_result(out_result);

    if (req == NULL || req->binary_path == NULL || req->stdin_path == NULL ||
        req->temp_parent_dir == NULL) {
        out_result->infra_error = true;
        return -1;
    }
    if (req->binary_path[0] != '/' || strlen(req->binary_path) >= sizeof(bin_buf)) {
        out_result->infra_error = true;
        return -1;
    }
    if (req->stdin_path[0] == '\0' || strlen(req->stdin_path) >= LABCHECK_PATH_MAX) {
        out_result->infra_error = true;
        return -1;
    }
    if (req->temp_parent_dir[0] == '\0' || strlen(req->temp_parent_dir) >= sizeof(parent_buf)) {
        out_result->infra_error = true;
        return -1;
    }
    if (req->artifact_count < 0 || req->artifact_count > LABCHECK_MAX_FILE_CHECKS) {
        out_result->infra_error = true;
        return -1;
    }
    for (int i = 0; i < req->artifact_count; i++) {
        if (!is_safe_rel_path(req->artifact_rel_paths[i])) {
            out_result->infra_error = true;
            return -1;
        }
    }

    memcpy(bin_buf, req->binary_path, strlen(req->binary_path) + 1U);
    memcpy(parent_buf, req->temp_parent_dir, strlen(req->temp_parent_dir) + 1U);

    timeout_ms = (req->limits.timeout_ms > 0) ? (long)req->limits.timeout_ms
                                              : (long)LABCHECK_DEFAULT_TIMEOUT_MS;
    mem_limit_mb = (req->limits.memory_limit_mb > 0) ? req->limits.memory_limit_mb
                                                     : LABCHECK_DEFAULT_MEM_LIMIT_MB;
    output_limit_bytes = (req->limits.output_limit_bytes > 0)
                             ? req->limits.output_limit_bytes
                             : LABCHECK_DEFAULT_OUTPUT_LIMIT_BYTES;
    max_open_fds = (req->limits.max_open_fds > 0) ? req->limits.max_open_fds
                                                  : LABCHECK_DEFAULT_MAX_OPEN_FDS;

    if ((uint64_t)mem_limit_mb > UINT64_MAX / (1024ULL * 1024ULL)) {
        out_result->infra_error = true;
        return -1;
    }
    mem_limit_bytes = (uint64_t)mem_limit_mb * 1024ULL * 1024ULL;
    rlim_as = (rlim_t)mem_limit_bytes;
    rlim_fsize = (rlim_t)((uint64_t)output_limit_bytes + 1ULL);
    rlim_nofile = (rlim_t)max_open_fds;
    rlim_cpu = (rlim_t)((timeout_ms + 999L) / 1000L + 1L);

    stdin_fd = open(req->stdin_path, O_RDONLY);
    if (stdin_fd < 0) {
        out_result->infra_error = true;
        return -1;
    }
    if (fstat(stdin_fd, &in_st) != 0 || S_ISDIR(in_st.st_mode)) {
        out_result->infra_error = true;
        goto cleanup;
    }

    if (join_two_paths(temp_root, sizeof(temp_root), parent_buf, "labcheck_XXXXXX") != 0) {
        out_result->infra_error = true;
        goto cleanup;
    }
    if (mkdtemp(temp_root) == NULL) {
        out_result->infra_error = true;
        goto cleanup;
    }
    root_created = true;

    if (join_two_paths(capture_dir, sizeof(capture_dir), temp_root, "capture") != 0 ||
        join_two_paths(work_dir, sizeof(work_dir), temp_root, "work") != 0 ||
        join_two_paths(stdout_path, sizeof(stdout_path), capture_dir, "stdout.txt") != 0 ||
        join_two_paths(stderr_path, sizeof(stderr_path), capture_dir, "stderr.txt") != 0) {
        out_result->infra_error = true;
        goto cleanup;
    }

    if (mkdir(capture_dir, 0700) != 0 || mkdir(work_dir, 0700) != 0) {
        out_result->infra_error = true;
        goto cleanup;
    }

    stdout_fd = open(stdout_path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (stdout_fd < 0) {
        out_result->infra_error = true;
        goto cleanup;
    }
    stderr_fd = open(stderr_path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (stderr_fd < 0) {
        out_result->infra_error = true;
        goto cleanup;
    }

    if (pipe(err_pipe) != 0) {
        out_result->infra_error = true;
        goto cleanup;
    }
    if (fcntl(err_pipe[0], F_SETFD, FD_CLOEXEC) != 0 ||
        fcntl(err_pipe[1], F_SETFD, FD_CLOEXEC) != 0) {
        out_result->infra_error = true;
        goto cleanup;
    }

    if (clock_gettime(CLOCK_MONOTONIC, &t_start) != 0) {
        out_result->infra_error = true;
        goto cleanup;
    }

    pid = fork();
    if (pid < 0) {
        out_result->infra_error = true;
        goto cleanup;
    }

    if (pid == 0) {
        char *const argv[] = { bin_buf, NULL };
        const char *fail_msg = NULL;

        (void)close(err_pipe[0]);
        if (setpgid(0, 0) != 0) {
            int e = errno;
            (void)write_all_fd(err_pipe[1], &e, sizeof(e));
            _exit(126);
        }

        while (dup2(stdin_fd, STDIN_FILENO) == -1) {
            if (errno != EINTR) {
                int e = errno;
                (void)write_all_fd(err_pipe[1], &e, sizeof(e));
                _exit(126);
            }
        }
        while (dup2(stdout_fd, STDOUT_FILENO) == -1) {
            if (errno != EINTR) {
                int e = errno;
                (void)write_all_fd(err_pipe[1], &e, sizeof(e));
                _exit(126);
            }
        }
        while (dup2(stderr_fd, STDERR_FILENO) == -1) {
            if (errno != EINTR) {
                int e = errno;
                (void)write_all_fd(err_pipe[1], &e, sizeof(e));
                _exit(126);
            }
        }

        if (chdir(work_dir) != 0) {
            int e = errno;
            fail_msg = "labcheck: child chdir failed\n";
            (void)write_all_fd(STDERR_FILENO, fail_msg, strlen(fail_msg));
            (void)write_all_fd(err_pipe[1], &e, sizeof(e));
            _exit(126);
        }

        close_inherited_fds_except(err_pipe[1]);

        if (apply_rlimit(RLIMIT_AS, rlim_as) != 0 ||
            apply_rlimit(RLIMIT_FSIZE, rlim_fsize) != 0 ||
            apply_rlimit(RLIMIT_NOFILE, rlim_nofile) != 0 ||
            apply_rlimit(RLIMIT_CORE, 0) != 0 ||
            apply_rlimit(RLIMIT_CPU, rlim_cpu) != 0) {
            int e = errno;
            fail_msg = "labcheck: child setrlimit failed\n";
            (void)write_all_fd(STDERR_FILENO, fail_msg, strlen(fail_msg));
            (void)write_all_fd(err_pipe[1], &e, sizeof(e));
            _exit(126);
        }

        (void)execv(bin_buf, argv);
        {
            int e = errno;
            const char *prefix = "labcheck: execv failed: ";
            const char *err_str = strerror(e);
            (void)write_all_fd(STDERR_FILENO, prefix, strlen(prefix));
            (void)write_all_fd(STDERR_FILENO, err_str, strlen(err_str));
            (void)write_all_fd(STDERR_FILENO, "\n", 1U);
            (void)write_all_fd(err_pipe[1], &e, sizeof(e));
        }
        _exit(127);
    }

    (void)close(err_pipe[1]);
    err_pipe[1] = -1;
    (void)close(stdin_fd);
    stdin_fd = -1;
    (void)close(stdout_fd);
    stdout_fd = -1;
    (void)close(stderr_fd);
    stderr_fd = -1;

    if (setpgid(pid, pid) != 0) {
        if (errno != EACCES && errno != ESRCH) {
            (void)kill(-pid, SIGKILL);
            while (waitpid(pid, &status, 0) == -1 && errno == EINTR) {
            }
            out_result->infra_error = true;
            goto cleanup;
        }
    }

    if (read_exact_or_eof(err_pipe[0], &child_errno, sizeof(child_errno), &pipe_bytes) != 0) {
        (void)kill(-pid, SIGKILL);
        while (waitpid(pid, &status, 0) == -1 && errno == EINTR) {
        }
        out_result->infra_error = true;
        goto cleanup;
    }
    (void)close(err_pipe[0]);
    err_pipe[0] = -1;

    if (pipe_bytes > 0) {
        while (waitpid(pid, &status, 0) == -1 && errno == EINTR) {
        }
        out_result->infra_error = true;
        out_result->exited_normally = false;
        out_result->exit_code = -1;
        (void)read_captured_stream(stderr_path, (size_t)output_limit_bytes,
                                   &out_result->stderr_data,
                                   &out_result->stderr_len,
                                   &out_result->stderr_truncated);
        goto cleanup;
    }

    if (wait_child_with_timeout(pid, timeout_ms, &t_start, &status, &timed_out, &elapsed_ms) != 0) {
        out_result->infra_error = true;
        goto cleanup;
    }

    out_result->elapsed_ms = elapsed_ms;
    out_result->timed_out = timed_out;

    if (timed_out) {
        out_result->exited_normally = false;
        out_result->exit_code = -1;
        out_result->term_signal = WIFSIGNALED(status) ? WTERMSIG(status) : SIGKILL;
    } else if (WIFEXITED(status)) {
        out_result->exited_normally = true;
        out_result->exit_code = WEXITSTATUS(status);
        out_result->term_signal = 0;
    } else if (WIFSIGNALED(status)) {
        out_result->exited_normally = false;
        out_result->exit_code = -1;
        out_result->term_signal = WTERMSIG(status);
        if (out_result->term_signal == SIGXCPU) {
            out_result->timed_out = true;
        } else if (out_result->term_signal == SIGXFSZ) {
            out_result->output_limit_exceeded = true;
        }
    } else {
        out_result->infra_error = true;
        goto cleanup;
    }

    if (read_captured_stream(stdout_path, (size_t)output_limit_bytes,
                             &out_result->stdout_data,
                             &out_result->stdout_len,
                             &out_result->stdout_truncated) != 0) {
        out_result->infra_error = true;
        goto cleanup;
    }
    if (read_captured_stream(stderr_path, (size_t)output_limit_bytes,
                             &out_result->stderr_data,
                             &out_result->stderr_len,
                             &out_result->stderr_truncated) != 0) {
        out_result->infra_error = true;
        goto cleanup;
    }
    if (out_result->stdout_truncated || out_result->stderr_truncated) {
        out_result->output_limit_exceeded = true;
    }

    out_result->artifact_count = req->artifact_count;
    for (int i = 0; i < req->artifact_count; i++) {
        bool art_oversized = false;
        if (capture_one_artifact(work_dir, req->artifact_rel_paths[i],
                                 (size_t)output_limit_bytes,
                                 &out_result->artifacts[i],
                                 &art_oversized) != 0) {
            out_result->infra_error = true;
            goto cleanup;
        }
        if (art_oversized) {
            out_result->output_limit_exceeded = true;
        }
    }

    rc = 0;

cleanup:
    if (stdin_fd >= 0) {
        (void)close(stdin_fd);
    }
    if (stdout_fd >= 0) {
        (void)close(stdout_fd);
    }
    if (stderr_fd >= 0) {
        (void)close(stderr_fd);
    }
    if (err_pipe[0] >= 0) {
        (void)close(err_pipe[0]);
    }
    if (err_pipe[1] >= 0) {
        (void)close(err_pipe[1]);
    }
    if (root_created) {
        if (remove_tree_recursive(temp_root, 0, &cleanup_errno) != 0) {
            out_result->infra_error = true;
            rc = -1;
        }
    }
    return rc;
}

void process_run_result_free(ProcessRunResult *result)
{
    if (result == NULL) {
        return;
    }
    free(result->stdout_data);
    free(result->stderr_data);
    for (int i = 0; i < LABCHECK_MAX_FILE_CHECKS; i++) {
        free(result->artifacts[i].data);
    }
    init_process_run_result(result);
}
```

## `src/storage.c` (873 lines)

```c
#include "storage.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef O_NOFOLLOW
#define O_NOFOLLOW 0
#endif

static void set_msg(char *buf, size_t buf_size, const char *fmt, ...)
{
    va_list ap;

    if (buf == NULL || buf_size == 0) {
        return;
    }
    va_start(ap, fmt);
    (void)vsnprintf(buf, buf_size, fmt, ap);
    va_end(ap);
}

static bool is_valid_challenge_id(const char *id)
{
    size_t len;

    if (id == NULL || id[0] == '\0') {
        return false;
    }
    len = strlen(id);
    if (len >= LABCHECK_ID_MAX) {
        return false;
    }
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)id[i];
        if (!isalnum(c) && c != '-' && c != '_') {
            return false;
        }
    }
    return true;
}

static bool is_safe_rel_path(const char *rel_path)
{
    size_t len;
    size_t seg_start = 0;

    if (rel_path == NULL || rel_path[0] == '\0') {
        return false;
    }
    len = strlen(rel_path);
    if (len >= LABCHECK_REL_PATH_MAX) {
        return false;
    }
    if (rel_path[0] == '/' || rel_path[len - 1U] == '/') {
        return false;
    }

    for (size_t i = 0; i <= len; i++) {
        unsigned char c = (unsigned char)rel_path[i];
        if (c != '\0' && (c < 0x20U || c == 0x7fU)) {
            return false;
        }
        if (c == '/' || c == '\0') {
            size_t seg_len = i - seg_start;
            if (seg_len == 0) {
                return false;
            }
            if (seg_len == 1 && rel_path[seg_start] == '.') {
                return false;
            }
            if (seg_len == 2 && rel_path[seg_start] == '.' &&
                rel_path[seg_start + 1U] == '.') {
                return false;
            }
            seg_start = i + 1U;
        }
    }
    return true;
}

static bool has_control_chars(const char *s)
{
    if (s == NULL) {
        return true;
    }
    for (size_t i = 0; s[i] != '\0'; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x20U || c == 0x7fU) {
            return true;
        }
    }
    return false;
}

static int join_two_paths(char *dst, size_t dst_size, const char *base, const char *leaf)
{
    size_t blen;
    size_t llen;
    bool has_slash;
    size_t need;

    if (dst == NULL || dst_size == 0 || base == NULL || leaf == NULL) {
        return -1;
    }
    blen = strlen(base);
    llen = strlen(leaf);
    has_slash = (blen > 0 && base[blen - 1U] == '/');
    need = blen + (has_slash ? 0U : 1U) + llen + 1U;
    if (need > dst_size) {
        return -1;
    }
    memcpy(dst, base, blen);
    if (!has_slash) {
        dst[blen++] = '/';
    }
    memcpy(dst + blen, leaf, llen + 1U);
    return 0;
}

static int ensure_dir_no_symlink(const char *path,
                                 char *err_buf,
                                 size_t err_buf_size)
{
    struct stat st;

    if (lstat(path, &st) == 0) {
        if (S_ISLNK(st.st_mode)) {
            set_msg(err_buf, err_buf_size,
                    "Refusing symlink storage directory: %s", path);
            return -1;
        }
        if (!S_ISDIR(st.st_mode)) {
            set_msg(err_buf, err_buf_size,
                    "Storage path exists but is not a directory: %s", path);
            return -1;
        }
        return 0;
    }

    if (errno != ENOENT) {
        set_msg(err_buf, err_buf_size,
                "Failed to inspect storage directory '%s': %s",
                path, strerror(errno));
        return -1;
    }

    if (mkdir(path, 0700) != 0) {
        if (errno == EEXIST) {
            if (lstat(path, &st) == 0 && !S_ISLNK(st.st_mode) && S_ISDIR(st.st_mode)) {
                return 0;
            }
        }
        set_msg(err_buf, err_buf_size,
                "Failed to create storage directory '%s': %s",
                path, strerror(errno));
        return -1;
    }
    return 0;
}

static const char *attempt_status_to_tsv_str(AttemptStatus status)
{
    switch (status) {
        case ATTEMPT_COMPILE_ERROR:
            return "COMPILE_ERROR";
        case ATTEMPT_ACCEPTED:
            return "ACCEPTED";
        case ATTEMPT_PARTIAL:
            return "PARTIAL";
        case ATTEMPT_FAILED:
            return "FAILED";
        default:
            return NULL;
    }
}

static int parse_attempt_status_str(const char *s, AttemptStatus *out_status)
{
    if (s == NULL || out_status == NULL) {
        return -1;
    }
    if (strcmp(s, "COMPILE_ERROR") == 0) {
        *out_status = ATTEMPT_COMPILE_ERROR;
        return 0;
    }
    if (strcmp(s, "ACCEPTED") == 0) {
        *out_status = ATTEMPT_ACCEPTED;
        return 0;
    }
    if (strcmp(s, "PARTIAL") == 0) {
        *out_status = ATTEMPT_PARTIAL;
        return 0;
    }
    if (strcmp(s, "FAILED") == 0) {
        *out_status = ATTEMPT_FAILED;
        return 0;
    }
    return -1;
}

static int parse_fixed_digits(const char *s, int count, int *out_val)
{
    int v = 0;

    for (int i = 0; i < count; i++) {
        if (!isdigit((unsigned char)s[i])) {
            return -1;
        }
        v = v * 10 + (s[i] - '0');
    }
    *out_val = v;
    return 0;
}

static bool is_leap_year(int year)
{
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

static int days_in_month(int year, int month)
{
    static const int days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (month < 1 || month > 12) {
        return 0;
    }
    if (month == 2 && is_leap_year(year)) {
        return 29;
    }
    return days[month - 1];
}

static int parse_utc_iso8601(const char *s, time_t *out_ts)
{
    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int min = 0;
    int sec = 0;
    int64_t y;
    int64_t era;
    int64_t yoe;
    int64_t doy;
    int64_t doe;
    int64_t days;
    int64_t total_sec;

    if (s == NULL || strlen(s) != 20U) {
        return -1;
    }
    if (s[4] != '-' || s[7] != '-' || s[10] != 'T' ||
        s[13] != ':' || s[16] != ':' || s[19] != 'Z') {
        return -1;
    }
    if (parse_fixed_digits(s + 0, 4, &year) != 0 ||
        parse_fixed_digits(s + 5, 2, &month) != 0 ||
        parse_fixed_digits(s + 8, 2, &day) != 0 ||
        parse_fixed_digits(s + 11, 2, &hour) != 0 ||
        parse_fixed_digits(s + 14, 2, &min) != 0 ||
        parse_fixed_digits(s + 17, 2, &sec) != 0) {
        return -1;
    }
    if (year < 1970 || month < 1 || month > 12 ||
        day < 1 || day > days_in_month(year, month) ||
        hour < 0 || hour > 23 || min < 0 || min > 59 || sec < 0 || sec > 59) {
        return -1;
    }

    y = (int64_t)year - ((month <= 2) ? 1 : 0);
    era = (y >= 0 ? y : y - 399) / 400;
    yoe = y - era * 400;
    doy = (153 * ((int64_t)month + (month > 2 ? -3 : 9)) + 2) / 5 + (int64_t)day - 1;
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    days = era * 146097 + doe - 719468;
    total_sec = days * 86400 + (int64_t)hour * 3600 + (int64_t)min * 60 + (int64_t)sec;
    if (total_sec < 0) {
        return -1;
    }
    *out_ts = (time_t)total_sec;
    return 0;
}

static int parse_strict_int(const char *s, int min_val, int max_val, int *out_val)
{
    char *end = NULL;
    long v;

    if (s == NULL || s[0] == '\0' || isspace((unsigned char)s[0])) {
        return -1;
    }
    errno = 0;
    v = strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0') {
        return -1;
    }
    if (v < (long)min_val || v > (long)max_val) {
        return -1;
    }
    *out_val = (int)v;
    return 0;
}

static int parse_strict_nonneg_double(const char *s, double max_val, double *out_val)
{
    char *end = NULL;
    const char *p = s;
    double v;

    if (s == NULL || s[0] == '\0' || isspace((unsigned char)s[0])) {
        return -1;
    }
    if (*p == '+' || *p == '-') {
        p++;
    }
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
        return -1;
    }
    errno = 0;
    v = strtod(s, &end);
    if (errno != 0 || end == s || *end != '\0') {
        return -1;
    }
    if (!isfinite(v) || v < 0.0 || v > max_val) {
        return -1;
    }
    *out_val = v;
    return 0;
}

static int write_all_fd(int fd, const void *buf, size_t len)
{
    const unsigned char *p = (const unsigned char *)buf;
    size_t remaining = len;

    while (remaining > 0) {
        ssize_t n = write(fd, p, remaining);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        p += (size_t)n;
        remaining -= (size_t)n;
    }
    return 0;
}

int storage_init_dirs(const char *user_data_dir,
                      char *err_buf,
                      size_t err_buf_size)
{
    char root_buf[LABCHECK_DIR_MAX];
    char sub_dir[LABCHECK_DIR_MAX + 32];
    char build_dir[LABCHECK_DIR_MAX + 32];

    if (err_buf != NULL && err_buf_size > 0) {
        err_buf[0] = '\0';
    }
    if (user_data_dir == NULL || user_data_dir[0] == '\0' ||
        has_control_chars(user_data_dir) ||
        strlen(user_data_dir) >= sizeof(root_buf)) {
        set_msg(err_buf, err_buf_size, "Invalid user_data_dir");
        return -1;
    }
    memcpy(root_buf, user_data_dir, strlen(user_data_dir) + 1U);

    if (ensure_dir_no_symlink(root_buf, err_buf, err_buf_size) != 0) {
        return -1;
    }
    if (join_two_paths(sub_dir, sizeof(sub_dir), root_buf, "submissions") != 0 ||
        join_two_paths(build_dir, sizeof(build_dir), root_buf, "build") != 0) {
        set_msg(err_buf, err_buf_size, "Storage directory path overflow");
        return -1;
    }
    if (ensure_dir_no_symlink(sub_dir, err_buf, err_buf_size) != 0 ||
        ensure_dir_no_symlink(build_dir, err_buf, err_buf_size) != 0) {
        return -1;
    }
    return 0;
}

int storage_build_submission_path(const char *user_data_dir,
                                  const char *challenge_id,
                                  char *out_abs_path,
                                  size_t abs_path_size,
                                  char *out_rel_path,
                                  size_t rel_path_size)
{
    char root_buf[LABCHECK_DIR_MAX];
    char id_buf[LABCHECK_ID_MAX];
    char abs_tmp[LABCHECK_DIR_MAX + LABCHECK_ID_MAX + 32];
    char rel_tmp[LABCHECK_ID_MAX + 32];
    int n_abs;
    int n_rel;
    size_t root_len;

    if (user_data_dir == NULL || user_data_dir[0] == '\0' ||
        has_control_chars(user_data_dir) ||
        strlen(user_data_dir) >= sizeof(root_buf)) {
        return -1;
    }
    if (!is_valid_challenge_id(challenge_id) || out_abs_path == NULL || abs_path_size == 0) {
        return -1;
    }
    if (out_rel_path != NULL && rel_path_size == 0) {
        return -1;
    }

    memcpy(root_buf, user_data_dir, strlen(user_data_dir) + 1U);
    memcpy(id_buf, challenge_id, strlen(challenge_id) + 1U);

    root_len = strlen(root_buf);
    if (root_len > 0 && root_buf[root_len - 1U] == '/') {
        n_abs = snprintf(abs_tmp, sizeof(abs_tmp), "%ssubmissions/%s.c", root_buf, id_buf);
    } else {
        n_abs = snprintf(abs_tmp, sizeof(abs_tmp), "%s/submissions/%s.c", root_buf, id_buf);
    }
    if (n_abs < 0 || (size_t)n_abs >= sizeof(abs_tmp) ||
        (size_t)n_abs >= LABCHECK_PATH_MAX || (size_t)n_abs >= abs_path_size) {
        return -1;
    }

    n_rel = snprintf(rel_tmp, sizeof(rel_tmp), "submissions/%s.c", id_buf);
    if (n_rel < 0 || (size_t)n_rel >= sizeof(rel_tmp) ||
        (size_t)n_rel >= LABCHECK_REL_PATH_MAX) {
        return -1;
    }
    if (out_rel_path != NULL) {
        if ((size_t)n_rel >= rel_path_size) {
            return -1;
        }
        memcpy(out_rel_path, rel_tmp, (size_t)n_rel + 1U);
    }

    memcpy(out_abs_path, abs_tmp, (size_t)n_abs + 1U);
    return 0;
}

int storage_build_binary_path(const char *user_data_dir,
                              const char *challenge_id,
                              char *out_abs_path,
                              size_t abs_path_size)
{
    char root_buf[LABCHECK_DIR_MAX];
    char id_buf[LABCHECK_ID_MAX];
    char abs_tmp[LABCHECK_DIR_MAX + LABCHECK_ID_MAX + 32];
    int n_abs;
    size_t root_len;

    if (user_data_dir == NULL || user_data_dir[0] == '\0' ||
        has_control_chars(user_data_dir) ||
        strlen(user_data_dir) >= sizeof(root_buf)) {
        return -1;
    }
    if (!is_valid_challenge_id(challenge_id) || out_abs_path == NULL || abs_path_size == 0) {
        return -1;
    }

    memcpy(root_buf, user_data_dir, strlen(user_data_dir) + 1U);
    memcpy(id_buf, challenge_id, strlen(challenge_id) + 1U);

    root_len = strlen(root_buf);
    if (root_len > 0 && root_buf[root_len - 1U] == '/') {
        n_abs = snprintf(abs_tmp, sizeof(abs_tmp), "%sbuild/%s", root_buf, id_buf);
    } else {
        n_abs = snprintf(abs_tmp, sizeof(abs_tmp), "%s/build/%s", root_buf, id_buf);
    }
    if (n_abs < 0 || (size_t)n_abs >= sizeof(abs_tmp) ||
        (size_t)n_abs >= LABCHECK_PATH_MAX || (size_t)n_abs >= abs_path_size) {
        return -1;
    }

    memcpy(out_abs_path, abs_tmp, (size_t)n_abs + 1U);
    return 0;
}

int storage_append_attempt(const char *attempts_tsv_path,
                           const AttemptRecord *record,
                           char *err_buf,
                           size_t err_buf_size)
{
    const char *status_str;
    struct tm tm_utc;
    char ts_buf[32];
    char line[LABCHECK_TSV_LINE_MAX];
    double marks;
    int written;
    struct stat lst;
    struct stat fst;
    int fd;

    if (err_buf != NULL && err_buf_size > 0) {
        err_buf[0] = '\0';
    }
    if (attempts_tsv_path == NULL || attempts_tsv_path[0] == '\0' ||
        has_control_chars(attempts_tsv_path) ||
        strlen(attempts_tsv_path) >= LABCHECK_PATH_MAX || record == NULL) {
        set_msg(err_buf, err_buf_size, "Invalid storage append arguments");
        return -1;
    }

    if (!is_valid_challenge_id(record->challenge_id)) {
        set_msg(err_buf, err_buf_size, "Invalid challenge_id in attempt record");
        return -1;
    }
    if (record->attempt_no < 1 || record->timestamp < 0) {
        set_msg(err_buf, err_buf_size, "Invalid attempt_no or timestamp");
        return -1;
    }

    status_str = attempt_status_to_tsv_str(record->status);
    if (status_str == NULL) {
        set_msg(err_buf, err_buf_size,
                "Refusing to persist non-student or invalid attempt status");
        return -1;
    }

    if (record->total_tests < 1 || record->passed_tests < 0 ||
        record->passed_tests > record->total_tests || record->max_marks < 1 ||
        !isfinite(record->earned_marks) || record->earned_marks < 0.0 ||
        record->earned_marks > (double)record->max_marks) {
        set_msg(err_buf, err_buf_size, "Invalid test counts or marks in attempt record");
        return -1;
    }
    if (record->status == ATTEMPT_COMPILE_ERROR &&
        (record->passed_tests != 0 || record->earned_marks != 0.0)) {
        set_msg(err_buf, err_buf_size,
                "Compile error attempt must have zero passed tests and zero marks");
        return -1;
    }
    if (!is_safe_rel_path(record->source_rel_path)) {
        set_msg(err_buf, err_buf_size, "Invalid relative source_rel_path");
        return -1;
    }

    if (gmtime_r(&record->timestamp, &tm_utc) == NULL) {
        set_msg(err_buf, err_buf_size, "Failed to convert timestamp to UTC");
        return -1;
    }
    if (tm_utc.tm_year + 1900 < 1970) {
        set_msg(err_buf, err_buf_size, "Timestamp year before 1970 unsupported");
        return -1;
    }
    written = snprintf(ts_buf, sizeof(ts_buf), "%04d-%02d-%02dT%02d:%02d:%02dZ",
                       tm_utc.tm_year + 1900, tm_utc.tm_mon + 1, tm_utc.tm_mday,
                       tm_utc.tm_hour, tm_utc.tm_min, tm_utc.tm_sec);
    if (written != 20) {
        set_msg(err_buf, err_buf_size, "Failed to format UTC timestamp");
        return -1;
    }

    marks = (record->earned_marks == 0.0) ? 0.0 : record->earned_marks;
    written = snprintf(line, sizeof(line),
                       "%s\t%s\t%d\t%s\t%d\t%d\t%.2f\t%d\t%s\n",
                       ts_buf,
                       record->challenge_id,
                       record->attempt_no,
                       status_str,
                       record->passed_tests,
                       record->total_tests,
                       marks,
                       record->max_marks,
                       record->source_rel_path);
    if (written <= 0 || (size_t)written >= sizeof(line)) {
        set_msg(err_buf, err_buf_size, "Attempt TSV record exceeds maximum line length");
        return -1;
    }

    if (lstat(attempts_tsv_path, &lst) == 0) {
        if (!S_ISREG(lst.st_mode)) {
            set_msg(err_buf, err_buf_size,
                    "Refusing non-regular or symlink attempts.tsv");
            return -1;
        }
    } else if (errno != ENOENT) {
        set_msg(err_buf, err_buf_size,
                "Failed to inspect attempts.tsv: %s", strerror(errno));
        return -1;
    }

    fd = open(attempts_tsv_path, O_WRONLY | O_CREAT | O_APPEND | O_NOFOLLOW, 0600);
    if (fd < 0) {
        set_msg(err_buf, err_buf_size,
                "Failed to open attempts.tsv for append: %s", strerror(errno));
        return -1;
    }
    if (fstat(fd, &fst) != 0 || !S_ISREG(fst.st_mode)) {
        (void)close(fd);
        set_msg(err_buf, err_buf_size, "Opened attempts.tsv is not a regular file");
        return -1;
    }
    if (write_all_fd(fd, line, (size_t)written) != 0) {
        int saved = errno;
        (void)close(fd);
        set_msg(err_buf, err_buf_size,
                "Failed to write to attempts.tsv: %s", strerror(saved));
        return -1;
    }
    if (close(fd) != 0) {
        set_msg(err_buf, err_buf_size,
                "Failed to close attempts.tsv: %s", strerror(errno));
        return -1;
    }
    return 0;
}

static int parse_tsv_record(char *line, AttemptRecord *out_rec)
{
    char *fields[9];
    size_t len = strlen(line);
    size_t field_idx = 0;
    char *cur = line;

    if (len > 0 && line[len - 1U] == '\n') {
        line[--len] = '\0';
    }
    if (len == 0) {
        return -1;
    }

    for (size_t i = 0; i <= len; i++) {
        if (i == len || line[i] == '\t') {
            if (field_idx >= 9U) {
                return -1;
            }
            line[i] = '\0';
            fields[field_idx++] = cur;
            cur = line + i + 1U;
        } else if ((unsigned char)line[i] < 0x20U || (unsigned char)line[i] == 0x7fU) {
            return -1;
        }
    }
    if (field_idx != 9U) {
        return -1;
    }
    for (int f = 0; f < 9; f++) {
        if (fields[f][0] == '\0') {
            return -1;
        }
    }

    memset(out_rec, 0, sizeof(*out_rec));

    if (parse_utc_iso8601(fields[0], &out_rec->timestamp) != 0) {
        return -1;
    }
    if (!is_valid_challenge_id(fields[1])) {
        return -1;
    }
    memcpy(out_rec->challenge_id, fields[1], strlen(fields[1]) + 1U);

    if (parse_strict_int(fields[2], 1, 1000000000, &out_rec->attempt_no) != 0) {
        return -1;
    }
    if (parse_attempt_status_str(fields[3], &out_rec->status) != 0) {
        return -1;
    }
    if (parse_strict_int(fields[5], 1, 1000000, &out_rec->total_tests) != 0) {
        return -1;
    }
    if (parse_strict_int(fields[4], 0, out_rec->total_tests, &out_rec->passed_tests) != 0) {
        return -1;
    }
    if (parse_strict_int(fields[7], 1, 1000000, &out_rec->max_marks) != 0) {
        return -1;
    }
    if (parse_strict_nonneg_double(fields[6], (double)out_rec->max_marks,
                                   &out_rec->earned_marks) != 0) {
        return -1;
    }
    if (out_rec->status == ATTEMPT_COMPILE_ERROR &&
        (out_rec->passed_tests != 0 || out_rec->earned_marks != 0.0)) {
        return -1;
    }
    if (!is_safe_rel_path(fields[8])) {
        return -1;
    }
    memcpy(out_rec->source_rel_path, fields[8], strlen(fields[8]) + 1U);
    return 0;
}

static int find_or_add_progress_slot(ProgressSummary *summary,
                                     const char *challenge_id,
                                     size_t *out_idx)
{
    for (size_t i = 0; i < summary->count; i++) {
        if (strcmp(summary->items[i].challenge_id, challenge_id) == 0) {
            *out_idx = i;
            return 0;
        }
    }
    if (summary->count >= LABCHECK_MAX_CHALLENGES) {
        return -1;
    }
    *out_idx = summary->count;
    summary->count++;
    memset(&summary->items[*out_idx], 0, sizeof(summary->items[*out_idx]));
    memcpy(summary->items[*out_idx].challenge_id, challenge_id, strlen(challenge_id) + 1U);
    return 0;
}

int storage_load_progress(const char *attempts_tsv_path,
                          const ChallengeList *challenges,
                          ProgressSummary *out_summary,
                          char *warn_buf,
                          size_t warn_buf_size)
{
    struct stat lst;
    struct stat fst;
    int fd;
    FILE *fp;
    int max_attempt_nos[LABCHECK_MAX_CHALLENGES];
    char line[LABCHECK_TSV_LINE_MAX];

    (void)challenges;

    if (warn_buf != NULL && warn_buf_size > 0) {
        warn_buf[0] = '\0';
    }
    if (out_summary == NULL) {
        return -1;
    }
    memset(out_summary, 0, sizeof(*out_summary));
    for (int i = 0; i < LABCHECK_MAX_CHALLENGES; i++) {
        max_attempt_nos[i] = 0;
    }

    if (attempts_tsv_path == NULL || attempts_tsv_path[0] == '\0' ||
        has_control_chars(attempts_tsv_path) ||
        strlen(attempts_tsv_path) >= LABCHECK_PATH_MAX) {
        set_msg(warn_buf, warn_buf_size, "Invalid attempts_tsv_path");
        return -1;
    }

    if (lstat(attempts_tsv_path, &lst) != 0) {
        if (errno == ENOENT) {
            return 0;
        }
        set_msg(warn_buf, warn_buf_size,
                "Failed to inspect attempts.tsv: %s", strerror(errno));
        return -1;
    }
    if (!S_ISREG(lst.st_mode)) {
        set_msg(warn_buf, warn_buf_size,
                "Refusing symlink or non-regular attempts.tsv");
        return -1;
    }

    fd = open(attempts_tsv_path, O_RDONLY | O_NOFOLLOW);
    if (fd < 0) {
        set_msg(warn_buf, warn_buf_size,
                "Failed to open attempts.tsv: %s", strerror(errno));
        return -1;
    }
    if (fstat(fd, &fst) != 0 || !S_ISREG(fst.st_mode) ||
        fst.st_dev != lst.st_dev || fst.st_ino != lst.st_ino) {
        (void)close(fd);
        set_msg(warn_buf, warn_buf_size,
                "attempts.tsv changed or is not a regular file");
        return -1;
    }

    fp = fdopen(fd, "r");
    if (fp == NULL) {
        (void)close(fd);
        set_msg(warn_buf, warn_buf_size, "fdopen failed for attempts.tsv");
        return -1;
    }

    while (fgets(line, sizeof(line), fp) != NULL) {
        size_t len = strlen(line);
        AttemptRecord rec;
        size_t slot = 0;
        ChallengeProgress *cp;

        if (len == sizeof(line) - 1U && line[len - 1U] != '\n') {
            int ch;
            while ((ch = fgetc(fp)) != EOF && ch != '\n') {
            }
            out_summary->skipped_corrupt_lines++;
            continue;
        }

        if (parse_tsv_record(line, &rec) != 0) {
            out_summary->skipped_corrupt_lines++;
            continue;
        }

        if (find_or_add_progress_slot(out_summary, rec.challenge_id, &slot) != 0) {
            (void)fclose(fp);
            set_msg(warn_buf, warn_buf_size,
                    "Too many distinct challenges in attempts.tsv (max %d)",
                    LABCHECK_MAX_CHALLENGES);
            return -1;
        }

        cp = &out_summary->items[slot];
        cp->attempt_count++;
        if (rec.status == ATTEMPT_ACCEPTED) {
            cp->ever_accepted = true;
        }
        if (cp->attempt_count == 1 || rec.earned_marks > cp->best_marks) {
            cp->best_marks = rec.earned_marks;
        }
        if (!cp->has_latest || rec.attempt_no >= max_attempt_nos[slot]) {
            max_attempt_nos[slot] = rec.attempt_no;
            cp->has_latest = true;
            cp->latest_status = rec.status;
            cp->latest_marks = rec.earned_marks;
            cp->latest_passed_tests = rec.passed_tests;
            cp->latest_total_tests = rec.total_tests;
            cp->latest_timestamp = rec.timestamp;
        }
    }

    if (ferror(fp)) {
        (void)fclose(fp);
        set_msg(warn_buf, warn_buf_size, "Read error while parsing attempts.tsv");
        return -1;
    }
    if (fclose(fp) != 0) {
        set_msg(warn_buf, warn_buf_size, "Failed to close attempts.tsv");
        return -1;
    }

    if (out_summary->skipped_corrupt_lines > 0) {
        if (warn_buf != NULL && warn_buf_size > 0) {
            set_msg(warn_buf, warn_buf_size,
                    "Skipped %d malformed line(s) in attempts.tsv",
                    out_summary->skipped_corrupt_lines);
        } else {
            fprintf(stderr,
                    "LabCheck warning: skipped %d malformed line(s) in %s\n",
                    out_summary->skipped_corrupt_lines, attempts_tsv_path);
        }
    }
    return 0;
}

const ChallengeProgress *storage_find_progress(const ProgressSummary *summary,
                                               const char *challenge_id)
{
    if (summary == NULL || challenge_id == NULL || challenge_id[0] == '\0') {
        return NULL;
    }
    for (size_t i = 0; i < summary->count && i < LABCHECK_MAX_CHALLENGES; i++) {
        if (strcmp(summary->items[i].challenge_id, challenge_id) == 0) {
            return &summary->items[i];
        }
    }
    return NULL;
}

int storage_next_attempt_no(const ProgressSummary *summary,
                            const char *challenge_id)
{
    const ChallengeProgress *cp = storage_find_progress(summary, challenge_id);
    if (cp == NULL || cp->attempt_count <= 0) {
        return 1;
    }
    return cp->attempt_count + 1;
}
```

## `src/ui.c` (1907 lines)

```c
#include "ui.h"

#include <errno.h>
#include <ncurses.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

enum {
    PAIR_NONE = 0,
    PAIR_PASS = 1,
    PAIR_ERR = 2,
    PAIR_WARN = 3,
    PAIR_ACCENT = 4,
    PAIR_DIM = 5
};

enum {
    INTRO_FRAMES = 14,
    INTRO_FRAME_NS = 45000000L
};

struct UiContext {
    bool initialized;
    bool has_colors;
    bool intro_played;
};

typedef struct {
    char **lines;
    int *kinds; /* 0 = normal, 1 = section banner, 2 = muted/rule */
    size_t count;
    size_t cap;
} LineVec;

typedef struct {
    bool is_header;
    size_t challenge_idx;
    char text[128];
} ListRow;

static chtype ui_attr(const UiContext *ui, int pair_id, chtype attrs)
{
    if (ui != NULL && ui->has_colors && pair_id > 0) {
        return (chtype)COLOR_PAIR(pair_id) | attrs;
    }
    return attrs;
}

static int attempt_status_pair(AttemptStatus status)
{
    switch (status) {
        case ATTEMPT_ACCEPTED:
            return PAIR_PASS;
        case ATTEMPT_PARTIAL:
            return PAIR_WARN;
        case ATTEMPT_COMPILE_ERROR:
        case ATTEMPT_FAILED:
        case ATTEMPT_INFRA_ERROR:
            return PAIR_ERR;
        default:
            return PAIR_DIM;
    }
}

static int test_status_pair(TestStatus status)
{
    switch (status) {
        case TEST_PASS:
            return PAIR_PASS;
        case TEST_WRONG_ANSWER:
        case TEST_RUNTIME_ERROR:
        case TEST_TIME_LIMIT_EXCEEDED:
        case TEST_OUTPUT_LIMIT_EXCEEDED:
        case TEST_FILE_OUTPUT_MISMATCH:
        case TEST_INFRA_ERROR:
            return PAIR_ERR;
        default:
            return PAIR_DIM;
    }
}

static void line_vec_free(LineVec *lv)
{
    if (lv == NULL) {
        return;
    }
    for (size_t i = 0; i < lv->count; i++) {
        free(lv->lines[i]);
    }
    free(lv->lines);
    free(lv->kinds);
    lv->lines = NULL;
    lv->kinds = NULL;
    lv->count = 0;
    lv->cap = 0;
}

static int line_vec_push_kind(LineVec *lv, const char *s, int kind)
{
    size_t len = (s != NULL) ? strlen(s) : 0;
    char *copy;

    if (lv->count == lv->cap) {
        size_t new_cap = (lv->cap == 0) ? 32U : lv->cap * 2U;
        char **grown = realloc(lv->lines, new_cap * sizeof(char *));
        int *grown_kinds = NULL;
        if (grown == NULL) {
            return -1;
        }
        lv->lines = grown;
        grown_kinds = realloc(lv->kinds, new_cap * sizeof(int));
        if (grown_kinds == NULL) {
            return -1;
        }
        lv->kinds = grown_kinds;
        lv->cap = new_cap;
    }
    copy = malloc(len + 1U);
    if (copy == NULL) {
        return -1;
    }
    if (len > 0) {
        memcpy(copy, s, len);
    }
    copy[len] = '\0';
    lv->lines[lv->count] = copy;
    lv->kinds[lv->count] = kind;
    lv->count++;
    return 0;
}

/*
 * Convert one line segment (no embedded '\n') into pure printable 7-bit ASCII.
 * Normalizes common UTF-8 punctuation (em/en dashes, smart quotes, bullets,
 * arrows, comparisons, NBSP), expands tabs to 4 spaces, and replaces other
 * multi-byte UTF-8 runes cleanly without splitting byte sequences.
 */
static char *sanitize_segment_to_ascii(const char *src, size_t seg_len)
{
    size_t max_out = seg_len * 4U + 1U;
    char *out = malloc(max_out);
    size_t i = 0;
    size_t o = 0;

    if (out == NULL) {
        return NULL;
    }

    while (i < seg_len) {
        unsigned char b = (unsigned char)src[i];

        if (b < 0x80U) {
            if (b == '\t') {
                for (int k = 0; k < 4; k++) {
                    out[o++] = ' ';
                }
            } else if (b >= 0x20U && b != 0x7FU) {
                out[o++] = (char)b;
            }
            i++;
            continue;
        }

        /* Common 2-byte UTF-8 */
        if (b == 0xC2U && i + 1U < seg_len && (unsigned char)src[i + 1U] == 0xA0U) {
            out[o++] = ' ';
            i += 2U;
            continue;
        }

        /* Common 3-byte UTF-8 punctuation and symbols */
        if (b == 0xE2U && i + 2U < seg_len) {
            unsigned char b1 = (unsigned char)src[i + 1U];
            unsigned char b2 = (unsigned char)src[i + 2U];

            if (b1 == 0x80U) {
                if (b2 == 0x94U) { /* em-dash */
                    out[o++] = '-';
                    out[o++] = '-';
                    i += 3U;
                    continue;
                }
                if (b2 == 0x93U) { /* en-dash */
                    out[o++] = '-';
                    i += 3U;
                    continue;
                }
                if (b2 == 0x98U || b2 == 0x99U) { /* single curly quotes */
                    out[o++] = '\'';
                    i += 3U;
                    continue;
                }
                if (b2 == 0x9CU || b2 == 0x9DU) { /* double curly quotes */
                    out[o++] = '"';
                    i += 3U;
                    continue;
                }
                if (b2 == 0xA2U) { /* bullet */
                    out[o++] = '*';
                    i += 3U;
                    continue;
                }
                if (b2 == 0xA6U) { /* ellipsis */
                    out[o++] = '.';
                    out[o++] = '.';
                    out[o++] = '.';
                    i += 3U;
                    continue;
                }
            } else if (b1 == 0x86U && b2 == 0x92U) { /* right arrow */
                out[o++] = '-';
                out[o++] = '>';
                i += 3U;
                continue;
            } else if (b1 == 0x89U) {
                if (b2 == 0xA4U) { /* <= */
                    out[o++] = '<';
                    out[o++] = '=';
                    i += 3U;
                    continue;
                }
                if (b2 == 0xA5U) { /* >= */
                    out[o++] = '>';
                    out[o++] = '=';
                    i += 3U;
                    continue;
                }
                if (b2 == 0xA0U) { /* != */
                    out[o++] = '!';
                    out[o++] = '=';
                    i += 3U;
                    continue;
                }
            }
        }

        /* Skip remaining UTF-8 lead/continuation rune cleanly as '?' */
        if ((b & 0xE0U) == 0xC0U && i + 1U < seg_len) {
            i += 2U;
        } else if ((b & 0xF0U) == 0xE0U && i + 2U < seg_len) {
            i += 3U;
        } else if ((b & 0xF8U) == 0xF0U && i + 3U < seg_len) {
            i += 4U;
        } else {
            i += 1U;
        }
        out[o++] = '?';
    }

    out[o] = '\0';
    return out;
}

static void sanitize_inline_ascii(const char *src, char *dst, size_t dst_size)
{
    char *clean;
    size_t len;

    if (dst == NULL || dst_size == 0) {
        return;
    }
    dst[0] = '\0';
    if (src == NULL || src[0] == '\0') {
        return;
    }
    clean = sanitize_segment_to_ascii(src, strlen(src));
    if (clean == NULL) {
        return;
    }
    len = strlen(clean);
    if (len >= dst_size) {
        len = dst_size - 1U;
    }
    memcpy(dst, clean, len);
    dst[len] = '\0';
    free(clean);
}

static void truncate_with_dots(const char *src, size_t max_chars, char *dst, size_t dst_size)
{
    char clean[256];
    size_t len;

    if (dst == NULL || dst_size == 0) {
        return;
    }
    dst[0] = '\0';
    if (max_chars == 0) {
        return;
    }
    sanitize_inline_ascii(src, clean, sizeof(clean));
    len = strlen(clean);
    if (max_chars >= dst_size) {
        max_chars = dst_size - 1U;
    }
    if (len <= max_chars) {
        memcpy(dst, clean, len + 1U);
        return;
    }
    if (max_chars <= 2U) {
        memcpy(dst, clean, max_chars);
        dst[max_chars] = '\0';
        return;
    }
    memcpy(dst, clean, max_chars - 2U);
    dst[max_chars - 2U] = '.';
    dst[max_chars - 1U] = '.';
    dst[max_chars] = '\0';
}

static int line_vec_push_wrapped_kind(LineVec *lv, const char *text, int max_width, int kind)
{
    const char *p;
    int width = (max_width > 8) ? max_width : 8;

    if (text == NULL || text[0] == '\0') {
        return line_vec_push_kind(lv, "(none)", kind);
    }

    p = text;
    while (*p != '\0') {
        const char *nl = strchr(p, '\n');
        size_t raw_len = (nl != NULL) ? (size_t)(nl - p) : strlen(p);
        char *clean;
        size_t clean_len;

        if (raw_len > 0 && p[raw_len - 1U] == '\r') {
            raw_len--;
        }

        clean = sanitize_segment_to_ascii(p, raw_len);
        if (clean == NULL) {
            return -1;
        }
        clean_len = strlen(clean);

        if (clean_len == 0) {
            free(clean);
            if (line_vec_push_kind(lv, "", kind) != 0) {
                return -1;
            }
        } else {
            size_t off = 0;
            while (off < clean_len) {
                size_t chunk = clean_len - off;
                char *slice;
                if (chunk > (size_t)width) {
                    size_t split = (size_t)width;
                    while (split > 0 && clean[off + split] != ' ') {
                        split--;
                    }
                    if (split > (size_t)(width / 3)) {
                        chunk = split;
                    } else {
                        chunk = (size_t)width;
                    }
                }
                slice = malloc(chunk + 1U);
                if (slice == NULL) {
                    free(clean);
                    return -1;
                }
                memcpy(slice, clean + off, chunk);
                slice[chunk] = '\0';
                if (line_vec_push_kind(lv, slice, kind) != 0) {
                    free(slice);
                    free(clean);
                    return -1;
                }
                free(slice);
                off += chunk;
                while (off < clean_len && clean[off] == ' ') {
                    off++;
                }
            }
            free(clean);
        }

        if (nl == NULL) {
            break;
        }
        p = nl + 1;
    }
    return 0;
}

static int push_section_banner(LineVec *lv, const char *label, int width)
{
    char buf[256];
    int target_w = (width > 16) ? width : 16;
    int pos;

    if (target_w >= (int)sizeof(buf)) {
        target_w = (int)sizeof(buf) - 1;
    }
    pos = snprintf(buf, sizeof(buf), "+--[ %s ]", label);
    if (pos < 0) {
        return -1;
    }
    while (pos < target_w - 1) {
        buf[pos++] = '-';
    }
    if (pos < target_w) {
        buf[pos++] = '+';
    }
    buf[pos] = '\0';
    return line_vec_push_kind(lv, buf, 1);
}

static void draw_clipped_line(int row, int col, int max_cols, const char *text, chtype attrs)
{
    int avail = max_cols - col;
    if (row < 0 || col < 0 || avail <= 0 || text == NULL) {
        return;
    }
    if (attrs != A_NORMAL) {
        attron((attr_t)attrs);
    }
    mvaddnstr(row, col, text, avail);
    if (attrs != A_NORMAL) {
        attroff((attr_t)attrs);
    }
}

static void draw_header_and_footer(const UiContext *ui,
                                   int rows,
                                   int cols,
                                   const char *left_title,
                                   const char *right_badge,
                                   chtype right_attrs,
                                   const char *footer)
{
    int rlen = (right_badge != NULL) ? (int)strlen(right_badge) : 0;
    chtype bar_attr = A_REVERSE | A_BOLD;

    attron((attr_t)bar_attr);
    mvhline(0, 0, ' ', cols);
    if (left_title != NULL) {
        int max_l = (cols > rlen + 4) ? (cols - rlen - 3) : (cols - 2);
        if (max_l > 0) {
            mvaddnstr(0, 1, left_title, max_l);
        }
    }
    attroff((attr_t)bar_attr);

    if (right_badge != NULL && rlen > 0 && cols > rlen + 2) {
        chtype rattr = (right_attrs != A_NORMAL)
                           ? right_attrs
                           : ui_attr(ui, PAIR_ACCENT, A_REVERSE | A_BOLD);
        attron((attr_t)rattr);
        mvaddnstr(0, cols - rlen - 1, right_badge, rlen);
        attroff((attr_t)rattr);
    }

    if (rows >= 2) {
        chtype f_attr = ui_attr(ui, PAIR_DIM, A_REVERSE);
        attron((attr_t)f_attr);
        mvhline(rows - 1, 0, ' ', cols);
        if (footer != NULL) {
            mvaddnstr(rows - 1, 1, footer, (cols > 2) ? (cols - 2) : cols);
        }
        attroff((attr_t)f_attr);
    }
}

static void draw_segmented_meter(const UiContext *ui,
                                 int row,
                                 int col,
                                 int inner_segs,
                                 double ratio,
                                 int fill_pair)
{
    int filled;

    if (inner_segs < 4) {
        inner_segs = 4;
    }
    if (ratio < 0.0) {
        ratio = 0.0;
    } else if (ratio > 1.0) {
        ratio = 1.0;
    }
    filled = (int)((ratio * (double)inner_segs) + 0.5);
    if (filled > inner_segs) {
        filled = inner_segs;
    }
    if (ratio > 0.0 && filled == 0) {
        filled = 1;
    }

    draw_clipped_line(row, col, col + 1, "[", ui_attr(ui, PAIR_DIM, A_DIM));
    for (int i = 0; i < inner_segs; i++) {
        if (i < filled) {
            draw_clipped_line(row, col + 1 + i, col + 2 + i, "|", ui_attr(ui, fill_pair, A_BOLD));
        } else {
            char ch = ((i + 1) % 5 == 0 && i + 1 < inner_segs) ? ':' : '.';
            char s[2] = { ch, '\0' };
            draw_clipped_line(row, col + 1 + i, col + 2 + i, s, ui_attr(ui, PAIR_DIM, A_DIM));
        }
    }
    draw_clipped_line(row, col + 1 + inner_segs, col + 2 + inner_segs, "]", ui_attr(ui, PAIR_DIM, A_DIM));
}

static void draw_split_box_outline(const UiContext *ui,
                                   int top_row,
                                   int total_cols,
                                   int split_x,
                                   const char *left_label,
                                   const char *right_label)
{
    int left_c = 1;
    int right_c = total_cols - 2;
    chtype border_attr = ui_attr(ui, PAIR_DIM, A_DIM);
    chtype title_attr = ui_attr(ui, PAIR_ACCENT, A_BOLD);

    if (right_c - left_c < 20 || split_x <= left_c + 4 || split_x >= right_c - 4) {
        return;
    }

    attron((attr_t)border_attr);
    mvhline(top_row, left_c, '-', right_c - left_c + 1);
    mvhline(top_row + 2, left_c, '-', right_c - left_c + 1);
    mvaddch(top_row, left_c, '+');
    mvaddch(top_row, split_x, '+');
    mvaddch(top_row, right_c, '+');
    mvaddch(top_row + 1, left_c, '|');
    mvaddch(top_row + 1, split_x, '|');
    mvaddch(top_row + 1, right_c, '|');
    mvaddch(top_row + 2, left_c, '+');
    mvaddch(top_row + 2, split_x, '+');
    mvaddch(top_row + 2, right_c, '+');
    attroff((attr_t)border_attr);

    if (left_label != NULL) {
        char lbl[48];
        snprintf(lbl, sizeof(lbl), " %s ", left_label);
        draw_clipped_line(top_row, left_c + 2, split_x - 1, lbl, title_attr);
    }
    if (right_label != NULL) {
        char lbl[48];
        snprintf(lbl, sizeof(lbl), " %s ", right_label);
        draw_clipped_line(top_row, split_x + 2, right_c - 1, lbl, title_attr);
    }
}

/*
 * Enforce minimum 80x24 terminal dimensions. Returns true if terminal is ready,
 * or false if user pressed 'q' to quit while terminal was undersized.
 */
static bool ensure_min_terminal_size(const UiContext *ui, int *out_rows, int *out_cols)
{
    for (;;) {
        int rows = 0;
        int cols = 0;
        getmaxyx(stdscr, rows, cols);
        if (rows >= LABCHECK_MIN_TERM_ROWS && cols >= LABCHECK_MIN_TERM_COLS) {
            *out_rows = rows;
            *out_cols = cols;
            return true;
        }
        erase();
        draw_clipped_line(0, 0, cols, "LabCheck - Terminal Too Small",
                          ui_attr(ui, PAIR_WARN, A_BOLD));
        if (rows > 2) {
            char msg[128];
            snprintf(msg, sizeof(msg),
                     "Current size: %dx%d. Minimum required: %dx%d.",
                     cols, rows, LABCHECK_MIN_TERM_COLS, LABCHECK_MIN_TERM_ROWS);
            draw_clipped_line(2, 0, cols, msg, 0);
        }
        if (rows > 4) {
            draw_clipped_line(4, 0, cols, "Resize terminal window or press 'q' to quit.",
                              ui_attr(ui, PAIR_DIM, A_DIM));
        }
        refresh();
        {
            int ch = getch();
            if (ch == 'q' || ch == 'Q') {
                return false;
            }
        }
    }
}

static const char *comparator_label(ComparatorType comp)
{
    switch (comp) {
        case COMP_EXACT:
            return "exact";
        case COMP_NORM_WS:
            return "norm_ws";
        case COMP_FLOAT_TOL:
            return "float_tol";
        default:
            return "unknown";
    }
}

static const char *output_mode_label(OutputMode mode)
{
    switch (mode) {
        case OUTPUT_MODE_STDOUT:
            return "stdout";
        case OUTPUT_MODE_STDOUT_FILES:
            return "stdout_files";
        default:
            return "unknown";
    }
}

static void draw_intro_frame(const UiContext *ui, int frame, int rows, int cols)
{
    static const char k_ramp[] = " .,:;+=*#%@";
    static const char *const k_wordmark[5] = {
        "#       #   ####   #### #   # #####  #### #   #",
        "#      # #  #   # #     #   # #     #     #  # ",
        "#     ##### ####  #     ##### ####  #     ###  ",
        "#     #   # #   # #     #   # #     #     #  # ",
        "##### #   # ####   #### #   # #####  #### #   #"
    };
    static const char k_subtitle[] = "FE1VSEC1 // C PROGRAMMING ENVIRONMENT";
    static const struct {
        int base_r;
        int base_c;
        int speed;
        char glyph;
    } k_particles[14] = {
        {  5, -18, 1, '.' }, {  7,  19, 1, '*' }, { 10, -21, 2, ':' },
        { 13,  22, 1, '.' }, { 16, -16, 1, '+' }, { 17,  17, 2, '.' },
        {  6, -34, 1, ':' }, { 11,  35, 1, ',' }, { 18, -11, 1, '/' },
        { 18,  12, 1, '\\' }, {  4,  -9, 1, '.' }, {  4,   9, 1, '.' },
        { 15,  -7, 2, ',' }, { 15,   7, 2, ',' }
    };

    const int wm_w = 47;
    const int wm_h = 5;
    const int sub_len = (int)(sizeof(k_subtitle) - 1U);
    int cx = cols / 2;
    int cy = rows / 2;
    int wm_top = cy - 4;
    int wm_left = cx - (wm_w / 2);
    int sub_row = wm_top + wm_h + 2;
    int sub_left = cx - (sub_len / 2);
    int px_l = wm_left - 9;
    int px_r = wm_left + wm_w + 8;

    erase();

    /* Architectural ASCII gate, directional stone shading, threshold ripple, wordmark */
    for (int r = 0; r < rows - 1; r++) {
        for (int c = 0; c < cols; c++) {
            int in_wm = (r >= wm_top && r < wm_top + wm_h &&
                         c >= wm_left && c < wm_left + wm_w);
            int in_sanctuary = (r >= wm_top - 1 && r <= sub_row + 1 &&
                                c >= wm_left - 2 && c < wm_left + wm_w + 2);
            int level = 0;
            chtype attr = ui_attr(ui, PAIR_DIM, A_DIM);
            char ch = ' ';

            if (in_wm) {
                int wr = r - wm_top;
                int wc = c - wm_left;
                if (k_wordmark[wr][wc] == '#') {
                    int dist = (c > cx) ? (c - cx) : (cx - c);
                    if (frame >= 8) {
                        int threshold = (frame - 8) * 14;
                        if (dist <= threshold + 16) {
                            ch = '#';
                            attr = ui_attr(ui, (frame >= 11) ? PAIR_ACCENT : PAIR_NONE, A_BOLD);
                        } else {
                            ch = '%';
                            attr = A_BOLD;
                        }
                    } else if (frame >= 6) {
                        int threshold = (frame - 5) * 9;
                        if (dist <= threshold) {
                            int idx = 4 + ((wr + wc + frame) % 5);
                            ch = k_ramp[idx];
                            attr = (idx >= 7) ? (chtype)A_NORMAL : ui_attr(ui, PAIR_DIM, A_DIM);
                        }
                    }
                    if (ch != ' ') {
                        mvaddch(r, c, (chtype)(unsigned char)ch | attr);
                    }
                }
                continue;
            }

            if (in_sanctuary) {
                continue;
            }

            /* Twin sculpted stone pillars with inward highlight falloff + tapered plinth */
            if (r >= 2 && r <= rows - 2) {
                int flare = (r >= rows - 4) ? 2 : ((r <= 3) ? 1 : 0);
                int inner_l = px_l + 4;
                int outer_l = px_l - (6 + flare);
                int inner_r = px_r - 4;
                int outer_r = px_r + (6 + flare);
                int reveal_row = (rows - 2) - (frame * rows) / 6;
                int d_in = -1;
                int span_w = 10 + flare;

                if (c >= outer_l && c <= inner_l + (flare > 0 ? 1 : 0)) {
                    d_in = (c <= inner_l) ? (inner_l - c) : 0;
                } else if (c >= inner_r - (flare > 0 ? 1 : 0) && c <= outer_r) {
                    d_in = (c >= inner_r) ? (c - inner_r) : 0;
                }

                if (d_in >= 0 && d_in <= span_w) {
                    if (frame >= 2 && (frame >= 6 || r >= reveal_row)) {
                        int shade = 9 - (d_in * 9) / (span_w + 1);
                        int flute = (d_in == 3 && r > 3 && r < rows - 4) ? -2 : 0;
                        int pit = (((unsigned)(r * 29 + c * 53) & 31U) == 7U) ? -2 : 0;
                        level = shade + flute + pit + (r >= rows - 3 ? 1 : 0);
                        if (frame < 5) {
                            level = (level * (frame - 1)) / 4;
                        }
                        if (d_in <= 1 && r >= 4 && r <= rows - 4 && frame >= 6) {
                            attr = ui_attr(ui, (frame >= 10) ? PAIR_ACCENT : PAIR_NONE,
                                           (d_in == 0 && frame >= 8) ? A_NORMAL : A_DIM);
                        }
                    } else if (frame <= 1 && d_in <= 3 && r >= rows - 5) {
                        level = 1 + frame;
                    }
                } else if (cols >= 102 && r >= 4 && r <= rows - 2) {
                    int bx_l = px_l - 14;
                    int bx_r = px_r + 14;
                    int bd_l = (c >= bx_l) ? (c - bx_l) : (bx_l - c);
                    int bd_r = (c >= bx_r) ? (c - bx_r) : (bx_r - c);
                    int bd = (bd_l < bd_r) ? bd_l : bd_r;
                    if (bd <= 3 && frame >= 4) {
                        level = 4 - bd;
                    }
                }
            }

            /* Curved stone archway spanning overhead between the pillars */
            if (level == 0 && frame >= 3 && r >= 1 && r <= 4) {
                int span = (px_r - cx) + 4;
                int dist_c = (c >= cx) ? (c - cx) : (cx - c);
                if (dist_c <= span) {
                    int arch_bot = 1 + (dist_c * dist_c) / 280;
                    if (arch_bot > 4) {
                        arch_bot = 4;
                    }
                    if (r <= arch_bot) {
                        int d_rim = arch_bot - r;
                        int base_a = (frame < 6) ? 4 : 8;
                        level = base_a - d_rim * 2;
                        if (d_rim == 0 && frame >= 7) {
                            attr = ui_attr(ui, PAIR_ACCENT, A_DIM);
                        }
                    }
                }
            }

            /* Sparse organic threshold ground mist + ripple pulse (leaves center corridor dark) */
            if (level == 0 && r >= rows - 5 && r < rows - 1) {
                int dist_c = (c >= cx) ? (c - cx) : (cx - c);
                unsigned h = (((unsigned)c * 41U + (unsigned)r * 19U) ^ ((unsigned)c >> 2)) & 31U;
                int ripple_coord = dist_c + (rows - 2 - r) * 3 + (14 - frame) * 2;
                int phase = ripple_coord % 18;
                int tri = (phase < 9) ? phase : (18 - phase);
                bool corridor_clear = (dist_c < 9 + (rows - 2 - r) * 2);

                if (!corridor_clear && (h < 7U || (r == rows - 2 && h < 12U)) && frame >= 1) {
                    level = (r == rows - 2) ? 3 : 2;
                    if (tri <= 1 && frame >= 3) {
                        level += 2;
                    }
                    if ((h & 3U) == 0U && frame >= 5) {
                        attr = ui_attr(ui, PAIR_PASS, A_DIM);
                    }
                } else if (corridor_clear && tri == 0 && (h & 7U) == 0U && frame >= 2) {
                    level = 1;
                }
            }

            if (level > 0) {
                if (level > 10) {
                    level = 10;
                }
                ch = k_ramp[level];
                if (ch != ' ') {
                    mvaddch(r, c, (chtype)(unsigned char)ch | attr);
                }
            }
        }
    }

    /* Sparse drifting ambient particles strictly in empty dark space */
    if (frame >= 2) {
        for (size_t p = 0; p < sizeof(k_particles) / sizeof(k_particles[0]); p++) {
            int pr = k_particles[p].base_r - ((frame * k_particles[p].speed) / 3);
            int pc = cx + k_particles[p].base_c + ((frame + (int)p) % 3 - 1);
            if (pr >= 2 && pr < rows - 2 && pc >= 1 && pc < cols - 1) {
                bool in_sanc = (pr >= wm_top - 1 && pr <= sub_row + 1 &&
                                pc >= wm_left - 2 && pc < wm_left + wm_w + 2);
                if (!in_sanc && (mvinch(pr, pc) & A_CHARTEXT) == ' ') {
                    chtype pattr = (p % 3U == 0U) ? ui_attr(ui, PAIR_WARN, A_DIM)
                                                  : ui_attr(ui, PAIR_ACCENT, A_DIM);
                    mvaddch(pr, pc, (chtype)(unsigned char)k_particles[p].glyph | pattr);
                }
            }
        }
    }

    /* Reveal subtitle cleanly in frames 10..13 */
    if (frame >= 10 && sub_row < rows - 2 && sub_left >= 1 && sub_left + sub_len < cols) {
        int half_sub = sub_len / 2;
        int reveal = (frame - 9) * 8;
        if (reveal > half_sub + 2 || frame >= 12) {
            reveal = half_sub + 2;
        }
        for (int i = 0; i < sub_len; i++) {
            int d = (i >= half_sub) ? (i - half_sub) : (half_sub - i);
            if (d <= reveal) {
                chtype sattr = (frame >= 12) ? ui_attr(ui, PAIR_ACCENT, A_BOLD)
                                             : ui_attr(ui, PAIR_NONE, A_NORMAL);
                mvaddch(sub_row, sub_left + i, (chtype)(unsigned char)k_subtitle[i] | sattr);
            }
        }
        if (frame >= 12 && sub_row - 1 > wm_top + wm_h && sub_left - 4 >= 1 && sub_left + sub_len + 4 < cols) {
            draw_clipped_line(sub_row - 1, sub_left - 2, sub_left + sub_len + 2,
                              "------------------------------------------",
                              ui_attr(ui, PAIR_DIM, A_DIM));
        }
    }

    if (rows >= 2) {
        static const char k_skip_msg[] = "Press any key to enter environment...";
        int skip_len = (int)(sizeof(k_skip_msg) - 1U);
        int skip_col = (cols > skip_len) ? ((cols - skip_len) / 2) : 1;
        draw_clipped_line(rows - 1, skip_col, cols - 1, k_skip_msg,
                          ui_attr(ui, PAIR_DIM, A_DIM));
    }
}

static void play_startup_intro(UiContext *ui)
{
    if (ui == NULL || !ui->initialized) {
        return;
    }

    nodelay(stdscr, TRUE);
    for (int f = 0; f < INTRO_FRAMES; f++) {
        int rows = 0;
        int cols = 0;
        int key;
        bool skipped = false;

        getmaxyx(stdscr, rows, cols);
        if (rows < LABCHECK_MIN_TERM_ROWS || cols < LABCHECK_MIN_TERM_COLS) {
            break;
        }

        draw_intro_frame(ui, f, rows, cols);
        refresh();

        key = getch();
        if (key != ERR && key != KEY_RESIZE) {
            break;
        }

        {
            struct timespec req = { 0, INTRO_FRAME_NS };
            struct timespec rem = { 0, 0 };
            while (nanosleep(&req, &rem) == -1 && errno == EINTR) {
                int intr_key = getch();
                if (intr_key == KEY_RESIZE) {
                    break;
                }
                if (intr_key != ERR) {
                    skipped = true;
                    break;
                }
                req = rem;
            }
        }
        if (skipped) {
            break;
        }
        key = getch();
        if (key != ERR && key != KEY_RESIZE) {
            break;
        }
    }
    nodelay(stdscr, FALSE);
}

UiContext *ui_create(void)
{
    UiContext *ui = calloc(1, sizeof(*ui));
    if (ui == NULL) {
        return NULL;
    }

    if (initscr() == NULL) {
        free(ui);
        return NULL;
    }

    (void)cbreak();
    (void)noecho();
    (void)keypad(stdscr, TRUE);
    (void)curs_set(0);

    if (has_colors()) {
        if (start_color() == OK) {
            (void)use_default_colors();
            (void)init_pair(PAIR_PASS, COLOR_GREEN, -1);
            (void)init_pair(PAIR_ERR, COLOR_RED, -1);
            (void)init_pair(PAIR_WARN, COLOR_YELLOW, -1);
            (void)init_pair(PAIR_ACCENT, COLOR_CYAN, -1);
            (void)init_pair(PAIR_DIM, COLOR_WHITE, -1);
            ui->has_colors = true;
        }
    }

    ui->initialized = true;
    return ui;
}

void ui_destroy(UiContext *ui)
{
    if (ui == NULL) {
        return;
    }
    if (ui->initialized) {
        (void)nodelay(stdscr, FALSE);
        (void)curs_set(1);
        (void)endwin();
        ui->initialized = false;
    }
    free(ui);
}

int ui_suspend_for_child(UiContext *ui)
{
    if (ui == NULL || !ui->initialized) {
        return -1;
    }
    if (def_prog_mode() == ERR) {
        return -1;
    }
    if (endwin() == ERR) {
        return -1;
    }
    return 0;
}

int ui_resume_after_child(UiContext *ui)
{
    struct winsize ws;

    if (ui == NULL || !ui->initialized) {
        return -1;
    }
    if (reset_prog_mode() == ERR) {
        return -1;
    }
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 &&
        ws.ws_row > 0 && ws.ws_col > 0) {
        (void)resizeterm((int)ws.ws_row, (int)ws.ws_col);
    }
    (void)curs_set(0);
    (void)clearok(curscr, TRUE);
    (void)refresh();
    return 0;
}

static void draw_challenge_list_row(const UiContext *ui,
                                    int screen_row,
                                    int term_cols,
                                    const Challenge *ch,
                                    const ChallengeProgress *cp,
                                    bool is_selected)
{
    char title_buf[128];
    char score_buf[24];
    char status_buf[24];
    char q_buf[16];
    char id_buf[32];
    const char *latest_str = "NOT_ATTEMPTED";
    int status_pair = PAIR_DIM;
    bool solved = (cp != NULL && cp->ever_accepted);
    double best = (cp != NULL && cp->has_latest) ? cp->best_marks : 0.0;
    int inner_w = term_cols - 2;
    int fixed_w;
    int title_w;
    int x = 1;

    if (cp != NULL && cp->has_latest) {
        latest_str = evaluator_attempt_status_str(cp->latest_status);
        status_pair = attempt_status_pair(cp->latest_status);
    }

    sanitize_inline_ascii(ch->id, id_buf, sizeof(id_buf));
    sanitize_inline_ascii(ch->question, q_buf, sizeof(q_buf));
    snprintf(score_buf, sizeof(score_buf), "| %5.2f/%-2d", best, ch->marks);
    snprintf(status_buf, sizeof(status_buf), " | %-13.13s", latest_str);

    /* Prefix(2) + Solved(4) + ID(9) + sp(1) + Q(5) + sp(1) + sp_before_score(1) + score + status */
    fixed_w = 23 + (int)strlen(score_buf) + (int)strlen(status_buf);
    title_w = inner_w - fixed_w;
    if (title_w < 8) {
        title_w = 8;
    }
    if ((size_t)title_w >= sizeof(title_buf)) {
        title_w = (int)sizeof(title_buf) - 1;
    }
    truncate_with_dots(ch->title, (size_t)title_w, title_buf, sizeof(title_buf));

    if (is_selected) {
        char full[256];
        chtype sel_attr = ui_attr(ui, PAIR_ACCENT, A_REVERSE | A_BOLD);
        snprintf(full, sizeof(full),
                 "> %s %-9.9s Q%-4.4s %-*.*s %s%s",
                 solved ? "[*]" : "[ ]",
                 id_buf,
                 q_buf,
                 title_w,
                 title_w,
                 title_buf,
                 score_buf,
                 status_buf);
        attron((attr_t)sel_attr);
        mvhline(screen_row, 1, ' ', inner_w);
        mvaddnstr(screen_row, 1, full, inner_w);
        attroff((attr_t)sel_attr);
        return;
    }

    draw_clipped_line(screen_row, x, term_cols - 1, "  ", 0);
    x += 2;
    draw_clipped_line(screen_row, x, term_cols - 1,
                      solved ? "[*] " : "[ ] ",
                      solved ? ui_attr(ui, PAIR_PASS, A_BOLD) : ui_attr(ui, PAIR_DIM, A_DIM));
    x += 4;
    {
        char idq[24];
        snprintf(idq, sizeof(idq), "%-9.9s Q%-4.4s ", id_buf, q_buf);
        draw_clipped_line(screen_row, x, term_cols - 1, idq, ui_attr(ui, PAIR_ACCENT, 0));
        x += 16;
    }
    {
        char tcol[136];
        snprintf(tcol, sizeof(tcol), "%-*.*s ", title_w, title_w, title_buf);
        draw_clipped_line(screen_row, x, term_cols - 1, tcol, 0);
        x += title_w + 1;
    }
    draw_clipped_line(screen_row, x, term_cols - 1, score_buf,
                      (best > 0.0) ? ui_attr(ui, PAIR_WARN, 0) : ui_attr(ui, PAIR_DIM, A_DIM));
    x += (int)strlen(score_buf);
    draw_clipped_line(screen_row, x, term_cols - 1, status_buf,
                      ui_attr(ui, status_pair, (cp != NULL && cp->has_latest) ? A_BOLD : A_DIM));
}

UiAction ui_show_challenge_list(UiContext *ui,
                                const ChallengeList *challenges,
                                const ProgressSummary *progress,
                                size_t *in_out_selected_index)
{
    ListRow *rows_buf = NULL;
    size_t row_count = 0;
    size_t selected = 0;
    size_t scroll_top = 0;
    size_t solved_count = 0;
    int total_max_marks = 0;
    double total_best_marks = 0.0;

    if (ui == NULL || !ui->initialized) {
        return UI_ACTION_QUIT;
    }
    if (challenges == NULL || challenges->count == 0) {
        ui_show_message(ui, "LabCheck", "No challenges available. Press any key to quit.", false);
        return UI_ACTION_QUIT;
    }

    if (in_out_selected_index != NULL && *in_out_selected_index < challenges->count) {
        selected = *in_out_selected_index;
    }

    {
        int init_rows = 0;
        int init_cols = 0;
        if (!ensure_min_terminal_size(ui, &init_rows, &init_cols)) {
            return UI_ACTION_QUIT;
        }
        if (!ui->intro_played) {
            ui->intro_played = true;
            play_startup_intro(ui);
        }
    }

    rows_buf = calloc(challenges->count * 2U, sizeof(ListRow));
    if (rows_buf == NULL) {
        return UI_ACTION_QUIT;
    }

    {
        int prev_exp = -1;
        for (size_t i = 0; i < challenges->count; i++) {
            const Challenge *ch = &challenges->items[i];
            const ChallengeProgress *cp = storage_find_progress(progress, ch->id);

            total_max_marks += ch->marks;
            if (cp != NULL) {
                if (cp->ever_accepted) {
                    solved_count++;
                }
                total_best_marks += cp->best_marks;
            }

            if (ch->experiment != prev_exp) {
                prev_exp = ch->experiment;
                rows_buf[row_count].is_header = true;
                rows_buf[row_count].challenge_idx = i;
                snprintf(rows_buf[row_count].text, sizeof(rows_buf[row_count].text),
                         "=== Experiment %02d ===", ch->experiment);
                row_count++;
            }

            rows_buf[row_count].is_header = false;
            rows_buf[row_count].challenge_idx = i;
            rows_buf[row_count].text[0] = '\0';
            row_count++;
        }
    }

    for (;;) {
        int term_rows = 0;
        int term_cols = 0;
        int body_rows;
        size_t selected_display_row = 0;
        int ch_key;

        if (!ensure_min_terminal_size(ui, &term_rows, &term_cols)) {
            free(rows_buf);
            return UI_ACTION_QUIT;
        }

        for (size_t r = 0; r < row_count; r++) {
            if (!rows_buf[r].is_header && rows_buf[r].challenge_idx == selected) {
                selected_display_row = r;
                break;
            }
        }

        /* 4 top HUD rows (0..3) + 1 footer row (term_rows - 1) */
        body_rows = term_rows - 5;
        if (body_rows < 1) {
            body_rows = 1;
        }
        if (selected_display_row < scroll_top) {
            scroll_top = (selected_display_row > 0 && rows_buf[selected_display_row - 1U].is_header)
                             ? (selected_display_row - 1U)
                             : selected_display_row;
        } else if (selected_display_row >= scroll_top + (size_t)body_rows) {
            scroll_top = selected_display_row - (size_t)body_rows + 1U;
        }

        erase();
        {
            char hdr_l[128];
            char hdr_r[64];
            int split_x = (term_cols / 2) - 1;
            const Challenge *sel_ch = &challenges->items[selected];
            const ChallengeProgress *sel_cp = storage_find_progress(progress, sel_ch->id);
            double solved_ratio = (challenges->count > 0)
                                      ? ((double)solved_count / (double)challenges->count)
                                      : 0.0;
            int meter_w = split_x - 19;

            snprintf(hdr_l, sizeof(hdr_l),
                     "LabCheck - Official Practical Challenges (%zu loaded)",
                     challenges->count);
            snprintf(hdr_r, sizeof(hdr_r), "[FE1VSEC1 // %zu LABS]", challenges->count);
            draw_header_and_footer(ui, term_rows, term_cols, hdr_l, hdr_r, 0,
                                   "[Up/Down] Select  [PgUp/PgDn] Page  [Enter] Open  [q] Quit  ([*] = solved)");

            draw_split_box_outline(ui, 1, term_cols, split_x, "PROGRESS", "QUEST TARGET");

            /* Left HUD panel: SOLVED meter + ratio */
            draw_clipped_line(2, 3, split_x - 1, "SOLVED", A_BOLD);
            if (meter_w > 20) {
                meter_w = 20;
            }
            if (meter_w < 8) {
                meter_w = 8;
            }
            draw_segmented_meter(ui, 2, 10, meter_w, solved_ratio, PAIR_PASS);
            {
                char sratio[24];
                snprintf(sratio, sizeof(sratio), "%2zu/%-2zu", solved_count, challenges->count);
                draw_clipped_line(2, 10 + meter_w + 3, split_x - 1, sratio, A_BOLD);
            }

            /* Right HUD panel: total marks + highlighted quest */
            {
                char r_info[128];
                char sid[24];
                char sq[12];
                sanitize_inline_ascii(sel_ch->id, sid, sizeof(sid));
                sanitize_inline_ascii(sel_ch->question, sq, sizeof(sq));
                snprintf(r_info, sizeof(r_info),
                         "MARKS %5.1f/%-3d | %s Q%s %s",
                         total_best_marks,
                         total_max_marks,
                         sid,
                         sq,
                         (sel_cp != NULL && sel_cp->ever_accepted) ? "[*]" : "   ");
                draw_clipped_line(2, split_x + 2, term_cols - 2, r_info, 0);
            }
        }

        for (int line = 0; line < body_rows; line++) {
            size_t r = scroll_top + (size_t)line;
            int y = 4 + line;
            if (r >= row_count) {
                break;
            }
            if (rows_buf[r].is_header) {
                int exp_len = (int)strlen(rows_buf[r].text);
                draw_clipped_line(y, 1, term_cols - 1, rows_buf[r].text,
                                  ui_attr(ui, PAIR_ACCENT, A_BOLD));
                if (1 + exp_len + 1 < term_cols - 1) {
                    attron(ui_attr(ui, PAIR_DIM, A_DIM));
                    mvhline(y, 1 + exp_len + 1, '-', term_cols - 2 - (1 + exp_len));
                    attroff(ui_attr(ui, PAIR_DIM, A_DIM));
                }
            } else {
                const Challenge *ch = &challenges->items[rows_buf[r].challenge_idx];
                const ChallengeProgress *cp = storage_find_progress(progress, ch->id);
                draw_challenge_list_row(ui, y, term_cols, ch, cp,
                                        rows_buf[r].challenge_idx == selected);
            }
        }

        refresh();
        ch_key = getch();
        if (ch_key == KEY_RESIZE) {
            continue;
        } else if (ch_key == KEY_UP || ch_key == 'k') {
            if (selected > 0) {
                selected--;
            }
        } else if (ch_key == KEY_DOWN || ch_key == 'j') {
            if (selected + 1U < challenges->count) {
                selected++;
            }
        } else if (ch_key == KEY_PPAGE) {
            selected = (selected > 5U) ? (selected - 5U) : 0;
        } else if (ch_key == KEY_NPAGE) {
            selected = (selected + 5U < challenges->count) ? (selected + 5U)
                                                           : (challenges->count - 1U);
        } else if (ch_key == KEY_HOME) {
            selected = 0;
        } else if (ch_key == KEY_END) {
            selected = challenges->count - 1U;
        } else if (ch_key == '\n' || ch_key == '\r' || ch_key == KEY_ENTER) {
            if (in_out_selected_index != NULL) {
                *in_out_selected_index = selected;
            }
            free(rows_buf);
            return UI_ACTION_SELECT_CHALLENGE;
        } else if (ch_key == 'q' || ch_key == 'Q') {
            free(rows_buf);
            return UI_ACTION_QUIT;
        }
    }
}

static bool apply_scroll_key(int ch_key, size_t line_count, int body_rows, size_t *scroll_top)
{
    if (ch_key == KEY_UP || ch_key == 'k') {
        if (*scroll_top > 0) {
            (*scroll_top)--;
        }
        return true;
    }
    if (ch_key == KEY_DOWN || ch_key == 'j') {
        if (line_count > (size_t)body_rows && *scroll_top + (size_t)body_rows < line_count) {
            (*scroll_top)++;
        }
        return true;
    }
    if (ch_key == KEY_PPAGE) {
        size_t step = (size_t)((body_rows > 2) ? (body_rows - 2) : 1);
        *scroll_top = (*scroll_top > step) ? (*scroll_top - step) : 0;
        return true;
    }
    if (ch_key == KEY_NPAGE) {
        size_t step = (size_t)((body_rows > 2) ? (body_rows - 2) : 1);
        if (line_count > (size_t)body_rows) {
            size_t max_top = line_count - (size_t)body_rows;
            *scroll_top = (*scroll_top + step < max_top) ? (*scroll_top + step) : max_top;
        }
        return true;
    }
    if (ch_key == KEY_HOME) {
        *scroll_top = 0;
        return true;
    }
    if (ch_key == KEY_END) {
        if (line_count > (size_t)body_rows) {
            *scroll_top = line_count - (size_t)body_rows;
        }
        return true;
    }
    return false;
}

static int build_detail_lines(const Challenge *challenge,
                              const ChallengeProgress *progress,
                              bool has_saved_source,
                              int wrap_cols,
                              LineVec *out_lv)
{
    char line[640];

    if (progress != NULL && progress->has_latest) {
        snprintf(line, sizeof(line),
                 "Marks: %d | Saved Source: %s | Best: %.2f/%d | Latest: %s (%.2f) | Solved: %s",
                 challenge->marks,
                 has_saved_source ? "Yes" : "No",
                 progress->best_marks,
                 challenge->marks,
                 evaluator_attempt_status_str(progress->latest_status),
                 progress->latest_marks,
                 progress->ever_accepted ? "Yes" : "No");
    } else {
        snprintf(line, sizeof(line),
                 "Marks: %d | Saved Source: %s | Best: 0.00/%d | Latest: NOT_ATTEMPTED",
                 challenge->marks,
                 has_saved_source ? "Yes" : "No",
                 challenge->marks);
    }
    if (line_vec_push_wrapped_kind(out_lv, line, wrap_cols, 0) != 0 ||
        line_vec_push_kind(out_lv, "", 0) != 0) {
        return -1;
    }

    if (push_section_banner(out_lv, "Official Question", wrap_cols) != 0 ||
        line_vec_push_wrapped_kind(out_lv, challenge->problem_text, wrap_cols, 0) != 0 ||
        line_vec_push_kind(out_lv, "", 0) != 0) {
        return -1;
    }

    if (push_section_banner(out_lv, "LabCheck I/O Contract", wrap_cols) != 0) {
        return -1;
    }
    if (challenge->comparator == COMP_FLOAT_TOL) {
        snprintf(line, sizeof(line),
                 "Input: stdin | Output: %s | Comparator: %s (tol=%.6g) | Tests: %d",
                 output_mode_label(challenge->output_mode),
                 comparator_label(challenge->comparator),
                 challenge->float_tolerance,
                 challenge->test_count);
    } else {
        snprintf(line, sizeof(line),
                 "Input: stdin | Output: %s | Comparator: %s | Tests: %d",
                 output_mode_label(challenge->output_mode),
                 comparator_label(challenge->comparator),
                 challenge->test_count);
    }
    if (line_vec_push_wrapped_kind(out_lv, line, wrap_cols, 0) != 0) {
        return -1;
    }
    snprintf(line, sizeof(line),
             "Limits: %d ms timeout, %d MiB memory, %d bytes output, %d open FDs",
             challenge->limits.timeout_ms,
             challenge->limits.memory_limit_mb,
             challenge->limits.output_limit_bytes,
             challenge->limits.max_open_fds);
    if (line_vec_push_wrapped_kind(out_lv, line, wrap_cols, 0) != 0) {
        return -1;
    }
    if (challenge->output_mode == OUTPUT_MODE_STDOUT_FILES && challenge->file_check_count > 0) {
        for (int f = 0; f < challenge->file_check_count; f++) {
            snprintf(line, sizeof(line), "Declared output file %d: %s",
                     f + 1, challenge->file_checks[f]);
            if (line_vec_push_wrapped_kind(out_lv, line, wrap_cols, 0) != 0) {
                return -1;
            }
        }
    }
    if (line_vec_push_kind(out_lv, "", 0) != 0) {
        return -1;
    }

    if (challenge->source_note != NULL && challenge->source_note[0] != '\0') {
        if (push_section_banner(out_lv, "Source & Provenance Note", wrap_cols) != 0 ||
            line_vec_push_wrapped_kind(out_lv, challenge->source_note, wrap_cols, 0) != 0 ||
            line_vec_push_kind(out_lv, "", 0) != 0) {
            return -1;
        }
    }

    if (push_section_banner(out_lv, "Samples", wrap_cols) != 0) {
        return -1;
    }
    if (challenge->sample_count == 0) {
        if (line_vec_push_kind(out_lv, "(No sample test cases in bundle)", 2) != 0) {
            return -1;
        }
    } else {
        for (int s = 0; s < challenge->sample_count; s++) {
            const ChallengeSample *smp = &challenge->samples[s];
            snprintf(line, sizeof(line), "Sample %02d Input:", smp->index);
            if (line_vec_push_kind(out_lv, line, 2) != 0 ||
                line_vec_push_wrapped_kind(out_lv,
                                           (smp->input_text != NULL && smp->input_text[0] != '\0')
                                               ? smp->input_text
                                               : "(empty stdin)",
                                           wrap_cols, 0) != 0) {
                return -1;
            }
            snprintf(line, sizeof(line), "Sample %02d Expected Output:", smp->index);
            if (line_vec_push_kind(out_lv, line, 2) != 0 ||
                line_vec_push_wrapped_kind(out_lv,
                                           (smp->expected_text != NULL && smp->expected_text[0] != '\0')
                                               ? smp->expected_text
                                               : "(empty stdout)",
                                           wrap_cols, 0) != 0 ||
                line_vec_push_kind(out_lv, "", 0) != 0) {
                return -1;
            }
        }
    }

    if (push_section_banner(out_lv, "Vim Controls", wrap_cols) != 0 ||
        line_vec_push_wrapped_kind(out_lv,
                                   "Press [e] to open persistent source in Vim. "
                                   "Inside Vim: :w saves, :wq saves and exits, :q! exits without saving.",
                                   wrap_cols, 0) != 0) {
        return -1;
    }

    return 0;
}

UiAction ui_show_challenge_detail(UiContext *ui,
                                  const Challenge *challenge,
                                  const ChallengeProgress *progress,
                                  bool has_saved_source)
{
    size_t scroll_top = 0;
    int last_cols = -1;
    LineVec lv;

    if (ui == NULL || !ui->initialized || challenge == NULL) {
        return UI_ACTION_BACK;
    }

    memset(&lv, 0, sizeof(lv));

    for (;;) {
        int term_rows = 0;
        int term_cols = 0;
        int body_rows;
        int ch_key;

        if (!ensure_min_terminal_size(ui, &term_rows, &term_cols)) {
            line_vec_free(&lv);
            return UI_ACTION_QUIT;
        }

        if (term_cols != last_cols) {
            line_vec_free(&lv);
            if (build_detail_lines(challenge, progress, has_saved_source,
                                   term_cols - 2, &lv) != 0) {
                line_vec_free(&lv);
                return UI_ACTION_QUIT;
            }
            last_cols = term_cols;
        }

        /* Rows 0..3: RPG Quest HUD; Rows 4..term_rows-2: body; Row term_rows-1: footer */
        body_rows = term_rows - 5;
        if (body_rows < 1) {
            body_rows = 1;
        }
        if (lv.count <= (size_t)body_rows) {
            scroll_top = 0;
        } else if (scroll_top > lv.count - (size_t)body_rows) {
            scroll_top = lv.count - (size_t)body_rows;
        }

        erase();
        {
            char hdr_l[256];
            char hdr_r[64];
            char sid[32];
            char sq[16];
            char stitle[128];
            int split_x = (term_cols / 2) - 1;
            double best = (progress != NULL && progress->has_latest) ? progress->best_marks : 0.0;
            double best_ratio = (challenge->marks > 0) ? (best / (double)challenge->marks) : 0.0;
            int best_pair = (progress != NULL && progress->ever_accepted)
                                ? PAIR_PASS
                                : ((best > 0.0) ? PAIR_WARN : PAIR_DIM);

            sanitize_inline_ascii(challenge->id, sid, sizeof(sid));
            sanitize_inline_ascii(challenge->question, sq, sizeof(sq));
            sanitize_inline_ascii(challenge->title, stitle, sizeof(stitle));

            snprintf(hdr_l, sizeof(hdr_l), "[%s] Exp %d Q%s - %s",
                     sid, challenge->experiment, sq, stitle);
            snprintf(hdr_r, sizeof(hdr_r), "[%d PTS]", challenge->marks);
            draw_header_and_footer(ui, term_rows, term_cols, hdr_l, hdr_r, 0,
                                   "[Up/Down/Pg] Scroll  [e] Edit(Vim)  [r] Run/Eval  [b] Back  [q] Quit");

            draw_split_box_outline(ui, 1, term_cols, split_x, "SCORE & PROGRESS", "SOURCE & LATEST");

            /* Left box: BEST meter */
            {
                int meter_w = split_x - 20;
                char sbuf[24];
                if (meter_w > 18) {
                    meter_w = 18;
                }
                if (meter_w < 8) {
                    meter_w = 8;
                }
                draw_clipped_line(2, 3, split_x - 1, "BEST", A_BOLD);
                draw_segmented_meter(ui, 2, 8, meter_w, best_ratio, best_pair);
                snprintf(sbuf, sizeof(sbuf), "%5.2f/%-2d", best, challenge->marks);
                draw_clipped_line(2, 8 + meter_w + 3, split_x - 1, sbuf,
                                  ui_attr(ui, best_pair, A_BOLD));
            }

            /* Right box: Saved source + latest status */
            {
                int rx = split_x + 2;
                const char *latest_lbl = (progress != NULL && progress->has_latest)
                                             ? evaluator_attempt_status_str(progress->latest_status)
                                             : "NOT_ATTEMPTED";
                int lpair = (progress != NULL && progress->has_latest)
                                ? attempt_status_pair(progress->latest_status)
                                : PAIR_DIM;

                draw_clipped_line(2, rx, term_cols - 2, "SRC:", A_BOLD);
                draw_clipped_line(2, rx + 5, term_cols - 2,
                                  has_saved_source ? "Saved " : "Empty ",
                                  ui_attr(ui, has_saved_source ? PAIR_PASS : PAIR_WARN, A_BOLD));
                draw_clipped_line(2, rx + 11, term_cols - 2, "| ", ui_attr(ui, PAIR_DIM, A_DIM));
                draw_clipped_line(2, rx + 13, term_cols - 2, latest_lbl,
                                  ui_attr(ui, lpair, A_BOLD));
            }
        }

        for (int i = 0; i < body_rows; i++) {
            size_t idx = scroll_top + (size_t)i;
            chtype attr = A_NORMAL;
            if (idx >= lv.count) {
                break;
            }
            if (lv.kinds[idx] == 1) {
                attr = ui_attr(ui, PAIR_ACCENT, A_BOLD);
            } else if (lv.kinds[idx] == 2) {
                attr = ui_attr(ui, PAIR_WARN, A_BOLD);
            }
            draw_clipped_line(4 + i, 1, term_cols - 1, lv.lines[idx], attr);
        }

        refresh();
        ch_key = getch();
        if (ch_key == KEY_RESIZE || apply_scroll_key(ch_key, lv.count, body_rows, &scroll_top)) {
            continue;
        } else if (ch_key == 'e' || ch_key == 'E') {
            line_vec_free(&lv);
            return UI_ACTION_EDIT_VIM;
        } else if (ch_key == 'r' || ch_key == 'R') {
            line_vec_free(&lv);
            return UI_ACTION_RUN_EVALUATION;
        } else if (ch_key == 'b' || ch_key == 'B') {
            line_vec_free(&lv);
            return UI_ACTION_BACK;
        } else if (ch_key == 'q' || ch_key == 'Q') {
            line_vec_free(&lv);
            return UI_ACTION_QUIT;
        }
    }
}

static int build_result_lines(const Challenge *challenge,
                              const AttemptResult *result,
                              int wrap_cols,
                              LineVec *out_lv)
{
    char line[768];
    int test_limit = result->total_tests;

    if (test_limit > LABCHECK_MAX_TESTS) {
        test_limit = LABCHECK_MAX_TESTS;
    }

    snprintf(line, sizeof(line),
             "Status: %s | Passed: %d/%d | Marks: %.2f / %d | Warnings: %s",
             evaluator_attempt_status_str(result->status),
             result->passed_tests,
             result->total_tests,
             result->earned_marks,
             result->max_marks,
             result->has_warnings ? "Yes" : "No");
    if (line_vec_push_wrapped_kind(out_lv, line, wrap_cols, 0) != 0) {
        return -1;
    }

    if (result->summary[0] != '\0') {
        snprintf(line, sizeof(line), "Summary: %s", result->summary);
        if (line_vec_push_wrapped_kind(out_lv, line, wrap_cols, 0) != 0) {
            return -1;
        }
    }
    if (line_vec_push_kind(out_lv, "", 0) != 0) {
        return -1;
    }

    if (result->compile_diagnostics != NULL && result->compile_diagnostics[0] != '\0') {
        if (push_section_banner(out_lv, "Compiler Diagnostics", wrap_cols) != 0 ||
            line_vec_push_wrapped_kind(out_lv, result->compile_diagnostics, wrap_cols, 0) != 0 ||
            line_vec_push_kind(out_lv, "", 0) != 0) {
            return -1;
        }
    }

    if (result->status != ATTEMPT_COMPILE_ERROR) {
        if (push_section_banner(out_lv, "Per-Test Results", wrap_cols) != 0) {
            return -1;
        }
        for (int i = 0; i < test_limit; i++) {
            const TestResult *tr = &result->tests[i];
            int idx = (tr->test_index > 0) ? tr->test_index : (i + 1);
            int kind = (tr->status == TEST_PASS) ? 3 : 4;
            snprintf(line, sizeof(line),
                     "Test %02d: %-20s (exit=%d, sig=%d, %ld ms)%s%s",
                     idx,
                     evaluator_test_status_str(tr->status),
                     tr->exit_code,
                     tr->term_signal,
                     tr->elapsed_ms,
                     (tr->detail[0] != '\0') ? " - " : "",
                     tr->detail);
            if (line_vec_push_wrapped_kind(out_lv, line, wrap_cols, kind) != 0) {
                return -1;
            }
        }
    } else {
        if (line_vec_push_kind(out_lv, "No tests executed because compilation failed.", 4) != 0) {
            return -1;
        }
    }

    (void)challenge;
    return 0;
}

UiAction ui_show_attempt_result(UiContext *ui,
                                const Challenge *challenge,
                                const AttemptResult *result)
{
    size_t scroll_top = 0;
    int last_cols = -1;
    LineVec lv;

    if (ui == NULL || !ui->initialized || challenge == NULL || result == NULL) {
        return UI_ACTION_BACK;
    }

    memset(&lv, 0, sizeof(lv));

    for (;;) {
        int term_rows = 0;
        int term_cols = 0;
        int body_rows;
        int ch_key;

        if (!ensure_min_terminal_size(ui, &term_rows, &term_cols)) {
            line_vec_free(&lv);
            return UI_ACTION_QUIT;
        }

        if (term_cols != last_cols) {
            line_vec_free(&lv);
            if (build_result_lines(challenge, result, term_cols - 2, &lv) != 0) {
                line_vec_free(&lv);
                return UI_ACTION_QUIT;
            }
            last_cols = term_cols;
        }

        body_rows = term_rows - 5;
        if (body_rows < 1) {
            body_rows = 1;
        }
        if (lv.count <= (size_t)body_rows) {
            scroll_top = 0;
        } else if (scroll_top > lv.count - (size_t)body_rows) {
            scroll_top = lv.count - (size_t)body_rows;
        }

        erase();
        {
            char hdr_l[256];
            char hdr_r[48];
            char sid[32];
            char stitle[128];
            int split_x = (term_cols / 2) - 1;
            int vpair = attempt_status_pair(result->status);
            chtype rattr = ui_attr(ui, vpair, A_REVERSE | A_BOLD);
            double test_ratio = (result->total_tests > 0)
                                    ? ((double)result->passed_tests / (double)result->total_tests)
                                    : 0.0;
            double score_ratio = (result->max_marks > 0)
                                     ? (result->earned_marks / (double)result->max_marks)
                                     : 0.0;

            sanitize_inline_ascii(challenge->id, sid, sizeof(sid));
            sanitize_inline_ascii(challenge->title, stitle, sizeof(stitle));

            snprintf(hdr_l, sizeof(hdr_l), "Attempt Result - [%s] %s", sid, stitle);
            snprintf(hdr_r, sizeof(hdr_r), " [[ %s ]] ",
                     evaluator_attempt_status_str(result->status));
            draw_header_and_footer(ui, term_rows, term_cols, hdr_l, hdr_r, rattr,
                                   "[Up/Down/Pg] Scroll  [b] Question  [l] Challenge List  [q] Quit");

            draw_split_box_outline(ui, 1, term_cols, split_x, "TEST PASS METER", "SCORE METER");

            /* Left box: Pass count meter */
            {
                int meter_w = split_x - 20;
                char pbuf[24];
                int p_pair = (result->passed_tests == result->total_tests && result->total_tests > 0)
                                 ? PAIR_PASS
                                 : ((result->passed_tests > 0) ? PAIR_WARN : PAIR_ERR);
                if (meter_w > 18) {
                    meter_w = 18;
                }
                if (meter_w < 8) {
                    meter_w = 8;
                }
                draw_clipped_line(2, 3, split_x - 1, "PASS", A_BOLD);
                draw_segmented_meter(ui, 2, 8, meter_w, test_ratio, p_pair);
                snprintf(pbuf, sizeof(pbuf), "%2d/%-2d", result->passed_tests, result->total_tests);
                draw_clipped_line(2, 8 + meter_w + 3, split_x - 1, pbuf,
                                  ui_attr(ui, p_pair, A_BOLD));
            }

            /* Right box: Marks earned meter */
            {
                int rx = split_x + 2;
                int meter_w = (term_cols - 2) - (rx + 18);
                char mbuf[24];
                if (meter_w > 18) {
                    meter_w = 18;
                }
                if (meter_w < 8) {
                    meter_w = 8;
                }
                draw_clipped_line(2, rx, term_cols - 2, "SCORE", A_BOLD);
                draw_segmented_meter(ui, 2, rx + 6, meter_w, score_ratio, vpair);
                snprintf(mbuf, sizeof(mbuf), "%5.2f/%-2d", result->earned_marks, result->max_marks);
                draw_clipped_line(2, rx + 6 + meter_w + 3, term_cols - 2, mbuf,
                                  ui_attr(ui, vpair, A_BOLD));
            }
        }

        for (int i = 0; i < body_rows; i++) {
            size_t idx = scroll_top + (size_t)i;
            chtype attr = A_NORMAL;
            if (idx >= lv.count) {
                break;
            }
            if (lv.kinds[idx] == 1) {
                attr = ui_attr(ui, PAIR_ACCENT, A_BOLD);
            } else if (lv.kinds[idx] == 3) {
                attr = ui_attr(ui, test_status_pair(TEST_PASS), 0);
            } else if (lv.kinds[idx] == 4) {
                attr = ui_attr(ui, PAIR_ERR, 0);
            }
            draw_clipped_line(4 + i, 1, term_cols - 1, lv.lines[idx], attr);
        }

        refresh();
        ch_key = getch();
        if (ch_key == KEY_RESIZE || apply_scroll_key(ch_key, lv.count, body_rows, &scroll_top)) {
            continue;
        } else if (ch_key == 'b' || ch_key == 'B') {
            line_vec_free(&lv);
            return UI_ACTION_BACK;
        } else if (ch_key == 'l' || ch_key == 'L') {
            line_vec_free(&lv);
            return UI_ACTION_SELECT_CHALLENGE;
        } else if (ch_key == 'q' || ch_key == 'Q') {
            line_vec_free(&lv);
            return UI_ACTION_QUIT;
        }
    }
}

void ui_show_message(UiContext *ui,
                     const char *title,
                     const char *message,
                     bool is_error)
{
    int last_cols = -1;
    LineVec lv;

    if (ui == NULL || !ui->initialized) {
        return;
    }

    memset(&lv, 0, sizeof(lv));

    for (;;) {
        int term_rows = 0;
        int term_cols = 0;
        int body_rows;
        int ch_key;
        char hdr[256];
        char stitle[128];
        int pair = is_error ? PAIR_ERR : PAIR_WARN;

        if (!ensure_min_terminal_size(ui, &term_rows, &term_cols)) {
            line_vec_free(&lv);
            return;
        }

        if (term_cols != last_cols) {
            line_vec_free(&lv);
            if (line_vec_push_wrapped_kind(&lv,
                                           (message != NULL) ? message : "",
                                           term_cols - 6, 0) != 0) {
                line_vec_free(&lv);
                return;
            }
            last_cols = term_cols;
        }

        sanitize_inline_ascii((title != NULL) ? title : "LabCheck", stitle, sizeof(stitle));
        snprintf(hdr, sizeof(hdr), "%s: %s",
                 is_error ? "ERROR" : "NOTICE",
                 stitle);

        erase();
        draw_header_and_footer(ui, term_rows, term_cols, hdr,
                               is_error ? " [[ ERROR ]] " : " [[ NOTICE ]] ",
                               ui_attr(ui, pair, A_REVERSE | A_BOLD),
                               "[Enter / Space / b] Continue");

        {
            int box_top = 2;
            int max_msg_rows = term_rows - 6;
            int box_h;
            chtype battr = ui_attr(ui, pair, A_BOLD);

            if (max_msg_rows < 1) {
                max_msg_rows = 1;
            }
            body_rows = ((int)lv.count < max_msg_rows) ? (int)lv.count : max_msg_rows;
            if (body_rows < 1) {
                body_rows = 1;
            }
            box_h = body_rows + 2;

            attron((attr_t)ui_attr(ui, PAIR_DIM, A_DIM));
            mvhline(box_top, 2, '-', term_cols - 4);
            mvhline(box_top + box_h - 1, 2, '-', term_cols - 4);
            for (int rr = box_top + 1; rr < box_top + box_h - 1; rr++) {
                mvaddch(rr, 2, '|');
                mvaddch(rr, term_cols - 3, '|');
            }
            mvaddch(box_top, 2, '+');
            mvaddch(box_top, term_cols - 3, '+');
            mvaddch(box_top + box_h - 1, 2, '+');
            mvaddch(box_top + box_h - 1, term_cols - 3, '+');
            attroff((attr_t)ui_attr(ui, PAIR_DIM, A_DIM));

            draw_clipped_line(box_top, 4, term_cols - 4,
                              is_error ? " SYSTEM ERROR " : " SYSTEM NOTICE ", battr);

            for (int i = 0; i < body_rows && (size_t)i < lv.count; i++) {
                draw_clipped_line(box_top + 1 + i, 4, term_cols - 4, lv.lines[i], 0);
            }
        }

        refresh();
        ch_key = getch();
        if (ch_key == KEY_RESIZE) {
            continue;
        }
        if (ch_key == '\n' || ch_key == '\r' || ch_key == KEY_ENTER ||
            ch_key == ' ' || ch_key == 'b' || ch_key == 'B' ||
            ch_key == 'q' || ch_key == 'Q') {
            line_vec_free(&lv);
            return;
        }
    }
}
```

## `src/verify_main.c` (339 lines)

```c
#include "challenge.h"
#include "common.h"
#include "evaluator.h"

#include <dirent.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define VERIFY_DIAG_EXCERPT_MAX 1024U

static int join_two_paths(char *dst, size_t dst_size, const char *base, const char *leaf)
{
    size_t blen;
    size_t llen;
    bool has_slash;
    size_t need;

    if (dst == NULL || dst_size == 0 || base == NULL || leaf == NULL) {
        return -1;
    }
    blen = strlen(base);
    llen = strlen(leaf);
    has_slash = (blen > 0 && base[blen - 1U] == '/');
    need = blen + (has_slash ? 0U : 1U) + llen + 1U;
    if (need > dst_size) {
        return -1;
    }
    memcpy(dst, base, blen);
    if (!has_slash) {
        dst[blen++] = '/';
    }
    memcpy(dst + blen, leaf, llen + 1U);
    return 0;
}

static int resolve_abs_path(const char *cwd,
                            const char *path,
                            char *out_abs,
                            size_t out_size)
{
    if (path == NULL || path[0] == '\0' || out_abs == NULL || out_size == 0) {
        return -1;
    }
    if (path[0] == '/') {
        size_t len = strlen(path);
        if (len >= out_size) {
            return -1;
        }
        memcpy(out_abs, path, len + 1U);
        return 0;
    }
    if (cwd == NULL || cwd[0] != '/') {
        return -1;
    }
    return join_two_paths(out_abs, out_size, cwd, path);
}

static int cleanup_temp_tree(const char *path, int depth, int *first_errno)
{
    struct stat st;

    if (depth > LABCHECK_CLEANUP_MAX_DEPTH) {
        if (*first_errno == 0) {
            *first_errno = ELOOP;
        }
        return -1;
    }
    if (lstat(path, &st) != 0) {
        if (errno == ENOENT) {
            return 0;
        }
        if (*first_errno == 0) {
            *first_errno = errno;
        }
        return -1;
    }
    if (!S_ISDIR(st.st_mode)) {
        if (unlink(path) != 0 && errno != ENOENT) {
            if (*first_errno == 0) {
                *first_errno = errno;
            }
            return -1;
        }
        return 0;
    }

    {
        DIR *dir = opendir(path);
        struct dirent *ent;
        int rc = 0;

        if (dir == NULL) {
            if (errno == ENOENT) {
                return 0;
            }
            if (*first_errno == 0) {
                *first_errno = errno;
            }
            return -1;
        }

        for (;;) {
            char child[LABCHECK_PATH_MAX + 512];
            errno = 0;
            ent = readdir(dir);
            if (ent == NULL) {
                if (errno != 0) {
                    if (*first_errno == 0) {
                        *first_errno = errno;
                    }
                    rc = -1;
                }
                break;
            }
            if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
                continue;
            }
            if (join_two_paths(child, sizeof(child), path, ent->d_name) != 0) {
                if (*first_errno == 0) {
                    *first_errno = ENAMETOOLONG;
                }
                rc = -1;
                continue;
            }
            if (cleanup_temp_tree(child, depth + 1, first_errno) != 0) {
                rc = -1;
            }
        }

        if (closedir(dir) != 0) {
            if (*first_errno == 0) {
                *first_errno = errno;
            }
            rc = -1;
        }
        if (rmdir(path) != 0 && errno != ENOENT) {
            if (*first_errno == 0) {
                *first_errno = errno;
            }
            rc = -1;
        }
        return rc;
    }
}

static void print_bounded_diagnostics(const char *challenge_id, const char *diag)
{
    size_t len;
    size_t show_len;

    if (diag == NULL || diag[0] == '\0') {
        return;
    }
    len = strnlen(diag, LABCHECK_DIAG_MAX);
    show_len = (len > VERIFY_DIAG_EXCERPT_MAX) ? VERIFY_DIAG_EXCERPT_MAX : len;

    printf("  [%s] compile diagnostics:\n", challenge_id);
    if (show_len > 0) {
        (void)fwrite(diag, 1U, show_len, stdout);
        if (diag[show_len - 1U] != '\n') {
            putchar('\n');
        }
    }
    if (len > VERIFY_DIAG_EXCERPT_MAX) {
        printf("  [%s] ... (diagnostics excerpt truncated)\n", challenge_id);
    }
}

static void print_failure_details(const Challenge *ch, const AttemptResult *res)
{
    if (res->compile_diagnostics != NULL && res->compile_diagnostics[0] != '\0') {
        print_bounded_diagnostics(ch->id, res->compile_diagnostics);
    }
    if (res->status == ATTEMPT_INFRA_ERROR && res->summary[0] != '\0') {
        printf("  [%s] detail: %s\n", ch->id, res->summary);
    }
    if (res->status != ATTEMPT_COMPILE_ERROR) {
        int limit = res->total_tests;
        if (limit > LABCHECK_MAX_TESTS) {
            limit = LABCHECK_MAX_TESTS;
        }
        for (int t = 0; t < limit; t++) {
            const TestResult *tr = &res->tests[t];
            if (tr->status != TEST_PASS) {
                printf("  [%s] test %d: %s",
                       ch->id,
                       (tr->test_index > 0) ? tr->test_index : (t + 1),
                       evaluator_test_status_str(tr->status));
                if (tr->detail[0] != '\0') {
                    printf(" (%s)", tr->detail);
                }
                putchar('\n');
            }
        }
    }
}

int main(int argc, char **argv)
{
    const char *challenges_root = "data/challenges";
    char cwd[LABCHECK_PATH_MAX];
    char err_buf[LABCHECK_TEST_DETAIL_MAX];
    ChallengeList list;
    char temp_template[] = "/tmp/labcheck-verify-XXXXXX";
    char *temp_root = NULL;
    bool temp_created = false;
    size_t accepted_count = 0;
    size_t failed_count = 0;
    bool cleanup_ok = true;
    int cleanup_errno = 0;
    int exit_code = 1;

    memset(&list, 0, sizeof(list));
    memset(err_buf, 0, sizeof(err_buf));

    if (argc == 2) {
        if (argv[1][0] == '\0') {
            fprintf(stderr, "Usage: %s [challenges_root]\n", argv[0]);
            return 1;
        }
        challenges_root = argv[1];
    } else if (argc > 2) {
        fprintf(stderr, "Usage: %s [challenges_root]\n", argv[0]);
        return 1;
    }

    if (getcwd(cwd, sizeof(cwd)) == NULL) {
        fprintf(stderr, "Verification failed: getcwd() failed: %s\n", strerror(errno));
        return 1;
    }

    if (challenge_load_all(challenges_root, &list, err_buf, sizeof(err_buf)) != 0) {
        fprintf(stderr, "Verification failed: %s\n",
                (err_buf[0] != '\0') ? err_buf : "failed to load challenge bundles");
        challenge_list_free(&list);
        return 1;
    }

    if (list.count == 0) {
        fprintf(stderr, "Verification failed: no challenge bundles found in '%s'\n",
                challenges_root);
        challenge_list_free(&list);
        return 1;
    }

    temp_root = mkdtemp(temp_template);
    if (temp_root == NULL) {
        fprintf(stderr, "Verification failed: mkdtemp() failed: %s\n", strerror(errno));
        challenge_list_free(&list);
        return 1;
    }
    temp_created = true;

    for (size_t i = 0; i < list.count; i++) {
        const Challenge *ch = &list.items[i];
        char abs_src[LABCHECK_PATH_MAX];
        char bin_path[LABCHECK_PATH_MAX];
        char bin_name[48];
        AttemptResult res;
        int eval_rc;
        const char *compile_state;

        if (resolve_abs_path(cwd, ch->reference_path, abs_src, sizeof(abs_src)) != 0) {
            printf("%s  compile=INFRA_ERROR  tests=0/%d  status=%s\n",
                   ch->id, ch->test_count,
                   evaluator_attempt_status_str(ATTEMPT_INFRA_ERROR));
            printf("  [%s] detail: reference source path exceeds LABCHECK_PATH_MAX\n", ch->id);
            failed_count++;
            continue;
        }

        if (snprintf(bin_name, sizeof(bin_name), "ref_%zu", i) < 0 ||
            join_two_paths(bin_path, sizeof(bin_path), temp_root, bin_name) != 0) {
            printf("%s  compile=INFRA_ERROR  tests=0/%d  status=%s\n",
                   ch->id, ch->test_count,
                   evaluator_attempt_status_str(ATTEMPT_INFRA_ERROR));
            printf("  [%s] detail: output binary path overflow\n", ch->id);
            failed_count++;
            continue;
        }

        eval_rc = evaluator_evaluate_submission(ch, abs_src, bin_path, temp_root, &res);

        if (unlink(bin_path) != 0 && errno != ENOENT) {
            cleanup_ok = false;
            if (cleanup_errno == 0) {
                cleanup_errno = errno;
            }
        }

        if (eval_rc != 0 || res.status == ATTEMPT_INFRA_ERROR) {
            compile_state = "INFRA_ERROR";
        } else if (res.status == ATTEMPT_COMPILE_ERROR) {
            compile_state = "FAIL";
        } else {
            compile_state = "PASS";
        }

        printf("%s  compile=%s  tests=%d/%d  status=%s\n",
               ch->id,
               compile_state,
               res.passed_tests,
               res.total_tests,
               evaluator_attempt_status_str(res.status));

        if (eval_rc == 0 && res.status == ATTEMPT_ACCEPTED) {
            accepted_count++;
        } else {
            failed_count++;
            print_failure_details(ch, &res);
        }

        attempt_result_free(&res);
    }

    if (temp_created) {
        if (cleanup_temp_tree(temp_root, 0, &cleanup_errno) != 0) {
            cleanup_ok = false;
            fprintf(stderr, "Verification cleanup failed for '%s': %s\n",
                    temp_root, strerror(cleanup_errno));
        }
    }

    challenge_list_free(&list);

    printf("Overall: %zu bundles, %zu accepted, %zu failed — %s\n",
           accepted_count + failed_count,
           accepted_count,
           failed_count,
           (failed_count == 0 && cleanup_ok) ? "PASS" : "FAIL");

    exit_code = (failed_count == 0 && cleanup_ok) ? 0 : 1;
    return exit_code;
}
```
