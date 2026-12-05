#include "editor.h"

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

static void test_sigint_handler(int sig)
{
    (void)sig;
}

static void test_sigquit_handler(int sig)
{
    (void)sig;
}

static int join_path(char *dst, size_t dst_size, const char *base, const char *leaf)
{
    size_t blen = strlen(base);
    size_t llen = strlen(leaf);
    bool has_slash = (blen > 0 && base[blen - 1U] == '/');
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

static int write_text_file(const char *path, const char *text)
{
    FILE *fp = fopen(path, "wb");
    size_t len = strlen(text);

    if (fp == NULL) {
        return -1;
    }
    if (len > 0 && fwrite(text, 1, len, fp) != len) {
        fclose(fp);
        return -1;
    }
    return (fclose(fp) == 0) ? 0 : -1;
}

static int read_text_file(const char *path, char *buf, size_t buf_size)
{
    FILE *fp = fopen(path, "rb");
    size_t n;

    if (fp == NULL) {
        return -1;
    }
    n = fread(buf, 1, buf_size - 1U, fp);
    buf[n] = '\0';
    fclose(fp);
    return 0;
}

static int build_mock_vim_stub(const char *cwd, const char *out_bin)
{
    char src[LABCHECK_PATH_MAX];
    pid_t pid;
    int status = 0;

    if (join_path(src, sizeof(src), cwd, "tests/fixtures/mock_vim.c") != 0) {
        return -1;
    }
    pid = fork();
    if (pid < 0) {
        return -1;
    }
    if (pid == 0) {
        char out_copy[LABCHECK_PATH_MAX];
        char arg_gcc[] = "gcc";
        char arg_std[] = "-std=c11";
        char arg_wall[] = "-Wall";
        char arg_wextra[] = "-Wextra";
        char arg_pedantic[] = "-pedantic";
        char arg_o2[] = "-O2";
        char arg_o[] = "-o";
        char *const argv[] = {
            arg_gcc, arg_std, arg_wall, arg_wextra, arg_pedantic,
            arg_o2, src, arg_o, out_copy, NULL
        };
        if (strlen(out_bin) >= sizeof(out_copy)) {
            _exit(127);
        }
        memcpy(out_copy, out_bin, strlen(out_bin) + 1U);
        execvp("gcc", argv);
        _exit(127);
    }
    while (waitpid(pid, &status, 0) == -1 && errno == EINTR) {
    }
    return (WIFEXITED(status) && WEXITSTATUS(status) == 0) ? 0 : -1;
}

static int test_vim_availability_and_path_order(const char *tmp_root, const char *mock_bin)
{
    const char *orig_path = getenv("PATH");
    char saved_path[4096];
    char dir_empty[LABCHECK_DIR_MAX];
    char dir_nonexec[LABCHECK_DIR_MAX];
    char dir_dirvim[LABCHECK_DIR_MAX];
    char dir_good[LABCHECK_DIR_MAX];
    char nonexec_file[LABCHECK_PATH_MAX];
    char dir_as_vim[LABCHECK_PATH_MAX];
    char good_vim[LABCHECK_PATH_MAX];
    char overlong_seg[LABCHECK_PATH_MAX + 64];
    char composed_path[4096];
    FILE *src_fp;
    FILE *dst_fp;
    unsigned char buf[4096];
    size_t nr;

    ASSERT_TRUE(orig_path != NULL);
    ASSERT_TRUE(strlen(orig_path) < sizeof(saved_path));
    memcpy(saved_path, orig_path, strlen(orig_path) + 1U);

    ASSERT_EQ_INT(0, join_path(dir_empty, sizeof(dir_empty), tmp_root, "p_empty"));
    ASSERT_EQ_INT(0, join_path(dir_nonexec, sizeof(dir_nonexec), tmp_root, "p_nonexec"));
    ASSERT_EQ_INT(0, join_path(dir_dirvim, sizeof(dir_dirvim), tmp_root, "p_dirvim"));
    ASSERT_EQ_INT(0, join_path(dir_good, sizeof(dir_good), tmp_root, "p_good"));
    ASSERT_EQ_INT(0, mkdir(dir_empty, 0700));
    ASSERT_EQ_INT(0, mkdir(dir_nonexec, 0700));
    ASSERT_EQ_INT(0, mkdir(dir_dirvim, 0700));
    ASSERT_EQ_INT(0, mkdir(dir_good, 0700));

    ASSERT_EQ_INT(0, join_path(nonexec_file, sizeof(nonexec_file), dir_nonexec, "vim"));
    ASSERT_EQ_INT(0, write_text_file(nonexec_file, "not executable\n"));
    ASSERT_EQ_INT(0, chmod(nonexec_file, 0600));

    ASSERT_EQ_INT(0, join_path(dir_as_vim, sizeof(dir_as_vim), dir_dirvim, "vim"));
    ASSERT_EQ_INT(0, mkdir(dir_as_vim, 0700));

    /* Copy compiled mock_vim into dir_good/vim. */
    ASSERT_EQ_INT(0, join_path(good_vim, sizeof(good_vim), dir_good, "vim"));
    src_fp = fopen(mock_bin, "rb");
    dst_fp = fopen(good_vim, "wb");
    ASSERT_TRUE(src_fp != NULL && dst_fp != NULL);
    while ((nr = fread(buf, 1, sizeof(buf), src_fp)) > 0) {
        ASSERT_TRUE(fwrite(buf, 1, nr, dst_fp) == nr);
    }
    fclose(src_fp);
    ASSERT_EQ_INT(0, fclose(dst_fp));
    ASSERT_EQ_INT(0, chmod(good_vim, 0700));

    /* Empty / missing / non-exec / directory entries must be rejected. */
    ASSERT_EQ_INT(0, setenv("PATH", "", 1));
    ASSERT_TRUE(!editor_check_vim_available());

    ASSERT_EQ_INT(0, setenv("PATH", dir_empty, 1));
    ASSERT_TRUE(!editor_check_vim_available());

    ASSERT_EQ_INT(0, setenv("PATH", dir_nonexec, 1));
    ASSERT_TRUE(!editor_check_vim_available());

    ASSERT_EQ_INT(0, setenv("PATH", dir_dirvim, 1));
    ASSERT_TRUE(!editor_check_vim_available());

    /* Non-executable or directory entry before valid vim must not block search. */
    memset(overlong_seg, 'a', sizeof(overlong_seg) - 1U);
    overlong_seg[sizeof(overlong_seg) - 1U] = '\0';
    snprintf(composed_path, sizeof(composed_path), "%s:%s:%s:%s",
             overlong_seg, dir_nonexec, dir_dirvim, dir_good);
    ASSERT_EQ_INT(0, setenv("PATH", composed_path, 1));
    ASSERT_TRUE(editor_check_vim_available());

    ASSERT_EQ_INT(0, setenv("PATH", saved_path, 1));
    return 0;
}

static int test_ensure_source_file_behaviors(const char *tmp_root)
{
    char new_file[LABCHECK_PATH_MAX];
    char existing_file[LABCHECK_PATH_MAX];
    char dir_path[LABCHECK_PATH_MAX];
    char sym_path[LABCHECK_PATH_MAX];
    char overlong[LABCHECK_PATH_MAX + 32];
    char err[256];
    char content[64];
    struct stat st;

    ASSERT_EQ_INT(0, join_path(new_file, sizeof(new_file), tmp_root, "created.c"));
    ASSERT_EQ_INT(0, editor_ensure_source_file(new_file, err, sizeof(err)));
    ASSERT_EQ_INT(0, lstat(new_file, &st));
    ASSERT_TRUE(S_ISREG(st.st_mode));
    ASSERT_EQ_INT(0, (int)st.st_size);

    /* Existing file bytes must be preserved without truncation. */
    ASSERT_EQ_INT(0, join_path(existing_file, sizeof(existing_file), tmp_root, "existing.c"));
    ASSERT_EQ_INT(0, write_text_file(existing_file, "int x = 7;\n"));
    ASSERT_EQ_INT(0, editor_ensure_source_file(existing_file, err, sizeof(err)));
    ASSERT_EQ_INT(0, read_text_file(existing_file, content, sizeof(content)));
    ASSERT_TRUE(strcmp(content, "int x = 7;\n") == 0);

    /* Reject invalid paths, directories, and symlinks. */
    ASSERT_EQ_INT(-1, editor_ensure_source_file(NULL, err, sizeof(err)));
    ASSERT_EQ_INT(-1, editor_ensure_source_file("", err, sizeof(err)));
    ASSERT_EQ_INT(-1, editor_ensure_source_file("relative/file.c", err, sizeof(err)));
    ASSERT_EQ_INT(-1, editor_ensure_source_file("/tmp/\nbad.c", err, sizeof(err)));

    overlong[0] = '/';
    memset(overlong + 1, 'x', sizeof(overlong) - 2U);
    overlong[sizeof(overlong) - 1U] = '\0';
    ASSERT_EQ_INT(-1, editor_ensure_source_file(overlong, err, sizeof(err)));

    ASSERT_EQ_INT(0, join_path(dir_path, sizeof(dir_path), tmp_root, "adir"));
    ASSERT_EQ_INT(0, mkdir(dir_path, 0700));
    ASSERT_EQ_INT(-1, editor_ensure_source_file(dir_path, err, sizeof(err)));

    ASSERT_EQ_INT(0, join_path(sym_path, sizeof(sym_path), tmp_root, "sym.c"));
    ASSERT_EQ_INT(0, symlink(existing_file, sym_path));
    ASSERT_EQ_INT(-1, editor_ensure_source_file(sym_path, err, sizeof(err)));
    return 0;
}

static int test_open_vim_argv_signals_and_exit_modes(const char *tmp_root, const char *stub_dir)
{
    const char *orig_path = getenv("PATH");
    char saved_path[4096];
    char new_path[4620];
    char space_dir[LABCHECK_DIR_MAX];
    char src_path[LABCHECK_PATH_MAX];
    char log_path[LABCHECK_PATH_MAX];
    char log_buf[1024];
    char expected_line[LABCHECK_PATH_MAX + 32];
    char pgrp_line[64];
    struct sigaction custom_int;
    struct sigaction custom_quit;
    struct sigaction orig_int;
    struct sigaction orig_quit;
    struct sigaction check_int;
    struct sigaction check_quit;
    EditorResult res;

    ASSERT_TRUE(orig_path != NULL);
    ASSERT_TRUE(strlen(orig_path) < sizeof(saved_path));
    memcpy(saved_path, orig_path, strlen(orig_path) + 1U);

    ASSERT_EQ_INT(0, join_path(space_dir, sizeof(space_dir), tmp_root, "dir with spaces"));
    ASSERT_EQ_INT(0, mkdir(space_dir, 0700));
    ASSERT_EQ_INT(0, join_path(src_path, sizeof(src_path), space_dir, "-leading_dash.c"));
    ASSERT_EQ_INT(0, write_text_file(src_path, ""));
    ASSERT_EQ_INT(0, join_path(log_path, sizeof(log_path), tmp_root, "mock_vim.log"));

    snprintf(new_path, sizeof(new_path), "%s:%s", stub_dir, saved_path);
    ASSERT_EQ_INT(0, setenv("PATH", new_path, 1));
    ASSERT_EQ_INT(0, setenv("LABCHECK_MOCK_VIM_LOG", log_path, 1));
    ASSERT_EQ_INT(0, setenv("LABCHECK_MOCK_VIM_MODE", "ok", 1));

    /* Install custom parent handlers with distinct sa_flags to test restoration. */
    memset(&custom_int, 0, sizeof(custom_int));
    custom_int.sa_handler = test_sigint_handler;
    sigemptyset(&custom_int.sa_mask);
    custom_int.sa_flags = SA_RESTART;

    memset(&custom_quit, 0, sizeof(custom_quit));
    custom_quit.sa_handler = test_sigquit_handler;
    sigemptyset(&custom_quit.sa_mask);
    custom_quit.sa_flags = SA_RESTART;

    ASSERT_EQ_INT(0, sigaction(SIGINT, &custom_int, &orig_int));
    ASSERT_EQ_INT(0, sigaction(SIGQUIT, &custom_quit, &orig_quit));

    ASSERT_EQ_INT(0, editor_open_vim(src_path, &res));

    /* Verify parent handlers restored accurately. */
    ASSERT_EQ_INT(0, sigaction(SIGINT, NULL, &check_int));
    ASSERT_EQ_INT(0, sigaction(SIGQUIT, NULL, &check_quit));
    ASSERT_TRUE(check_int.sa_handler == test_sigint_handler);
    ASSERT_TRUE((check_int.sa_flags & SA_RESTART) != 0);
    ASSERT_TRUE(check_quit.sa_handler == test_sigquit_handler);
    ASSERT_TRUE((check_quit.sa_flags & SA_RESTART) != 0);

    ASSERT_EQ_INT(EDITOR_EXIT_NORMAL, res.kind);
    ASSERT_EQ_INT(0, res.exit_code);
    ASSERT_EQ_INT(0, res.term_signal);

    /* Verify exact argv, child SIG_DFL, and foreground process group. */
    ASSERT_EQ_INT(0, read_text_file(log_path, log_buf, sizeof(log_buf)));
    ASSERT_TRUE(strstr(log_buf, "argc=3\n") != NULL);
    ASSERT_TRUE(strstr(log_buf, "argv[0]=vim\n") != NULL);
    ASSERT_TRUE(strstr(log_buf, "argv[1]=--\n") != NULL);
    snprintf(expected_line, sizeof(expected_line), "argv[2]=%s\n", src_path);
    ASSERT_TRUE(strstr(log_buf, expected_line) != NULL);
    ASSERT_TRUE(strstr(log_buf, "int_dfl=1\n") != NULL);
    ASSERT_TRUE(strstr(log_buf, "quit_dfl=1\n") != NULL);
    snprintf(pgrp_line, sizeof(pgrp_line), "pgrp=%ld\n", (long)getpgrp());
    ASSERT_TRUE(strstr(log_buf, pgrp_line) != NULL);

    /* Non-zero exit and signal termination mapping + handler restoration. */
    ASSERT_EQ_INT(0, setenv("LABCHECK_MOCK_VIM_MODE", "nonzero", 1));
    ASSERT_EQ_INT(0, editor_open_vim(src_path, &res));
    ASSERT_EQ_INT(EDITOR_EXIT_NORMAL, res.kind);
    ASSERT_EQ_INT(3, res.exit_code);
    ASSERT_EQ_INT(0, res.term_signal);

    ASSERT_EQ_INT(0, setenv("LABCHECK_MOCK_VIM_MODE", "signal", 1));
    ASSERT_EQ_INT(0, editor_open_vim(src_path, &res));
    ASSERT_EQ_INT(EDITOR_EXIT_SIGNALED, res.kind);
    ASSERT_EQ_INT(-1, res.exit_code);
    ASSERT_EQ_INT(SIGTERM, res.term_signal);

    ASSERT_EQ_INT(0, sigaction(SIGINT, NULL, &check_int));
    ASSERT_EQ_INT(0, sigaction(SIGQUIT, NULL, &check_quit));
    ASSERT_TRUE(check_int.sa_handler == test_sigint_handler);
    ASSERT_TRUE(check_quit.sa_handler == test_sigquit_handler);

    /* Restore test process's original handlers and PATH. */
    ASSERT_EQ_INT(0, sigaction(SIGINT, &orig_int, NULL));
    ASSERT_EQ_INT(0, sigaction(SIGQUIT, &orig_quit, NULL));
    ASSERT_EQ_INT(0, setenv("PATH", saved_path, 1));
    (void)unsetenv("LABCHECK_MOCK_VIM_LOG");
    (void)unsetenv("LABCHECK_MOCK_VIM_MODE");
    return 0;
}

static int test_open_vim_metadata_tracking(const char *tmp_root, const char *stub_dir)
{
    const char *orig_path = getenv("PATH");
    char saved_path[4096];
    char new_path[4620];
    char empty_src[LABCHECK_PATH_MAX];
    char same_size_src[LABCHECK_PATH_MAX];
    char absent_src[LABCHECK_PATH_MAX];
    EditorResult res;

    ASSERT_TRUE(orig_path != NULL);
    ASSERT_TRUE(strlen(orig_path) < sizeof(saved_path));
    memcpy(saved_path, orig_path, strlen(orig_path) + 1U);
    snprintf(new_path, sizeof(new_path), "%s:%s", stub_dir, saved_path);
    ASSERT_EQ_INT(0, setenv("PATH", new_path, 1));

    /* 1. Pre-existing empty file, untouched during session. */
    ASSERT_EQ_INT(0, join_path(empty_src, sizeof(empty_src), tmp_root, "meta_empty.c"));
    ASSERT_EQ_INT(0, write_text_file(empty_src, ""));
    ASSERT_EQ_INT(0, setenv("LABCHECK_MOCK_VIM_MODE", "ok", 1));
    ASSERT_EQ_INT(0, editor_open_vim(empty_src, &res));
    ASSERT_TRUE(res.file_exists_after);
    ASSERT_TRUE(!res.file_non_empty);
    ASSERT_TRUE(!res.file_modified);

    /* 2. Empty file modified during session. */
    ASSERT_EQ_INT(0, setenv("LABCHECK_MOCK_VIM_MODE", "modify", 1));
    ASSERT_EQ_INT(0, editor_open_vim(empty_src, &res));
    ASSERT_TRUE(res.file_exists_after);
    ASSERT_TRUE(res.file_non_empty);
    ASSERT_TRUE(res.file_modified);

    /* 3. Same-size rewrite changes mtime -> file_modified == true. */
    ASSERT_EQ_INT(0, join_path(same_size_src, sizeof(same_size_src), tmp_root, "meta_same.c"));
    ASSERT_EQ_INT(0, write_text_file(same_size_src, "hello"));
    ASSERT_EQ_INT(0, setenv("LABCHECK_MOCK_VIM_MODE", "touch_same_size", 1));
    ASSERT_EQ_INT(0, editor_open_vim(same_size_src, &res));
    ASSERT_TRUE(res.file_exists_after);
    ASSERT_TRUE(res.file_non_empty);
    ASSERT_TRUE(res.file_modified);

    /* 4. Atomic write-rename (inode replacement) -> file_modified == true. */
    ASSERT_EQ_INT(0, setenv("LABCHECK_MOCK_VIM_MODE", "atomic_save", 1));
    ASSERT_EQ_INT(0, editor_open_vim(same_size_src, &res));
    ASSERT_TRUE(res.file_exists_after);
    ASSERT_TRUE(res.file_non_empty);
    ASSERT_TRUE(res.file_modified);

    /* 5. Absent file before, remains absent after. */
    ASSERT_EQ_INT(0, join_path(absent_src, sizeof(absent_src), tmp_root, "meta_absent.c"));
    ASSERT_EQ_INT(0, setenv("LABCHECK_MOCK_VIM_MODE", "ok", 1));
    ASSERT_EQ_INT(0, editor_open_vim(absent_src, &res));
    ASSERT_TRUE(!res.file_exists_after);
    ASSERT_TRUE(!res.file_non_empty);
    ASSERT_TRUE(!res.file_modified);

    /* 6. Absent file before, created during session. */
    ASSERT_EQ_INT(0, setenv("LABCHECK_MOCK_VIM_MODE", "modify", 1));
    ASSERT_EQ_INT(0, editor_open_vim(absent_src, &res));
    ASSERT_TRUE(res.file_exists_after);
    ASSERT_TRUE(res.file_non_empty);
    ASSERT_TRUE(res.file_modified);

    ASSERT_EQ_INT(0, setenv("PATH", saved_path, 1));
    (void)unsetenv("LABCHECK_MOCK_VIM_MODE");
    return 0;
}

static int test_exec_failure_bad_args_and_no_fd_leak(const char *tmp_root, const char *stub_dir)
{
    const char *orig_path = getenv("PATH");
    char saved_path[4096];
    char new_path[4620];
    char empty_path_dir[LABCHECK_DIR_MAX];
    char src_path[LABCHECK_PATH_MAX];
    EditorResult res;
    int initial_fds;

    ASSERT_TRUE(orig_path != NULL);
    ASSERT_TRUE(strlen(orig_path) < sizeof(saved_path));
    memcpy(saved_path, orig_path, strlen(orig_path) + 1U);

    ASSERT_EQ_INT(0, join_path(empty_path_dir, sizeof(empty_path_dir), tmp_root, "empty_for_exec"));
    ASSERT_EQ_INT(0, mkdir(empty_path_dir, 0700));
    ASSERT_EQ_INT(0, join_path(src_path, sizeof(src_path), tmp_root, "exec_test.c"));
    ASSERT_EQ_INT(0, write_text_file(src_path, ""));

    /* Invalid args -> -1 and EDITOR_EXIT_INFRA_ERROR. */
    ASSERT_EQ_INT(-1, editor_open_vim(NULL, &res));
    ASSERT_EQ_INT(EDITOR_EXIT_INFRA_ERROR, res.kind);
    ASSERT_EQ_INT(-1, editor_open_vim("relative.c", &res));
    ASSERT_EQ_INT(EDITOR_EXIT_INFRA_ERROR, res.kind);
    ASSERT_EQ_INT(-1, editor_open_vim(src_path, NULL));

    /* Missing vim in PATH -> returns 0 with EDITOR_EXIT_EXEC_FAILED. */
    ASSERT_EQ_INT(0, setenv("PATH", empty_path_dir, 1));
    ASSERT_EQ_INT(0, editor_open_vim(src_path, &res));
    ASSERT_EQ_INT(EDITOR_EXIT_EXEC_FAILED, res.kind);
    ASSERT_EQ_INT(-1, res.exit_code);
    ASSERT_TRUE(res.file_exists_after);
    ASSERT_TRUE(!res.file_modified);

    /* Repeated calls across success, nonzero, and exec-fail must not leak FDs. */
    initial_fds = count_open_fds();
    snprintf(new_path, sizeof(new_path), "%s:%s", stub_dir, saved_path);
    for (int i = 0; i < 12; i++) {
        if (i % 3 == 0) {
            ASSERT_EQ_INT(0, setenv("PATH", empty_path_dir, 1));
            ASSERT_EQ_INT(0, editor_open_vim(src_path, &res));
            ASSERT_EQ_INT(EDITOR_EXIT_EXEC_FAILED, res.kind);
        } else {
            ASSERT_EQ_INT(0, setenv("PATH", new_path, 1));
            ASSERT_EQ_INT(0, setenv("LABCHECK_MOCK_VIM_MODE",
                                    (i % 3 == 1) ? "ok" : "nonzero", 1));
            ASSERT_EQ_INT(0, editor_open_vim(src_path, &res));
            ASSERT_EQ_INT(EDITOR_EXIT_NORMAL, res.kind);
        }
    }
    ASSERT_EQ_INT(initial_fds, count_open_fds());

    ASSERT_EQ_INT(0, setenv("PATH", saved_path, 1));
    (void)unsetenv("LABCHECK_MOCK_VIM_MODE");
    return 0;
}

static int run_manual_tty_smoke_test(void)
{
    char tmp_template[] = "/tmp/labcheck_m4_manual_XXXXXX";
    char *tmp_root;
    char src_path[LABCHECK_PATH_MAX];
    char err[256];
    EditorResult res;

    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) {
        fprintf(stderr, "Refusing manual TTY test: stdin and stdout must be interactive TTYs.\n");
        return 1;
    }
    if (!editor_check_vim_available()) {
        fprintf(stderr, "vim is not available in PATH.\n");
        return 1;
    }

    tmp_root = mkdtemp(tmp_template);
    if (tmp_root == NULL) {
        fprintf(stderr, "mkdtemp failed\n");
        return 1;
    }
    if (join_path(src_path, sizeof(src_path), tmp_root, "manual_test.c") != 0 ||
        editor_ensure_source_file(src_path, err, sizeof(err)) != 0) {
        fprintf(stderr, "Failed to prepare manual source file: %s\n", err);
        (void)remove_tree(tmp_root);
        return 1;
    }

    printf("Opening real Vim at %s. Type a short line, save and exit (:wq)...\n", src_path);
    fflush(stdout);

    if (editor_open_vim(src_path, &res) != 0) {
        fprintf(stderr, "editor_open_vim pre-fork failure: %s\n", res.message);
        (void)remove_tree(tmp_root);
        return 1;
    }

    printf("Result: kind=%d exit_code=%d term_signal=%d exists=%d non_empty=%d modified=%d msg=\"%s\"\n",
           (int)res.kind, res.exit_code, res.term_signal,
           res.file_exists_after ? 1 : 0,
           res.file_non_empty ? 1 : 0,
           res.file_modified ? 1 : 0,
           res.message);

    (void)remove_tree(tmp_root);
    return (res.kind == EDITOR_EXIT_NORMAL && res.exit_code == 0 &&
            res.file_exists_after && res.file_non_empty) ? 0 : 1;
}

int main(int argc, char **argv)
{
    char cwd[LABCHECK_DIR_MAX];
    char tmp_template[] = "/tmp/labcheck_m4_editor_XXXXXX";
    char *tmp_root;
    char stub_dir[LABCHECK_DIR_MAX];
    char mock_bin[LABCHECK_PATH_MAX];
    int failures = 0;

    if (argc > 1 && strcmp(argv[1], "--manual-tty") == 0) {
        return run_manual_tty_smoke_test();
    }

    if (getcwd(cwd, sizeof(cwd)) == NULL) {
        fprintf(stderr, "getcwd failed\n");
        return 1;
    }
    tmp_root = mkdtemp(tmp_template);
    if (tmp_root == NULL) {
        fprintf(stderr, "mkdtemp failed\n");
        return 1;
    }

    if (join_path(stub_dir, sizeof(stub_dir), tmp_root, "stub_bin") != 0 ||
        mkdir(stub_dir, 0700) != 0 ||
        join_path(mock_bin, sizeof(mock_bin), stub_dir, "vim") != 0 ||
        build_mock_vim_stub(cwd, mock_bin) != 0) {
        fprintf(stderr, "Failed to build mock_vim stub\n");
        (void)remove_tree(tmp_root);
        return 1;
    }

    if (test_vim_availability_and_path_order(tmp_root, mock_bin) != 0) {
        failures++;
    } else {
        printf("PASS: vim_availability_and_path_order\n");
    }
    if (test_ensure_source_file_behaviors(tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: ensure_source_file_behaviors\n");
    }
    if (test_open_vim_argv_signals_and_exit_modes(tmp_root, stub_dir) != 0) {
        failures++;
    } else {
        printf("PASS: open_vim_argv_signals_and_exit_modes\n");
    }
    if (test_open_vim_metadata_tracking(tmp_root, stub_dir) != 0) {
        failures++;
    } else {
        printf("PASS: open_vim_metadata_tracking\n");
    }
    if (test_exec_failure_bad_args_and_no_fd_leak(tmp_root, stub_dir) != 0) {
        failures++;
    } else {
        printf("PASS: exec_failure_bad_args_and_no_fd_leak\n");
    }

    (void)remove_tree(tmp_root);
    printf("Summary: %d/5 tests passed.\n", 5 - failures);
    return (failures == 0) ? 0 : 1;
}
