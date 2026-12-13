#ifndef LABCHECK_COMPILER_H
#define LABCHECK_COMPILER_H

#include "common.h"

#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>

/* Parameters for compiling one C11 submission or reference solution with GCC. */
typedef struct {
    const char *source_path; /* Borrowed pointer: absolute path to .c source file. */
    const char *output_path; /* Borrowed pointer: absolute path for output binary. */
    const char *diag_dir;    /* Borrowed pointer: parent-owned directory for temporary diagnostic capture (optional, may be NULL). */
    int timeout_ms;          /* Wall-clock timeout in ms; <= 0 uses LABCHECK_COMPILE_TIMEOUT_MS. */
    uid_t run_uid;             /* 0 = compile as caller UID (legacy). Non-zero drops the
                                  GCC child to this UID after setup (sandbox compiler
                                  isolation, Gate D2); fail-closed unless caller is root. */
    gid_t run_gid;             /* Drop target GID; must be non-zero iff run_uid != 0. */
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
