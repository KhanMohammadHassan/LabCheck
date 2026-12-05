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
