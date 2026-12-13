/* GCC-child privilege drop (setgroups/setresuid, execvpe) needs GNU
 * visibility; the project-wide -D_POSIX_C_SOURCE=200809L hides them. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif
#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE 1
#endif
#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE 700
#endif

#include "compiler.h"

#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <limits.h>
#include <linux/capability.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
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
    /* Fail-closed compiler drop validation (Gate D2): consistent uid/gid
     * pair, and a drop is only satisfiable by a root caller. */
    if ((req->run_uid == 0) != (req->run_gid == 0)) {
        out_result->infra_error = true;
        return -1;
    }
    if (req->run_uid != 0 && geteuid() != 0) {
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
        /* Align GCC-version behavior (M14-B decision): GCC 15 errors on
         * implicit declarations by default, GCC 13 only warns — without
         * this flag the same student code compiles in the sandbox but
         * fails on the host CLI. Explicit -Werror makes both strict. */
        char arg_werror_implicit[] = "-Werror=implicit-function-declaration";
        char arg_o[] = "-o";
        char arg_lm[] = "-lm";
        char *const argv[] = {
            arg_gcc, arg_std, arg_wall, arg_wextra, arg_pedantic,
            arg_o0, arg_g, arg_ssp, arg_werror_implicit,
            src_buf, arg_o, out_buf, arg_lm, NULL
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

        if (req->run_uid != 0) {
            /* Gate D2 compiler isolation: GCC processes attacker source, so
             * it must never run as the privileged worker. Drop to the
             * dedicated compiler UID with zero capabilities, no_new_privs,
             * an allowlisted environment, and bounded resources. The
             * parent validation guaranteed euid==0 before fork; any
             * failure here reports via err_pipe (parent marks infra). */
            char home_var[LABCHECK_DIR_MAX + 16];
            char tmpdir_var[LABCHECK_DIR_MAX + 16];
            uid_t ru = 0, eu = 0, su = 0;
            gid_t rg = 0, eg = 0, sg = 0;
            struct rlimit rl;
            char *const envp[] = {
                "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin",
                home_var,
                tmpdir_var,
                "LANG=C.UTF-8",
                "LC_ALL=C.UTF-8",
                NULL
            };

            (void)snprintf(home_var, sizeof(home_var), "HOME=%s", diag_base);
            (void)snprintf(tmpdir_var, sizeof(tmpdir_var), "TMPDIR=%s", diag_base);
            (void)prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0);
            if (setgroups(0, NULL) != 0 ||
                setresgid(req->run_gid, req->run_gid, req->run_gid) != 0 ||
                setresuid(req->run_uid, req->run_uid, req->run_uid) != 0) {
                int e = errno;
                (void)write_all_fd(err_pipe[1], &e, sizeof(e));
                _exit(127);
            }
            if (getresuid(&ru, &eu, &su) != 0 || getresgid(&rg, &eg, &sg) != 0 ||
                ru != req->run_uid || eu != req->run_uid || su != req->run_uid ||
                rg != req->run_gid || eg != req->run_gid || sg != req->run_gid) {
                int e = EPERM;
                (void)write_all_fd(err_pipe[1], &e, sizeof(e));
                _exit(127);
            }
            (void)prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_CLEAR_ALL, 0, 0, 0);
            rl.rlim_cur = 32;
            rl.rlim_max = 32;
            if (setrlimit(RLIMIT_NPROC, &rl) != 0) {
                int e = errno;
                (void)write_all_fd(err_pipe[1], &e, sizeof(e));
                _exit(127);
            }
            rl.rlim_cur = 256;
            rl.rlim_max = 256;
            if (setrlimit(RLIMIT_NOFILE, &rl) != 0) {
                int e = errno;
                (void)write_all_fd(err_pipe[1], &e, sizeof(e));
                _exit(127);
            }
            rl.rlim_cur = (rlim_t)((timeout_ms + 999L) / 1000L + 1L);
            rl.rlim_max = rl.rlim_cur;
            if (setrlimit(RLIMIT_CPU, &rl) != 0) {
                int e = errno;
                (void)write_all_fd(err_pipe[1], &e, sizeof(e));
                _exit(127);
            }
            /* Address-space cap aligned with the container memory limit:
             * without it, a header like /dev/zero balloons cc1 until the
             * cgroup OOM-kills the whole container (exit 137, verified);
             * with it GCC fails cleanly as a compile error. Normal
             * compiles are unaffected (verified at 256 MiB too). */
            rl.rlim_cur = (rlim_t)512U * 1024U * 1024U;
            rl.rlim_max = rl.rlim_cur;
            if (setrlimit(RLIMIT_AS, &rl) != 0) {
                int e = errno;
                (void)write_all_fd(err_pipe[1], &e, sizeof(e));
                _exit(127);
            }
            rl.rlim_cur = (rlim_t)64U * 1024U * 1024U;
            rl.rlim_max = rl.rlim_cur;
            if (setrlimit(RLIMIT_FSIZE, &rl) != 0) {
                int e = errno;
                (void)write_all_fd(err_pipe[1], &e, sizeof(e));
                _exit(127);
            }
            (void)execvpe("gcc", argv, envp);
        } else {
            (void)execvp("gcc", argv);
        }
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
