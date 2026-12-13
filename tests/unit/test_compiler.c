#include "compiler.h"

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

static int run_binary_capture_stdout(const char *bin_path,
                                     const char *stdin_text,
                                     char *out_buf,
                                     size_t out_cap)
{
    int in_pipe[2];
    int out_pipe[2];
    pid_t pid;
    int status = 0;
    size_t total = 0;

    if (pipe(in_pipe) != 0 || pipe(out_pipe) != 0) {
        return -1;
    }
    pid = fork();
    if (pid < 0) {
        close(in_pipe[0]);
        close(in_pipe[1]);
        close(out_pipe[0]);
        close(out_pipe[1]);
        return -1;
    }
    if (pid == 0) {
        char bin_copy[LABCHECK_PATH_MAX];
        char *const argv[] = { bin_copy, NULL };
        if (strlen(bin_path) >= sizeof(bin_copy)) {
            _exit(127);
        }
        memcpy(bin_copy, bin_path, strlen(bin_path) + 1U);
        close(in_pipe[1]);
        close(out_pipe[0]);
        dup2(in_pipe[0], STDIN_FILENO);
        dup2(out_pipe[1], STDOUT_FILENO);
        close(in_pipe[0]);
        close(out_pipe[1]);
        execv(bin_copy, argv);
        _exit(127);
    }
    close(in_pipe[0]);
    close(out_pipe[1]);
    if (stdin_text != NULL) {
        size_t len = strlen(stdin_text);
        if (write(in_pipe[1], stdin_text, len) < 0) {
            /* ignore */
        }
    }
    close(in_pipe[1]);
    while (total + 1 < out_cap) {
        ssize_t n = read(out_pipe[0], out_buf + total, out_cap - 1 - total);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        if (n == 0) {
            break;
        }
        total += (size_t)n;
    }
    out_buf[total] = '\0';
    close(out_pipe[0]);
    while (waitpid(pid, &status, 0) == -1 && errno == EINTR) {
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        return -1;
    }
    return 0;
}

static int test_gcc_availability(const char *tmp_root)
{
    const char *orig_path = getenv("PATH");
    char saved_path[4096];
    char empty_dir[LABCHECK_DIR_MAX];

    ASSERT_TRUE(orig_path != NULL);
    ASSERT_TRUE(strlen(orig_path) < sizeof(saved_path));
    memcpy(saved_path, orig_path, strlen(orig_path) + 1U);

    ASSERT_TRUE(compiler_check_available());

    ASSERT_EQ_INT(0, join_path(empty_dir, sizeof(empty_dir), tmp_root, "empty_bin"));
    ASSERT_EQ_INT(0, mkdir(empty_dir, 0700));
    ASSERT_EQ_INT(0, setenv("PATH", empty_dir, 1));
    ASSERT_TRUE(!compiler_check_available());

    ASSERT_EQ_INT(0, setenv("PATH", saved_path, 1));
    ASSERT_TRUE(compiler_check_available());
    return 0;
}

static int test_valid_compile_and_binary_properties(const char *cwd, const char *tmp_root)
{
    char src[LABCHECK_PATH_MAX];
    char out[LABCHECK_PATH_MAX];
    char diag_dir[LABCHECK_DIR_MAX];
    char stdout_buf[128];
    struct stat st;
    CompileRequest req;
    CompileResult res;

    memset(&req, 0, sizeof(req));

    ASSERT_EQ_INT(0, join_path(src, sizeof(src), cwd, "tests/fixtures/programs/valid_hello.c"));
    ASSERT_EQ_INT(0, join_path(out, sizeof(out), tmp_root, "valid_hello_bin"));
    ASSERT_EQ_INT(0, join_path(diag_dir, sizeof(diag_dir), tmp_root, "diag_valid"));
    ASSERT_EQ_INT(0, mkdir(diag_dir, 0700));

    req.source_path = src;
    req.output_path = out;
    req.diag_dir = diag_dir;
    req.timeout_ms = 0;

    ASSERT_EQ_INT(0, compiler_compile(&req, &res));
    ASSERT_TRUE(res.compiled_ok);
    ASSERT_TRUE(!res.timed_out);
    ASSERT_TRUE(!res.infra_error);
    ASSERT_EQ_INT(0, res.exit_code);
    ASSERT_EQ_INT(0, res.term_signal);
    ASSERT_TRUE(res.elapsed_ms >= 0);
    ASSERT_TRUE(res.diagnostics == NULL);
    ASSERT_TRUE(res.diagnostics_len == 0);
    ASSERT_TRUE(!res.diagnostics_truncated);

    ASSERT_EQ_INT(0, lstat(out, &st));
    ASSERT_TRUE(S_ISREG(st.st_mode));
    ASSERT_EQ_INT(0, access(out, X_OK));
    ASSERT_EQ_INT(0, count_dir_entries(diag_dir));

    ASSERT_EQ_INT(0, run_binary_capture_stdout(out, NULL, stdout_buf, sizeof(stdout_buf)));
    ASSERT_TRUE(strcmp(stdout_buf, "hello labcheck\n") == 0);

    compiler_result_free(&res);
    compiler_result_free(&res);
    compiler_result_free(NULL);
    return 0;
}

static int test_invalid_compile_diagnostics(const char *cwd, const char *tmp_root)
{
    char src[LABCHECK_PATH_MAX];
    char out[LABCHECK_PATH_MAX];
    CompileRequest req;
    CompileResult res;

    memset(&req, 0, sizeof(req));

    ASSERT_EQ_INT(0, join_path(src, sizeof(src), cwd, "tests/fixtures/programs/invalid_syntax.c"));
    ASSERT_EQ_INT(0, join_path(out, sizeof(out), tmp_root, "invalid_syntax_bin"));

    req.source_path = src;
    req.output_path = out;
    req.diag_dir = NULL;
    req.timeout_ms = 5000;

    ASSERT_EQ_INT(0, compiler_compile(&req, &res));
    ASSERT_TRUE(!res.compiled_ok);
    ASSERT_TRUE(!res.timed_out);
    ASSERT_TRUE(!res.infra_error);
    ASSERT_TRUE(res.exit_code != 0);
    ASSERT_TRUE(res.diagnostics != NULL);
    ASSERT_TRUE(res.diagnostics_len > 0);
    ASSERT_TRUE(strstr(res.diagnostics, "error:") != NULL);

    compiler_result_free(&res);
    return 0;
}

static int test_warnings_preserved_on_success(const char *cwd, const char *tmp_root)
{
    char src[LABCHECK_PATH_MAX];
    char out[LABCHECK_PATH_MAX];
    CompileRequest req;
    CompileResult res;

    memset(&req, 0, sizeof(req));

    ASSERT_EQ_INT(0, join_path(src, sizeof(src), cwd, "tests/fixtures/programs/warn_unused.c"));
    ASSERT_EQ_INT(0, join_path(out, sizeof(out), tmp_root, "warn_unused_bin"));

    req.source_path = src;
    req.output_path = out;
    req.diag_dir = NULL;
    req.timeout_ms = 5000;

    ASSERT_EQ_INT(0, compiler_compile(&req, &res));
    ASSERT_TRUE(res.compiled_ok);
    ASSERT_TRUE(!res.infra_error);
    ASSERT_EQ_INT(0, res.exit_code);
    ASSERT_TRUE(res.diagnostics != NULL);
    ASSERT_TRUE(res.diagnostics_len > 0);
    ASSERT_TRUE(strstr(res.diagnostics, "unused") != NULL);

    compiler_result_free(&res);
    return 0;
}

static int test_math_library_linkage(const char *cwd, const char *tmp_root)
{
    char src[LABCHECK_PATH_MAX];
    char out[LABCHECK_PATH_MAX];
    char stdout_buf[128];
    CompileRequest req;
    CompileResult res;

    memset(&req, 0, sizeof(req));

    ASSERT_EQ_INT(0, join_path(src, sizeof(src), cwd, "tests/fixtures/programs/math_sqrt.c"));
    ASSERT_EQ_INT(0, join_path(out, sizeof(out), tmp_root, "math_sqrt_bin"));

    req.source_path = src;
    req.output_path = out;
    req.diag_dir = NULL;
    req.timeout_ms = 5000;

    ASSERT_EQ_INT(0, compiler_compile(&req, &res));
    ASSERT_TRUE(res.compiled_ok);
    ASSERT_EQ_INT(0, run_binary_capture_stdout(out, "2.25\n", stdout_buf, sizeof(stdout_buf)));
    ASSERT_TRUE(strcmp(stdout_buf, "1.50 3\n") == 0);

    compiler_result_free(&res);
    return 0;
}

static int test_paths_with_spaces_and_bad_args(const char *tmp_root)
{
    char space_dir[LABCHECK_DIR_MAX];
    char src[LABCHECK_PATH_MAX];
    char out[LABCHECK_PATH_MAX];
    char stdout_buf[128];
    FILE *fp;
    CompileRequest req;
    CompileResult res;

    memset(&req, 0, sizeof(req));

    ASSERT_EQ_INT(0, join_path(space_dir, sizeof(space_dir), tmp_root, "dir with spaces"));
    ASSERT_EQ_INT(0, mkdir(space_dir, 0700));
    ASSERT_EQ_INT(0, join_path(src, sizeof(src), space_dir, "my program.c"));
    ASSERT_EQ_INT(0, join_path(out, sizeof(out), space_dir, "my binary"));

    fp = fopen(src, "w");
    ASSERT_TRUE(fp != NULL);
    fprintf(fp, "#include <stdio.h>\nint main(void) { printf(\"space-ok\\n\"); return 0; }\n");
    fclose(fp);

    req.source_path = src;
    req.output_path = out;
    req.diag_dir = space_dir;
    req.timeout_ms = 5000;

    ASSERT_EQ_INT(0, compiler_compile(&req, &res));
    ASSERT_TRUE(res.compiled_ok);
    ASSERT_EQ_INT(0, run_binary_capture_stdout(out, NULL, stdout_buf, sizeof(stdout_buf)));
    ASSERT_TRUE(strcmp(stdout_buf, "space-ok\n") == 0);
    compiler_result_free(&res);

    /* Relative paths must be rejected cleanly with infra_error. */
    req.source_path = "relative.c";
    req.output_path = out;
    req.diag_dir = NULL;
    ASSERT_EQ_INT(-1, compiler_compile(&req, &res));
    ASSERT_TRUE(res.infra_error);
    ASSERT_TRUE(!res.compiled_ok);
    compiler_result_free(&res);

    req.source_path = src;
    req.output_path = "relative_out";
    ASSERT_EQ_INT(-1, compiler_compile(&req, &res));
    ASSERT_TRUE(res.infra_error);
    compiler_result_free(&res);

    ASSERT_EQ_INT(-1, compiler_compile(NULL, &res));
    ASSERT_TRUE(res.infra_error);
    compiler_result_free(&res);

    return 0;
}

static int test_diagnostic_truncation(const char *tmp_root)
{
    char src[LABCHECK_PATH_MAX];
    char out[LABCHECK_PATH_MAX];
    FILE *fp;
    CompileRequest req;
    CompileResult res;

    memset(&req, 0, sizeof(req));

    ASSERT_EQ_INT(0, join_path(src, sizeof(src), tmp_root, "many_errors.c"));
    ASSERT_EQ_INT(0, join_path(out, sizeof(out), tmp_root, "many_errors_bin"));

    fp = fopen(src, "w");
    ASSERT_TRUE(fp != NULL);
    fprintf(fp, "int main(void) {\n");
    for (int i = 0; i < 300; i++) {
        fprintf(fp, "    int undeclared_var_number_%d = missing_sym_%d;\n", i, i);
    }
    fprintf(fp, "    return 0;\n}\n");
    fclose(fp);

    req.source_path = src;
    req.output_path = out;
    req.diag_dir = NULL;
    req.timeout_ms = 5000;

    ASSERT_EQ_INT(0, compiler_compile(&req, &res));
    ASSERT_TRUE(!res.compiled_ok);
    ASSERT_TRUE(!res.infra_error);
    ASSERT_TRUE(res.diagnostics != NULL);
    ASSERT_TRUE(res.diagnostics_truncated);
    ASSERT_TRUE(res.diagnostics_len == LABCHECK_DIAG_MAX);
    ASSERT_TRUE(res.diagnostics[LABCHECK_DIAG_MAX] == '\0');

    compiler_result_free(&res);
    return 0;
}

static int test_timeout_kills_process_group(const char *cwd, const char *tmp_root)
{
    char fake_src[LABCHECK_PATH_MAX];
    char fake_bin_dir[LABCHECK_DIR_MAX];
    char fake_gcc[LABCHECK_PATH_MAX];
    char pid_file[LABCHECK_PATH_MAX];
    char dummy_src[LABCHECK_PATH_MAX];
    char dummy_out[LABCHECK_PATH_MAX];
    const char *orig_path = getenv("PATH");
    char saved_path[4096];
    char new_path[4620];
    CompileRequest req;
    CompileResult res;

    memset(&req, 0, sizeof(req));
    FILE *fp;
    long child_pid_val = 0;
    bool child_dead = false;

    ASSERT_TRUE(orig_path != NULL);
    ASSERT_TRUE(strlen(orig_path) < sizeof(saved_path));
    memcpy(saved_path, orig_path, strlen(orig_path) + 1U);

    ASSERT_EQ_INT(0, join_path(fake_src, sizeof(fake_src), cwd, "tests/fixtures/programs/fake_gcc_hang.c"));
    ASSERT_EQ_INT(0, join_path(fake_bin_dir, sizeof(fake_bin_dir), tmp_root, "fake_bin"));
    ASSERT_EQ_INT(0, mkdir(fake_bin_dir, 0700));
    ASSERT_EQ_INT(0, join_path(fake_gcc, sizeof(fake_gcc), fake_bin_dir, "gcc"));
    ASSERT_EQ_INT(0, join_path(pid_file, sizeof(pid_file), tmp_root, "fake_gcc_child.pid"));
    ASSERT_EQ_INT(0, join_path(dummy_src, sizeof(dummy_src), cwd, "tests/fixtures/programs/valid_hello.c"));
    ASSERT_EQ_INT(0, join_path(dummy_out, sizeof(dummy_out), tmp_root, "never_built"));

    /* Compile the test-only fake gcc executable first with real gcc. */
    req.source_path = fake_src;
    req.output_path = fake_gcc;
    req.diag_dir = NULL;
    req.timeout_ms = 5000;
    ASSERT_EQ_INT(0, compiler_compile(&req, &res));
    ASSERT_TRUE(res.compiled_ok);
    compiler_result_free(&res);

    snprintf(new_path, sizeof(new_path), "%s:%s", fake_bin_dir, saved_path);
    ASSERT_EQ_INT(0, setenv("PATH", new_path, 1));
    ASSERT_EQ_INT(0, setenv("LABCHECK_FAKE_GCC_PID_FILE", pid_file, 1));

    req.source_path = dummy_src;
    req.output_path = dummy_out;
    req.diag_dir = NULL;
    req.timeout_ms = 200;

    ASSERT_EQ_INT(0, compiler_compile(&req, &res));

    /* Restore environment before asserting. */
    (void)setenv("PATH", saved_path, 1);
    (void)unsetenv("LABCHECK_FAKE_GCC_PID_FILE");

    ASSERT_TRUE(!res.compiled_ok);
    ASSERT_TRUE(res.timed_out);
    ASSERT_TRUE(!res.infra_error);
    ASSERT_TRUE(res.elapsed_ms >= 150);
    compiler_result_free(&res);

    fp = fopen(pid_file, "r");
    ASSERT_TRUE(fp != NULL);
    ASSERT_EQ_INT(1, fscanf(fp, "%ld", &child_pid_val));
    fclose(fp);
    ASSERT_TRUE(child_pid_val > 1);

    /* Wait briefly for init/subreaper to reap the killed grandchild. */
    for (int attempt = 0; attempt < 40; attempt++) {
        if (kill((pid_t)child_pid_val, 0) == -1 && errno == ESRCH) {
            child_dead = true;
            break;
        }
        struct timespec ts;
        ts.tv_sec = 0;
        ts.tv_nsec = 5000000L;
        nanosleep(&ts, NULL);
    }
    ASSERT_TRUE(child_dead);
    return 0;
}

static int test_repeated_calls_no_fd_or_dir_leak(const char *cwd, const char *tmp_root)
{
    char valid_src[LABCHECK_PATH_MAX];
    char bad_src[LABCHECK_PATH_MAX];
    char out[LABCHECK_PATH_MAX];
    char diag_dir[LABCHECK_DIR_MAX];
    int initial_fds;

    ASSERT_EQ_INT(0, join_path(valid_src, sizeof(valid_src), cwd, "tests/fixtures/programs/valid_hello.c"));
    ASSERT_EQ_INT(0, join_path(bad_src, sizeof(bad_src), cwd, "tests/fixtures/programs/invalid_syntax.c"));
    ASSERT_EQ_INT(0, join_path(out, sizeof(out), tmp_root, "repeat_bin"));
    ASSERT_EQ_INT(0, join_path(diag_dir, sizeof(diag_dir), tmp_root, "repeat_diag"));
    ASSERT_EQ_INT(0, mkdir(diag_dir, 0700));

    initial_fds = count_open_fds();

    for (int i = 0; i < 12; i++) {
        CompileRequest req;
        CompileResult res;

        req.source_path = (i % 2 == 0) ? valid_src : bad_src;
        req.output_path = out;
        req.diag_dir = diag_dir;
        req.timeout_ms = 5000;

        ASSERT_EQ_INT(0, compiler_compile(&req, &res));
        ASSERT_TRUE(res.compiled_ok == (i % 2 == 0));
        compiler_result_free(&res);
    }

    ASSERT_EQ_INT(initial_fds, count_open_fds());
    ASSERT_EQ_INT(0, count_dir_entries(diag_dir));
    return 0;
}

int main(void)
{
    char cwd[LABCHECK_DIR_MAX];
    char tmp_template[] = "/tmp/labcheck_m2_compiler_XXXXXX";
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

    if (test_gcc_availability(tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: gcc_availability\n");
    }
    if (test_valid_compile_and_binary_properties(cwd, tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: valid_compile_and_binary_properties\n");
    }
    if (test_invalid_compile_diagnostics(cwd, tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: invalid_compile_diagnostics\n");
    }
    if (test_warnings_preserved_on_success(cwd, tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: warnings_preserved_on_success\n");
    }
    if (test_math_library_linkage(cwd, tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: math_library_linkage\n");
    }
    if (test_paths_with_spaces_and_bad_args(tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: paths_with_spaces_and_bad_args\n");
    }
    if (test_diagnostic_truncation(tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: diagnostic_truncation\n");
    }
    if (test_timeout_kills_process_group(cwd, tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: timeout_kills_process_group\n");
    }
    if (test_repeated_calls_no_fd_or_dir_leak(cwd, tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: repeated_calls_no_fd_or_dir_leak\n");
    }

    (void)remove_tree(tmp_root);
    printf("Summary: %d/9 tests passed.\n", 9 - failures);
    return (failures == 0) ? 0 : 1;
}
