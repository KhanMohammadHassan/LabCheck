/* Privilege-drop helpers (setgroups/setresgid/setresuid) are exposed by
 * glibc under _GNU_SOURCE/_DEFAULT_SOURCE, which the project-wide
 * -D_POSIX_C_SOURCE=200809L does not enable. Scope the wider feature set
 * to this translation unit only; other files keep strict POSIX visibility.
 * (_GNU_SOURCE specifically gates setresuid/setresgid on glibc.) */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif
#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE 1
#endif
#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE 700
#endif

#include "process_runner.h"

#include <dirent.h>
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

/* Fork/thread-bomb supervision for dropped-UID runs: gVisor (systrap)
 * does not fail fork() cleanly at resource exhaustion — the sentry can
 * die creating host threads at the cgroup pids wall (verified live).
 * The worker therefore counts the dropped UID's tasks in /proc on each
 * wait poll and kills the process group itself past this threshold,
 * reported as a timeout. Legit lab programs use 1-2 tasks. */
#define LABCHECK_DROP_MAX_TASKS 32

static int count_tasks_for_uid(uid_t want_uid)
{
    DIR *proc = opendir("/proc");
    struct dirent *de;
    int count = 0;

    if (proc == NULL) {
        return -1;
    }
    while ((de = readdir(proc)) != NULL) {
        char path[320];
        char line[256];
        FILE *f;
        uid_t ruid = (uid_t)-1;

        if (de->d_name[0] < '0' || de->d_name[0] > '9') {
            continue;
        }
        if (snprintf(path, sizeof(path), "/proc/%s/status", de->d_name) >= (int)sizeof(path)) {
            continue;
        }
        f = fopen(path, "r");
        if (f == NULL) {
            continue;
        }
        {
            long threads = 1;

            while (fgets(line, sizeof(line), f) != NULL) {
                if (strncmp(line, "Uid:", 4) == 0) {
                    unsigned int parsed = 0;
                    if (sscanf(line + 4, "%u", &parsed) == 1) {
                        ruid = (uid_t)parsed;
                    }
                } else if (strncmp(line, "Threads:", 8) == 0) {
                    long parsed_threads = 1;
                    if (sscanf(line + 8, "%ld", &parsed_threads) == 1 && parsed_threads > 0) {
                        threads = parsed_threads;
                    }
                }
            }
            (void)fclose(f);
            if (ruid == want_uid) {
                count += (int)threads;
            }
        }
    }
    (void)closedir(proc);
    return count;
}

/* Unconditional UID-wide reap after every dropped-UID test (Gate D2/B2):
 * a setsid() child escapes the process group and would otherwise survive
 * exit(0) into the next test in the same compile-once container (verified
 * live). A short-lived helper drops to the student UID and kill(-1)sigkills
 * every task that UID may signal; the parent then verifies /proc is clean
 * for that UID (counting threads) before the next test may start. */
static int reap_uid_survivors(uid_t uid, gid_t gid)
{
    for (int attempt = 0; attempt < 2; attempt++) {
        pid_t helper;
        int st = 0;

        if (count_tasks_for_uid(uid) == 0) {
            return 0;
        }
        helper = fork();
        if (helper == 0) {
            if (setgroups(0, NULL) != 0 ||
                setresgid(gid, gid, gid) != 0 ||
                setresuid(uid, uid, uid) != 0) {
                _exit(126);
            }
            (void)kill(-1, SIGKILL);
            _exit(0);
        }
        if (helper < 0) {
            return -1;
        }
        while (waitpid(helper, &st, 0) == -1 && errno == EINTR) {
        }
        for (int i = 0; i < 100; i++) {
            struct timespec ts;

            if (count_tasks_for_uid(uid) == 0) {
                return 0;
            }
            ts.tv_sec = 0;
            ts.tv_nsec = 5000000L;
            (void)nanosleep(&ts, NULL);
        }
    }
    return count_tasks_for_uid(uid) == 0 ? 0 : -1;
}

static int wait_child_with_timeout(pid_t pid,
                                   long timeout_ms,
                                   const struct timespec *t_start,
                                   int *out_status,
                                   bool *out_timed_out,
                                   long *out_elapsed_ms,
                                   uid_t count_uid)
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

        if (count_uid != 0 && count_tasks_for_uid(count_uid) > LABCHECK_DROP_MAX_TASKS) {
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
            {
                struct timespec t_end;
                if (clock_gettime(CLOCK_MONOTONIC, &t_end) == 0) {
                    *out_elapsed_ms = elapsed_ms_between(t_start, &t_end);
                }
            }
            *out_status = status;
            return 0;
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
    uid_t run_uid;
    gid_t run_gid;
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

    /* Privilege-drop requests are fail-closed: a non-root caller can never
     * satisfy a drop, and uid/gid must be specified as a consistent pair. */
    if ((req->run_uid == 0) != (req->run_gid == 0)) {
        out_result->infra_error = true;
        return -1;
    }
    if (req->run_uid != 0 && geteuid() != 0) {
        out_result->infra_error = true;
        return -1;
    }

    memcpy(bin_buf, req->binary_path, strlen(req->binary_path) + 1U);
    memcpy(parent_buf, req->temp_parent_dir, strlen(req->temp_parent_dir) + 1U);
    run_uid = req->run_uid;
    run_gid = req->run_gid;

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

    /* When the child will drop privileges, hand it ownership of its own
     * work/ directory; capture/ stays parent-only (the child reaches its
     * stdout/stderr through inherited file descriptors, not paths). */
    if (run_uid != 0 && chown(work_dir, run_uid, run_gid) != 0) {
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

        /* Optional fail-closed privilege drop (sandbox Stage 1 only).
         * Parent validation already guaranteed run_uid/run_gid are a
         * consistent pair and that this process started as root, so any
         * failure here aborts before exec rather than running privileged. */
        if (run_uid != 0) {
            uid_t ruid_v = 0, euid_v = 0, suid_v = 0;
            gid_t rgid_v = 0, egid_v = 0, sgid_v = 0;
            char home_var[LABCHECK_DIR_MAX + 16];
            char tmpdir_var[LABCHECK_DIR_MAX + 16];
            char *const envp[] = {
                "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin",
                home_var,
                tmpdir_var,
                "LANG=C.UTF-8",
                "LC_ALL=C.UTF-8",
                NULL
            };

            (void)snprintf(home_var, sizeof(home_var), "HOME=%s", work_dir);
            (void)snprintf(tmpdir_var, sizeof(tmpdir_var), "TMPDIR=%s", work_dir);
            (void)prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0);
            if (setgroups(0, NULL) != 0 ||
                setresgid(run_gid, run_gid, run_gid) != 0 ||
                setresuid(run_uid, run_uid, run_uid) != 0) {
                int e = errno;
                fail_msg = "labcheck: child privilege drop failed\n";
                (void)write_all_fd(STDERR_FILENO, fail_msg, strlen(fail_msg));
                (void)write_all_fd(err_pipe[1], &e, sizeof(e));
                _exit(126);
            }
            if (getresuid(&ruid_v, &euid_v, &suid_v) != 0 ||
                getresgid(&rgid_v, &egid_v, &sgid_v) != 0 ||
                ruid_v != run_uid || euid_v != run_uid || suid_v != run_uid ||
                rgid_v != run_gid || egid_v != run_gid || sgid_v != run_gid) {
                int e = EPERM;
                fail_msg = "labcheck: child privilege drop unverified\n";
                (void)write_all_fd(STDERR_FILENO, fail_msg, strlen(fail_msg));
                (void)write_all_fd(err_pipe[1], &e, sizeof(e));
                _exit(126);
            }
            (void)prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_CLEAR_ALL, 0, 0, 0);
            (void)umask(0077);
            /* Cap student processes/threads for the dropped UID so a fork
             * bomb fails fork() cleanly here instead of exhausting the
             * runtime (verified: under gVisor --pids-limit alone lets the
             * sentry die at thread creation). 32 is far above any legit
             * single-file C11 lab program. Fail closed if unsupported. */
            {
                struct rlimit nproc_lim;

                nproc_lim.rlim_cur = 32;
                nproc_lim.rlim_max = 32;
                if (setrlimit(RLIMIT_NPROC, &nproc_lim) != 0) {
                    int e = errno;
                    fail_msg = "labcheck: child nproc limit failed\n";
                    (void)write_all_fd(STDERR_FILENO, fail_msg, strlen(fail_msg));
                    (void)write_all_fd(err_pipe[1], &e, sizeof(e));
                    _exit(126);
                }
            }
            /* Allowlist environment via execve below (Gate D2/B5): no
             * inherited LD_*, GCONV_PATH, MALLOC_TRACE or runtime vars. */
            (void)execve(bin_buf, argv, envp);
        } else {
            (void)execv(bin_buf, argv);
        }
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

    {
        int wait_rc = wait_child_with_timeout(pid, timeout_ms, &t_start, &status, &timed_out, &elapsed_ms, run_uid);

        /* Reap before reading streams/artifacts so a survivor cannot tamper
         * with captured outputs and cannot leak into the next batch test. */
        if (run_uid != 0 && reap_uid_survivors(run_uid, run_gid) != 0) {
            out_result->infra_error = true;
            goto cleanup;
        }
        if (wait_rc != 0) {
            out_result->infra_error = true;
            goto cleanup;
        }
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
