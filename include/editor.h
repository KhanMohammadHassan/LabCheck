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
