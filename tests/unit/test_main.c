#include "common.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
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

static int read_bounded_file(const char *path, char *buf, size_t cap)
{
    FILE *fp = fopen(path, "rb");
    size_t n;

    if (fp == NULL) {
        return -1;
    }
    n = fread(buf, 1, cap - 1U, fp);
    buf[n] = '\0';
    fclose(fp);
    return 0;
}

static int run_app_subprocess(const char *app_bin,
                              const char *arg1,
                              const char *arg2,
                              const char *cap_dir,
                              int *out_exit_code,
                              char *out_stdout,
                              size_t out_stdout_cap,
                              char *out_stderr,
                              size_t out_stderr_cap)
{
    char stdout_path[LABCHECK_PATH_MAX];
    char stderr_path[LABCHECK_PATH_MAX];
    int in_fd;
    int out_fd;
    int err_fd;
    pid_t pid;
    int status = 0;

    if (join_path(stdout_path, sizeof(stdout_path), cap_dir, "m_stdout.txt") != 0 ||
        join_path(stderr_path, sizeof(stderr_path), cap_dir, "m_stderr.txt") != 0) {
        return -1;
    }

    in_fd = open("/dev/null", O_RDONLY);
    out_fd = open(stdout_path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    err_fd = open(stderr_path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (in_fd < 0 || out_fd < 0 || err_fd < 0) {
        if (in_fd >= 0) {
            close(in_fd);
        }
        if (out_fd >= 0) {
            close(out_fd);
        }
        if (err_fd >= 0) {
            close(err_fd);
        }
        return -1;
    }

    pid = fork();
    if (pid < 0) {
        close(in_fd);
        close(out_fd);
        close(err_fd);
        return -1;
    }
    if (pid == 0) {
        char bin_copy[LABCHECK_PATH_MAX];
        char arg1_copy[256];
        char arg2_copy[256];
        char *argv_exec[4];

        if (strlen(app_bin) >= sizeof(bin_copy)) {
            _exit(127);
        }
        memcpy(bin_copy, app_bin, strlen(app_bin) + 1U);
        argv_exec[0] = bin_copy;

        if (arg1 != NULL) {
            if (strlen(arg1) >= sizeof(arg1_copy)) {
                _exit(127);
            }
            memcpy(arg1_copy, arg1, strlen(arg1) + 1U);
            argv_exec[1] = arg1_copy;
            if (arg2 != NULL) {
                if (strlen(arg2) >= sizeof(arg2_copy)) {
                    _exit(127);
                }
                memcpy(arg2_copy, arg2, strlen(arg2) + 1U);
                argv_exec[2] = arg2_copy;
                argv_exec[3] = NULL;
            } else {
                argv_exec[2] = NULL;
            }
        } else {
            argv_exec[1] = NULL;
        }

        dup2(in_fd, STDIN_FILENO);
        dup2(out_fd, STDOUT_FILENO);
        dup2(err_fd, STDERR_FILENO);
        close(in_fd);
        close(out_fd);
        close(err_fd);
        execv(bin_copy, argv_exec);
        _exit(127);
    }

    close(in_fd);
    close(out_fd);
    close(err_fd);

    while (waitpid(pid, &status, 0) == -1 && errno == EINTR) {
    }
    if (!WIFEXITED(status)) {
        return -1;
    }
    *out_exit_code = WEXITSTATUS(status);

    if (read_bounded_file(stdout_path, out_stdout, out_stdout_cap) != 0 ||
        read_bounded_file(stderr_path, out_stderr, out_stderr_cap) != 0) {
        return -1;
    }
    return 0;
}

static int test_help_flag(const char *app_bin, const char *tmp_root)
{
    char out_buf[2048];
    char err_buf[1024];
    int rc = -1;

    ASSERT_EQ_INT(0, run_app_subprocess(app_bin, "--help", NULL, tmp_root, &rc,
                                        out_buf, sizeof(out_buf), err_buf, sizeof(err_buf)));
    ASSERT_EQ_INT(0, rc);
    ASSERT_TRUE(strstr(out_buf, "Usage:") != NULL);
    ASSERT_TRUE(err_buf[0] == '\0');
    return 0;
}

static int test_invalid_and_excess_args(const char *app_bin, const char *tmp_root)
{
    char out_buf[1024];
    char err_buf[2048];
    int rc = 0;

    ASSERT_EQ_INT(0, run_app_subprocess(app_bin, "--bad-flag", NULL, tmp_root, &rc,
                                        out_buf, sizeof(out_buf), err_buf, sizeof(err_buf)));
    ASSERT_TRUE(rc != 0);
    ASSERT_TRUE(strstr(err_buf, "Usage:") != NULL);

    ASSERT_EQ_INT(0, run_app_subprocess(app_bin, "--help", "extra", tmp_root, &rc,
                                        out_buf, sizeof(out_buf), err_buf, sizeof(err_buf)));
    ASSERT_TRUE(rc != 0);
    ASSERT_TRUE(strstr(err_buf, "Usage:") != NULL);
    return 0;
}

static int test_non_tty_refusal(const char *app_bin, const char *tmp_root)
{
    char out_buf[1024];
    char err_buf[2048];
    int rc = 0;

    ASSERT_EQ_INT(0, run_app_subprocess(app_bin, NULL, NULL, tmp_root, &rc,
                                        out_buf, sizeof(out_buf), err_buf, sizeof(err_buf)));
    ASSERT_TRUE(rc != 0);
    ASSERT_TRUE(strstr(err_buf, "interactive terminal") != NULL ||
                strstr(err_buf, "TTY") != NULL);
    return 0;
}

int main(int argc, char **argv)
{
    const char *app_bin;
    char tmp_template[] = "/tmp/labcheck_m6_main_XXXXXX";
    char *tmp_root;
    int failures = 0;

    if (argc != 2 || argv[1][0] == '\0') {
        fprintf(stderr, "Usage: %s <abs_path_to_labcheck>\n", argv[0]);
        return 1;
    }
    app_bin = argv[1];

    tmp_root = mkdtemp(tmp_template);
    if (tmp_root == NULL) {
        fprintf(stderr, "mkdtemp failed\n");
        return 1;
    }

    if (test_help_flag(app_bin, tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: help_flag\n");
    }
    if (test_invalid_and_excess_args(app_bin, tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: invalid_and_excess_args\n");
    }
    if (test_non_tty_refusal(app_bin, tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: non_tty_refusal\n");
    }

    (void)remove_tree(tmp_root);
    printf("Summary: %d/3 tests passed.\n", 3 - failures);
    return (failures == 0) ? 0 : 1;
}
