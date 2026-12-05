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
