#ifndef LABCHECK_PROCESS_RUNNER_H
#define LABCHECK_PROCESS_RUNNER_H

#include "common.h"

#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>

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
    uid_t run_uid;               /* 0 = run child as caller UID (legacy/local CLI).
                                    Non-zero requests a fail-closed privilege drop in the
                                    child after rlimits; honored only when the caller
                                    runs as root (euid 0), otherwise infra_error. */
    gid_t run_gid;               /* Drop target GID; must be non-zero iff run_uid != 0. */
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
