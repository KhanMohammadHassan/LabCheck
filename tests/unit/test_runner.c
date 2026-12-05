#include "process_runner.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define ASSERT_TRUE(cond)                                                     \
    do {                                                                      \
        if (!(cond)) {                                                        \
            fprintf(stderr, "ASSERT_TRUE failed at %s:%d: %s\n",              \
                    __FILE__, __LINE__, #cond);                               \
            return 1;                                                         \
        }                                                                     \
    } while (0)

#define ASSERT_EQ_INT(expected, actual)                                       \
    do {                                                                      \
        int _exp = (expected);                                                \
        int _act = (actual);                                                  \
        if (_exp != _act) {                                                   \
            fprintf(stderr, "ASSERT_EQ_INT failed at %s:%d: expected %d, "    \
                            "got %d\n", __FILE__, __LINE__, _exp, _act);      \
            return 1;                                                         \
        }                                                                     \
    } while (0)

static int join_path(char *dst, size_t dst_size, const char *base, const char *leaf)
{
    size_t blen = strlen(base);
    size_t llen = strlen(leaf);
    bool has_slash = (blen > 0 && base[blen - 1] == '/');
    size_t need = blen + (has_slash ? 0U : 1U) + llen + 1U;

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

static int remove_tree(const char *path)
{
    struct stat st;
    if (lstat(path, &st) != 0) {
        return (errno == ENOENT) ? 0 : -1;
    }
    if (!S_ISDIR(st.st_mode)) {
        return unlink(path);
    }
    {
        DIR *dir = opendir(path);
        struct dirent *ent;
        int rc = 0;
        if (dir == NULL) {
            return -1;
        }
        while ((ent = readdir(dir)) != NULL) {
            char child[LABCHECK_PATH_MAX + 512];
            if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
                continue;
            }
            if (join_path(child, sizeof(child), path, ent->d_name) != 0) {
                rc = -1;
                continue;
            }
            if (remove_tree(child) != 0) {
                rc = -1;
            }
        }
        closedir(dir);
        if (rmdir(path) != 0) {
            rc = -1;
        }
        return rc;
    }
}

static int count_open_fds(void)
{
    int count = 0;
    for (int fd = 0; fd < LABCHECK_MAX_FD_CLOSE; fd++) {
        if (fcntl(fd, F_GETFD) != -1 || errno != EBADF) {
            count++;
        }
    }
    return count;
}

static int count_dir_entries(const char *dir_path)
{
    DIR *dir = opendir(dir_path);
    struct dirent *ent;
    int count = 0;

    if (dir == NULL) {
        return -1;
    }
    while ((ent = readdir(dir)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
            continue;
        }
        count++;
    }
    closedir(dir);
    return count;
}

static int write_text_file(const char *path, const char *text)
{
    FILE *fp = fopen(path, "wb");
    size_t len;

    if (fp == NULL) {
        return -1;
    }
    len = strlen(text);
    if (len > 0 && fwrite(text, 1, len, fp) != len) {
        fclose(fp);
        return -1;
    }
    if (fclose(fp) != 0) {
        return -1;
    }
    return 0;
}

/* Test-local GCC invocation via fork/execvp so test_runner links only process_runner.o. */
static int build_test_fixture(const char *src_path, const char *out_bin)
{
    pid_t pid = fork();
    int status = 0;

    if (pid < 0) {
        return -1;
    }
    if (pid == 0) {
        char src_copy[LABCHECK_PATH_MAX];
        char out_copy[LABCHECK_PATH_MAX];
        char arg_gcc[] = "gcc";
        char arg_std[] = "-std=c11";
        char arg_wall[] = "-Wall";
        char arg_wextra[] = "-Wextra";
        char arg_pedantic[] = "-pedantic";
        char arg_o0[] = "-O0";
        char arg_o[] = "-o";
        char *const argv[] = {
            arg_gcc, arg_std, arg_wall, arg_wextra, arg_pedantic,
            arg_o0, src_copy, arg_o, out_copy, NULL
        };
        if (strlen(src_path) >= sizeof(src_copy) || strlen(out_bin) >= sizeof(out_copy)) {
            _exit(127);
        }
        memcpy(src_copy, src_path, strlen(src_path) + 1U);
        memcpy(out_copy, out_bin, strlen(out_bin) + 1U);
        execvp("gcc", argv);
        _exit(127);
    }
    while (waitpid(pid, &status, 0) == -1 && errno == EINTR) {
    }
    return (WIFEXITED(status) && WEXITSTATUS(status) == 0) ? 0 : -1;
}

static ResourceLimits default_limits(void)
{
    ResourceLimits lim;
    lim.timeout_ms = LABCHECK_DEFAULT_TIMEOUT_MS;
    lim.memory_limit_mb = LABCHECK_DEFAULT_MEM_LIMIT_MB;
    lim.output_limit_bytes = LABCHECK_DEFAULT_OUTPUT_LIMIT_BYTES;
    lim.max_open_fds = LABCHECK_DEFAULT_MAX_OPEN_FDS;
    return lim;
}

static int test_valid_stdin_stdout_stderr_and_empty_stdin(const char *cwd, const char *tmp_root)
{
    char src[LABCHECK_PATH_MAX];
    char bin[LABCHECK_PATH_MAX];
    char in_nonempty[LABCHECK_PATH_MAX];
    char in_empty[LABCHECK_PATH_MAX];
    char work_parent[LABCHECK_DIR_MAX];
    ProcessRunRequest req;
    ProcessRunResult res;

    ASSERT_EQ_INT(0, join_path(src, sizeof(src), cwd, "tests/fixtures/programs/echo_stdin.c"));
    ASSERT_EQ_INT(0, join_path(bin, sizeof(bin), tmp_root, "echo_stdin"));
    ASSERT_EQ_INT(0, build_test_fixture(src, bin));

    ASSERT_EQ_INT(0, join_path(in_nonempty, sizeof(in_nonempty), tmp_root, "echo.in"));
    ASSERT_EQ_INT(0, join_path(in_empty, sizeof(in_empty), tmp_root, "empty.in"));
    ASSERT_EQ_INT(0, write_text_file(in_nonempty, "alpha\nbeta\n"));
    ASSERT_EQ_INT(0, write_text_file(in_empty, ""));

    ASSERT_EQ_INT(0, join_path(work_parent, sizeof(work_parent), tmp_root, "run_parent"));
    ASSERT_EQ_INT(0, mkdir(work_parent, 0700));

    memset(&req, 0, sizeof(req));
    req.binary_path = bin;
    req.stdin_path = in_nonempty;
    req.temp_parent_dir = work_parent;
    req.limits = default_limits();

    ASSERT_EQ_INT(0, process_runner_run(&req, &res));
    ASSERT_TRUE(!res.infra_error);
    ASSERT_TRUE(!res.timed_out);
    ASSERT_TRUE(!res.output_limit_exceeded);
    ASSERT_TRUE(res.exited_normally);
    ASSERT_EQ_INT(0, res.exit_code);
    ASSERT_EQ_INT(0, res.term_signal);
    ASSERT_TRUE(res.stdout_data != NULL);
    ASSERT_EQ_INT(11, (int)res.stdout_len);
    ASSERT_TRUE(strcmp(res.stdout_data, "alpha\nbeta\n") == 0);
    ASSERT_TRUE(res.stderr_data != NULL);
    ASSERT_TRUE(strcmp(res.stderr_data, "diag-err\n") == 0);
    ASSERT_EQ_INT(0, count_dir_entries(work_parent));
    process_run_result_free(&res);

    req.stdin_path = in_empty;
    ASSERT_EQ_INT(0, process_runner_run(&req, &res));
    ASSERT_TRUE(res.exited_normally);
    ASSERT_EQ_INT(0, res.exit_code);
    ASSERT_TRUE(res.stdout_data != NULL);
    ASSERT_EQ_INT(0, (int)res.stdout_len);
    ASSERT_TRUE(res.stdout_data[0] == '\0');
    ASSERT_TRUE(strcmp(res.stderr_data, "diag-err\n") == 0);
    process_run_result_free(&res);
    return 0;
}

static int test_nonzero_exit_and_signal_crash(const char *cwd, const char *tmp_root)
{
    char src[LABCHECK_PATH_MAX];
    char bin_exit[LABCHECK_PATH_MAX];
    char bin_crash[LABCHECK_PATH_MAX];
    char in_empty[LABCHECK_PATH_MAX];
    char work_parent[LABCHECK_DIR_MAX];
    ProcessRunRequest req;
    ProcessRunResult res;

    ASSERT_EQ_INT(0, join_path(in_empty, sizeof(in_empty), tmp_root, "empty2.in"));
    ASSERT_EQ_INT(0, write_text_file(in_empty, ""));
    ASSERT_EQ_INT(0, join_path(work_parent, sizeof(work_parent), tmp_root, "run_parent2"));
    ASSERT_EQ_INT(0, mkdir(work_parent, 0700));

    ASSERT_EQ_INT(0, join_path(src, sizeof(src), cwd, "tests/fixtures/programs/exit_nonzero.c"));
    ASSERT_EQ_INT(0, join_path(bin_exit, sizeof(bin_exit), tmp_root, "exit_nonzero"));
    ASSERT_EQ_INT(0, build_test_fixture(src, bin_exit));

    memset(&req, 0, sizeof(req));
    req.binary_path = bin_exit;
    req.stdin_path = in_empty;
    req.temp_parent_dir = work_parent;
    req.limits = default_limits();

    ASSERT_EQ_INT(0, process_runner_run(&req, &res));
    ASSERT_TRUE(!res.infra_error);
    ASSERT_TRUE(res.exited_normally);
    ASSERT_EQ_INT(42, res.exit_code);
    ASSERT_EQ_INT(0, res.term_signal);
    process_run_result_free(&res);

    ASSERT_EQ_INT(0, join_path(src, sizeof(src), cwd, "tests/fixtures/programs/crash_sigsegv.c"));
    ASSERT_EQ_INT(0, join_path(bin_crash, sizeof(bin_crash), tmp_root, "crash_sigsegv"));
    ASSERT_EQ_INT(0, build_test_fixture(src, bin_crash));

    req.binary_path = bin_crash;
    ASSERT_EQ_INT(0, process_runner_run(&req, &res));
    ASSERT_TRUE(!res.infra_error);
    ASSERT_TRUE(!res.timed_out);
    ASSERT_TRUE(!res.exited_normally);
    ASSERT_EQ_INT(-1, res.exit_code);
    ASSERT_EQ_INT(SIGSEGV, res.term_signal);
    ASSERT_EQ_INT(0, count_dir_entries(work_parent));
    process_run_result_free(&res);
    return 0;
}

static int test_infinite_loop_and_forking_pgroup_timeout(const char *cwd, const char *tmp_root)
{
    char src[LABCHECK_PATH_MAX];
    char bin_loop[LABCHECK_PATH_MAX];
    char bin_fork[LABCHECK_PATH_MAX];
    char in_empty[LABCHECK_PATH_MAX];
    char in_pid[LABCHECK_PATH_MAX];
    char pid_file[LABCHECK_PATH_MAX];
    char done_file[LABCHECK_PATH_MAX];
    char work_parent[LABCHECK_DIR_MAX];
    ProcessRunRequest req;
    ProcessRunResult res;
    FILE *fp;
    long gc_pid = 0;
    bool gc_dead = false;

    ASSERT_EQ_INT(0, join_path(work_parent, sizeof(work_parent), tmp_root, "run_tle"));
    ASSERT_EQ_INT(0, mkdir(work_parent, 0700));
    ASSERT_EQ_INT(0, join_path(in_empty, sizeof(in_empty), tmp_root, "empty_tle.in"));
    ASSERT_EQ_INT(0, write_text_file(in_empty, ""));

    ASSERT_EQ_INT(0, join_path(src, sizeof(src), cwd, "tests/fixtures/programs/infinite_loop.c"));
    ASSERT_EQ_INT(0, join_path(bin_loop, sizeof(bin_loop), tmp_root, "infinite_loop"));
    ASSERT_EQ_INT(0, build_test_fixture(src, bin_loop));

    memset(&req, 0, sizeof(req));
    req.binary_path = bin_loop;
    req.stdin_path = in_empty;
    req.temp_parent_dir = work_parent;
    req.limits = default_limits();
    req.limits.timeout_ms = 200;

    ASSERT_EQ_INT(0, process_runner_run(&req, &res));
    ASSERT_TRUE(!res.infra_error);
    ASSERT_TRUE(res.timed_out);
    ASSERT_TRUE(!res.exited_normally);
    ASSERT_EQ_INT(-1, res.exit_code);
    ASSERT_EQ_INT(SIGKILL, res.term_signal);
    ASSERT_TRUE(res.elapsed_ms >= 150);
    process_run_result_free(&res);

    ASSERT_EQ_INT(0, join_path(src, sizeof(src), cwd, "tests/fixtures/programs/fork_sleeper.c"));
    ASSERT_EQ_INT(0, join_path(bin_fork, sizeof(bin_fork), tmp_root, "fork_sleeper"));
    ASSERT_EQ_INT(0, build_test_fixture(src, bin_fork));

    ASSERT_EQ_INT(0, join_path(pid_file, sizeof(pid_file), tmp_root, "grandchild.pid"));
    ASSERT_EQ_INT(0, join_path(done_file, sizeof(done_file), tmp_root, "grandchild.pid.done"));
    ASSERT_EQ_INT(0, join_path(in_pid, sizeof(in_pid), tmp_root, "fork.in"));
    ASSERT_EQ_INT(0, write_text_file(in_pid, pid_file));

    req.binary_path = bin_fork;
    req.stdin_path = in_pid;
    req.limits.timeout_ms = 200;

    ASSERT_EQ_INT(0, process_runner_run(&req, &res));
    ASSERT_TRUE(!res.infra_error);
    ASSERT_TRUE(res.timed_out);
    ASSERT_EQ_INT(0, count_dir_entries(work_parent));
    process_run_result_free(&res);

    fp = fopen(pid_file, "r");
    ASSERT_TRUE(fp != NULL);
    ASSERT_EQ_INT(1, fscanf(fp, "%ld", &gc_pid));
    fclose(fp);
    ASSERT_TRUE(gc_pid > 1);

    for (int attempt = 0; attempt < 40; attempt++) {
        if (kill((pid_t)gc_pid, 0) == -1 && errno == ESRCH) {
            gc_dead = true;
            break;
        }
        struct timespec ts;
        ts.tv_sec = 0;
        ts.tv_nsec = 5000000L;
        nanosleep(&ts, NULL);
    }
    ASSERT_TRUE(gc_dead);
    ASSERT_TRUE(access(done_file, F_OK) != 0);
    return 0;
}

static int test_output_limits_stdout_and_stderr(const char *cwd, const char *tmp_root)
{
    char src_out[LABCHECK_PATH_MAX];
    char src_err[LABCHECK_PATH_MAX];
    char bin_out[LABCHECK_PATH_MAX];
    char bin_err[LABCHECK_PATH_MAX];
    char in_empty[LABCHECK_PATH_MAX];
    char work_parent[LABCHECK_DIR_MAX];
    ProcessRunRequest req;
    ProcessRunResult res;

    ASSERT_EQ_INT(0, join_path(work_parent, sizeof(work_parent), tmp_root, "run_ole"));
    ASSERT_EQ_INT(0, mkdir(work_parent, 0700));
    ASSERT_EQ_INT(0, join_path(in_empty, sizeof(in_empty), tmp_root, "empty_ole.in"));
    ASSERT_EQ_INT(0, write_text_file(in_empty, ""));

    ASSERT_EQ_INT(0, join_path(src_out, sizeof(src_out), cwd, "tests/fixtures/programs/flood_stdout.c"));
    ASSERT_EQ_INT(0, join_path(bin_out, sizeof(bin_out), tmp_root, "flood_stdout"));
    ASSERT_EQ_INT(0, build_test_fixture(src_out, bin_out));

    ASSERT_EQ_INT(0, join_path(src_err, sizeof(src_err), cwd, "tests/fixtures/programs/flood_stderr.c"));
    ASSERT_EQ_INT(0, join_path(bin_err, sizeof(bin_err), tmp_root, "flood_stderr"));
    ASSERT_EQ_INT(0, build_test_fixture(src_err, bin_err));

    memset(&req, 0, sizeof(req));
    req.binary_path = bin_out;
    req.stdin_path = in_empty;
    req.temp_parent_dir = work_parent;
    req.limits = default_limits();

    ASSERT_EQ_INT(0, process_runner_run(&req, &res));
    ASSERT_TRUE(!res.infra_error);
    ASSERT_TRUE(!res.timed_out);
    ASSERT_TRUE(res.output_limit_exceeded);
    ASSERT_TRUE(res.stdout_len <= LABCHECK_DEFAULT_OUTPUT_LIMIT_BYTES);
    process_run_result_free(&res);

    req.binary_path = bin_err;
    ASSERT_EQ_INT(0, process_runner_run(&req, &res));
    ASSERT_TRUE(!res.infra_error);
    ASSERT_TRUE(!res.timed_out);
    ASSERT_TRUE(res.output_limit_exceeded);
    ASSERT_TRUE(res.stderr_len <= LABCHECK_DEFAULT_OUTPUT_LIMIT_BYTES);
    ASSERT_EQ_INT(0, count_dir_entries(work_parent));
    process_run_result_free(&res);
    return 0;
}

static int test_artifacts_and_fresh_workdir(const char *cwd, const char *tmp_root)
{
    char src[LABCHECK_PATH_MAX];
    char bin[LABCHECK_PATH_MAX];
    char in_mode0[LABCHECK_PATH_MAX];
    char in_mode1[LABCHECK_PATH_MAX];
    char in_mode2[LABCHECK_PATH_MAX];
    char in_mode3[LABCHECK_PATH_MAX];
    char work_parent[LABCHECK_DIR_MAX];
    ProcessRunRequest req;
    ProcessRunResult res;

    ASSERT_EQ_INT(0, join_path(src, sizeof(src), cwd, "tests/fixtures/programs/write_artifacts.c"));
    ASSERT_EQ_INT(0, join_path(bin, sizeof(bin), tmp_root, "write_artifacts"));
    ASSERT_EQ_INT(0, build_test_fixture(src, bin));

    ASSERT_EQ_INT(0, join_path(work_parent, sizeof(work_parent), tmp_root, "run_art"));
    ASSERT_EQ_INT(0, mkdir(work_parent, 0700));
    ASSERT_EQ_INT(0, join_path(in_mode0, sizeof(in_mode0), tmp_root, "m0.in"));
    ASSERT_EQ_INT(0, join_path(in_mode1, sizeof(in_mode1), tmp_root, "m1.in"));
    ASSERT_EQ_INT(0, join_path(in_mode2, sizeof(in_mode2), tmp_root, "m2.in"));
    ASSERT_EQ_INT(0, join_path(in_mode3, sizeof(in_mode3), tmp_root, "m3.in"));
    ASSERT_EQ_INT(0, write_text_file(in_mode0, "0\n"));
    ASSERT_EQ_INT(0, write_text_file(in_mode1, "1\n"));
    ASSERT_EQ_INT(0, write_text_file(in_mode2, "2\n"));
    ASSERT_EQ_INT(0, write_text_file(in_mode3, "3\n"));

    memset(&req, 0, sizeof(req));
    req.binary_path = bin;
    req.stdin_path = in_mode0;
    req.temp_parent_dir = work_parent;
    req.limits = default_limits();
    req.artifact_rel_paths[0] = "out.txt";
    req.artifact_rel_paths[1] = "nested/dir/result.txt";
    req.artifact_rel_paths[2] = "missing.txt";
    req.artifact_rel_paths[3] = "link.txt";
    req.artifact_rel_paths[4] = "symdir/dir/result.txt";
    req.artifact_rel_paths[5] = "adir";
    req.artifact_count = 6;

    ASSERT_EQ_INT(0, process_runner_run(&req, &res));
    ASSERT_TRUE(!res.infra_error);
    ASSERT_TRUE(res.exited_normally);
    ASSERT_EQ_INT(0, res.exit_code);
    ASSERT_EQ_INT(6, res.artifact_count);

    /* 0: valid out.txt */
    ASSERT_TRUE(res.artifacts[0].exists);
    ASSERT_TRUE(res.artifacts[0].is_regular_file);
    ASSERT_TRUE(!res.artifacts[0].size_exceeded);
    ASSERT_TRUE(res.artifacts[0].data != NULL);
    ASSERT_TRUE(strcmp(res.artifacts[0].data, "artifact-ok\n") == 0);

    /* 1: valid nested/dir/result.txt */
    ASSERT_TRUE(res.artifacts[1].exists);
    ASSERT_TRUE(res.artifacts[1].is_regular_file);
    ASSERT_TRUE(res.artifacts[1].data != NULL);
    ASSERT_TRUE(strcmp(res.artifacts[1].data, "nested-ok\n") == 0);

    /* 2: missing */
    ASSERT_TRUE(!res.artifacts[2].exists);
    ASSERT_TRUE(!res.artifacts[2].is_regular_file);
    ASSERT_TRUE(res.artifacts[2].data == NULL);

    /* 3: symlink target */
    ASSERT_TRUE(res.artifacts[3].exists);
    ASSERT_TRUE(!res.artifacts[3].is_regular_file);
    ASSERT_TRUE(res.artifacts[3].data == NULL);

    /* 4: symlinked parent directory */
    ASSERT_TRUE(!res.artifacts[4].is_regular_file);
    ASSERT_TRUE(res.artifacts[4].data == NULL);

    /* 5: directory as artifact */
    ASSERT_TRUE(res.artifacts[5].exists);
    ASSERT_TRUE(!res.artifacts[5].is_regular_file);
    ASSERT_TRUE(res.artifacts[5].data == NULL);

    ASSERT_EQ_INT(0, count_dir_entries(work_parent));
    process_run_result_free(&res);

    /* Oversized artifact test. */
    memset(&req, 0, sizeof(req));
    req.binary_path = bin;
    req.stdin_path = in_mode1;
    req.temp_parent_dir = work_parent;
    req.limits = default_limits();
    req.limits.output_limit_bytes = 512;
    req.artifact_rel_paths[0] = "big.bin";
    req.artifact_count = 1;

    ASSERT_EQ_INT(0, process_runner_run(&req, &res));
    ASSERT_TRUE(!res.infra_error);
    ASSERT_TRUE(res.output_limit_exceeded);
    ASSERT_TRUE(res.artifacts[0].exists);
    ASSERT_TRUE(res.artifacts[0].is_regular_file);
    ASSERT_TRUE(res.artifacts[0].size_exceeded);
    ASSERT_TRUE(res.artifacts[0].size_bytes > 512);
    ASSERT_TRUE(res.artifacts[0].data == NULL);
    process_run_result_free(&res);

    /* Fresh work directory isolation across invocations. */
    memset(&req, 0, sizeof(req));
    req.binary_path = bin;
    req.stdin_path = in_mode2;
    req.temp_parent_dir = work_parent;
    req.limits = default_limits();
    ASSERT_EQ_INT(0, process_runner_run(&req, &res));
    ASSERT_TRUE(res.exited_normally);
    ASSERT_EQ_INT(0, res.exit_code);
    process_run_result_free(&res);

    req.stdin_path = in_mode3;
    ASSERT_EQ_INT(0, process_runner_run(&req, &res));
    ASSERT_TRUE(res.exited_normally);
    ASSERT_EQ_INT(0, res.exit_code);
    ASSERT_TRUE(strcmp(res.stdout_data, "clean\n") == 0);
    ASSERT_EQ_INT(0, count_dir_entries(work_parent));
    process_run_result_free(&res);

    return 0;
}

static int test_paths_with_spaces_and_infra_errors(const char *cwd, const char *tmp_root)
{
    char src[LABCHECK_PATH_MAX];
    char space_dir[LABCHECK_DIR_MAX];
    char bin_space[LABCHECK_PATH_MAX];
    char in_space[LABCHECK_PATH_MAX];
    char nonexec[LABCHECK_PATH_MAX];
    char missing_bin[LABCHECK_PATH_MAX];
    char missing_in[LABCHECK_PATH_MAX];
    ProcessRunRequest req;
    ProcessRunResult res;

    ASSERT_EQ_INT(0, join_path(space_dir, sizeof(space_dir), tmp_root, "runner space dir"));
    ASSERT_EQ_INT(0, mkdir(space_dir, 0700));

    ASSERT_EQ_INT(0, join_path(src, sizeof(src), cwd, "tests/fixtures/programs/echo_stdin.c"));
    ASSERT_EQ_INT(0, join_path(bin_space, sizeof(bin_space), space_dir, "echo bin"));
    ASSERT_EQ_INT(0, build_test_fixture(src, bin_space));

    ASSERT_EQ_INT(0, join_path(in_space, sizeof(in_space), space_dir, "input file.in"));
    ASSERT_EQ_INT(0, write_text_file(in_space, "spaced-input\n"));

    memset(&req, 0, sizeof(req));
    req.binary_path = bin_space;
    req.stdin_path = in_space;
    req.temp_parent_dir = space_dir;
    req.limits = default_limits();

    ASSERT_EQ_INT(0, process_runner_run(&req, &res));
    ASSERT_TRUE(!res.infra_error);
    ASSERT_TRUE(res.exited_normally);
    ASSERT_EQ_INT(0, res.exit_code);
    ASSERT_TRUE(strcmp(res.stdout_data, "spaced-input\n") == 0);
    process_run_result_free(&res);

    /* Missing binary -> infra_error. */
    ASSERT_EQ_INT(0, join_path(missing_bin, sizeof(missing_bin), space_dir, "no_such_bin"));
    req.binary_path = missing_bin;
    ASSERT_EQ_INT(-1, process_runner_run(&req, &res));
    ASSERT_TRUE(res.infra_error);
    ASSERT_TRUE(!res.exited_normally);
    ASSERT_EQ_INT(-1, res.exit_code);
    process_run_result_free(&res);

    /* Non-executable regular file -> infra_error. */
    ASSERT_EQ_INT(0, join_path(nonexec, sizeof(nonexec), space_dir, "plain.txt"));
    ASSERT_EQ_INT(0, write_text_file(nonexec, "not a binary\n"));
    req.binary_path = nonexec;
    ASSERT_EQ_INT(-1, process_runner_run(&req, &res));
    ASSERT_TRUE(res.infra_error);
    ASSERT_TRUE(!res.exited_normally);
    process_run_result_free(&res);

    /* Missing stdin -> infra_error. */
    ASSERT_EQ_INT(0, join_path(missing_in, sizeof(missing_in), space_dir, "missing.in"));
    req.binary_path = bin_space;
    req.stdin_path = missing_in;
    ASSERT_EQ_INT(-1, process_runner_run(&req, &res));
    ASSERT_TRUE(res.infra_error);
    process_run_result_free(&res);

    /* Relative binary path -> infra_error. */
    req.binary_path = "relative_bin";
    req.stdin_path = in_space;
    ASSERT_EQ_INT(-1, process_runner_run(&req, &res));
    ASSERT_TRUE(res.infra_error);
    process_run_result_free(&res);

    /* NULL temp_parent_dir -> infra_error. */
    req.binary_path = bin_space;
    req.temp_parent_dir = NULL;
    ASSERT_EQ_INT(-1, process_runner_run(&req, &res));
    ASSERT_TRUE(res.infra_error);
    process_run_result_free(&res);

    /* Unsafe artifact relative path -> infra_error. */
    req.temp_parent_dir = space_dir;
    req.artifact_rel_paths[0] = "../escape.txt";
    req.artifact_count = 1;
    ASSERT_EQ_INT(-1, process_runner_run(&req, &res));
    ASSERT_TRUE(res.infra_error);
    process_run_result_free(&res);
    process_run_result_free(&res);
    process_run_result_free(NULL);
    return 0;
}

static int test_repeated_runs_no_fd_or_dir_leak(const char *cwd, const char *tmp_root)
{
    char src[LABCHECK_PATH_MAX];
    char bin[LABCHECK_PATH_MAX];
    char in_file[LABCHECK_PATH_MAX];
    char work_parent[LABCHECK_DIR_MAX];
    int initial_fds;

    ASSERT_EQ_INT(0, join_path(src, sizeof(src), cwd, "tests/fixtures/programs/write_artifacts.c"));
    ASSERT_EQ_INT(0, join_path(bin, sizeof(bin), tmp_root, "repeat_art"));
    ASSERT_EQ_INT(0, build_test_fixture(src, bin));

    ASSERT_EQ_INT(0, join_path(in_file, sizeof(in_file), tmp_root, "repeat.in"));
    ASSERT_EQ_INT(0, write_text_file(in_file, "0\n"));
    ASSERT_EQ_INT(0, join_path(work_parent, sizeof(work_parent), tmp_root, "repeat_parent"));
    ASSERT_EQ_INT(0, mkdir(work_parent, 0700));

    initial_fds = count_open_fds();

    for (int i = 0; i < 15; i++) {
        ProcessRunRequest req;
        ProcessRunResult res;

        memset(&req, 0, sizeof(req));
        req.binary_path = bin;
        req.stdin_path = in_file;
        req.temp_parent_dir = work_parent;
        req.limits = default_limits();
        req.artifact_rel_paths[0] = "out.txt";
        req.artifact_rel_paths[1] = "nested/dir/result.txt";
        req.artifact_count = 2;

        ASSERT_EQ_INT(0, process_runner_run(&req, &res));
        ASSERT_TRUE(!res.infra_error);
        ASSERT_TRUE(res.exited_normally);
        ASSERT_EQ_INT(0, res.exit_code);
        process_run_result_free(&res);
    }

    ASSERT_EQ_INT(initial_fds, count_open_fds());
    ASSERT_EQ_INT(0, count_dir_entries(work_parent));
    return 0;
}

int main(void)
{
    char cwd[LABCHECK_DIR_MAX];
    char tmp_template[] = "/tmp/labcheck_m2_runner_XXXXXX";
    char *tmp_root;
    int failures = 0;

    if (getcwd(cwd, sizeof(cwd)) == NULL) {
        fprintf(stderr, "getcwd failed\n");
        return 1;
    }
    tmp_root = mkdtemp(tmp_template);
    if (tmp_root == NULL) {
        fprintf(stderr, "mkdtemp failed\n");
        return 1;
    }

    if (test_valid_stdin_stdout_stderr_and_empty_stdin(cwd, tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: valid_stdin_stdout_stderr_and_empty_stdin\n");
    }
    if (test_nonzero_exit_and_signal_crash(cwd, tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: nonzero_exit_and_signal_crash\n");
    }
    if (test_infinite_loop_and_forking_pgroup_timeout(cwd, tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: infinite_loop_and_forking_pgroup_timeout\n");
    }
    if (test_output_limits_stdout_and_stderr(cwd, tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: output_limits_stdout_and_stderr\n");
    }
    if (test_artifacts_and_fresh_workdir(cwd, tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: artifacts_and_fresh_workdir\n");
    }
    if (test_paths_with_spaces_and_infra_errors(cwd, tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: paths_with_spaces_and_infra_errors\n");
    }
    if (test_repeated_runs_no_fd_or_dir_leak(cwd, tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: repeated_runs_no_fd_or_dir_leak\n");
    }

    (void)remove_tree(tmp_root);
    printf("Summary: %d/7 tests passed.\n", 7 - failures);
    return (failures == 0) ? 0 : 1;
}
