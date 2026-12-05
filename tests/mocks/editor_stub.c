#include "editor_stub_ctrl.h"
#include "ui_stub_ctrl.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static EditorStubMode g_mode = EDITOR_STUB_WRITE_CODE;
static char g_code[4096];
static int g_open_calls = 0;
static int g_suspend_balance = 0;

void editor_stub_reset(void)
{
    g_mode = EDITOR_STUB_WRITE_CODE;
    g_code[0] = '\0';
    g_open_calls = 0;
    g_suspend_balance = 0;
}

void editor_stub_set_mode(EditorStubMode mode, const char *code_to_write)
{
    g_mode = mode;
    if (code_to_write != NULL) {
        size_t len = strlen(code_to_write);
        if (len >= sizeof(g_code)) {
            len = sizeof(g_code) - 1U;
        }
        memcpy(g_code, code_to_write, len);
        g_code[len] = '\0';
    } else {
        g_code[0] = '\0';
    }
}

int editor_stub_open_calls(void)
{
    return g_open_calls;
}

int editor_stub_suspend_balance_at_open(void)
{
    return g_suspend_balance;
}

bool editor_check_vim_available(void)
{
    return true;
}

int editor_ensure_source_file(const char *abs_source_path,
                              char *err_buf,
                              size_t err_buf_size)
{
    struct stat lst;
    int fd;

    if (err_buf != NULL && err_buf_size > 0) {
        err_buf[0] = '\0';
    }
    if (abs_source_path == NULL || abs_source_path[0] != '/') {
        return -1;
    }
    if (lstat(abs_source_path, &lst) == 0) {
        return S_ISREG(lst.st_mode) ? 0 : -1;
    }
    if (errno != ENOENT) {
        return -1;
    }
    fd = open(abs_source_path, O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd < 0) {
        return -1;
    }
    (void)close(fd);
    return 0;
}

int editor_open_vim(const char *abs_source_path,
                    EditorResult *out_result)
{
    const UiStubStats *st = ui_stub_stats();
    struct stat fst;

    if (out_result == NULL || abs_source_path == NULL || abs_source_path[0] != '/') {
        return -1;
    }
    memset(out_result, 0, sizeof(*out_result));
    g_open_calls++;
    g_suspend_balance = st->suspend_calls - st->resume_calls;

    if (g_mode == EDITOR_STUB_EXEC_FAIL) {
        out_result->kind = EDITOR_EXIT_EXEC_FAILED;
        out_result->exit_code = -1;
        snprintf(out_result->message, sizeof(out_result->message), "mock execvp fail");
        if (stat(abs_source_path, &fst) == 0) {
            out_result->file_exists_after = true;
            out_result->file_non_empty = (fst.st_size > 0);
        }
        return 0;
    }
    if (g_mode == EDITOR_STUB_SIGNAL) {
        out_result->kind = EDITOR_EXIT_SIGNALED;
        out_result->exit_code = -1;
        out_result->term_signal = SIGTERM;
        snprintf(out_result->message, sizeof(out_result->message), "mock signal");
        if (stat(abs_source_path, &fst) == 0) {
            out_result->file_exists_after = true;
            out_result->file_non_empty = (fst.st_size > 0);
        }
        return 0;
    }
    if (g_mode == EDITOR_STUB_NONZERO_EMPTY) {
        out_result->kind = EDITOR_EXIT_NORMAL;
        out_result->exit_code = 1;
        out_result->file_exists_after = true;
        out_result->file_non_empty = false;
        out_result->file_modified = false;
        return 0;
    }
    if (g_mode == EDITOR_STUB_WRITE_CODE) {
        FILE *fp = fopen(abs_source_path, "wb");
        if (fp == NULL) {
            out_result->kind = EDITOR_EXIT_INFRA_ERROR;
            out_result->exit_code = -1;
            return -1;
        }
        fwrite(g_code, 1, strlen(g_code), fp);
        fclose(fp);
        out_result->kind = EDITOR_EXIT_NORMAL;
        out_result->exit_code = 0;
        out_result->file_exists_after = true;
        out_result->file_non_empty = (strlen(g_code) > 0);
        out_result->file_modified = true;
        return 0;
    }

    /* EDITOR_STUB_NO_CHANGE */
    out_result->kind = EDITOR_EXIT_NORMAL;
    out_result->exit_code = 0;
    if (stat(abs_source_path, &fst) == 0) {
        out_result->file_exists_after = true;
        out_result->file_non_empty = (fst.st_size > 0);
    }
    out_result->file_modified = false;
    return 0;
}
