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

static int count_tmp_verify_dirs(void)
{
    DIR *dir = opendir("/tmp");
    struct dirent *ent;
    int count = 0;

    if (dir == NULL) {
        return -1;
    }
    while ((ent = readdir(dir)) != NULL) {
        if (strncmp(ent->d_name, "labcheck-verify-", 16U) == 0) {
            count++;
        }
    }
    closedir(dir);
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

static int create_bundle(const char *root,
                         int exp_num,
                         int q_num,
                         const char *ref_source,
                         const char *in_text,
                         const char *out_text,
                         bool omit_problem_txt)
{
    char exp_name[32];
    char q_name[16];
    char exp_dir[LABCHECK_PATH_MAX];
    char q_dir[LABCHECK_PATH_MAX];
    char sub[LABCHECK_PATH_MAX + 64];
    char meta[1024];

    snprintf(exp_name, sizeof(exp_name), "experiment_%02d", exp_num);
    snprintf(q_name, sizeof(q_name), "Q%02d", q_num);
    if (join_path(exp_dir, sizeof(exp_dir), root, exp_name) != 0) {
        return -1;
    }
    if (mkdir(exp_dir, 0700) != 0 && errno != EEXIST) {
        return -1;
    }
    if (join_path(q_dir, sizeof(q_dir), exp_dir, q_name) != 0) {
        return -1;
    }
    if (mkdir(q_dir, 0700) != 0) {
        return -1;
    }

    snprintf(meta, sizeof(meta),
             "id=EXP%02d-Q%02d\n"
             "experiment=%d\n"
             "question=%d.%d\n"
             "title=Verifier Fixture %d.%d\n"
             "marks=10\n"
             "comparator=exact\n"
             "test_count=1\n"
             "sample_count=1\n"
             "timeout_ms=1000\n"
             "memory_limit_mb=256\n"
             "output_limit_bytes=65536\n"
             "max_open_fds=64\n"
             "reference_solution=reference.c\n"
             "input_mode=stdin\n"
             "output_mode=stdout\n"
             "file_check_count=0\n"
             "source_status=generated\n",
             exp_num, q_num, exp_num, exp_num, q_num, exp_num, q_num);

    if (join_path(sub, sizeof(sub), q_dir, "meta.cfg") != 0 ||
        write_text_file(sub, meta) != 0) {
        return -1;
    }
    if (!omit_problem_txt) {
        if (join_path(sub, sizeof(sub), q_dir, "problem.txt") != 0 ||
            write_text_file(sub, "Problem description.\n") != 0) {
            return -1;
        }
    }
    if (join_path(sub, sizeof(sub), q_dir, "source_note.txt") != 0 ||
        write_text_file(sub, "Test fixture note.\n") != 0) {
        return -1;
    }
    if (join_path(sub, sizeof(sub), q_dir, "reference.c") != 0 ||
        write_text_file(sub, ref_source) != 0) {
        return -1;
    }

    if (join_path(sub, sizeof(sub), q_dir, "samples") != 0 || mkdir(sub, 0700) != 0) {
        return -1;
    }
    if (join_path(sub, sizeof(sub), q_dir, "samples/01.in") != 0 ||
        write_text_file(sub, in_text) != 0) {
        return -1;
    }
    if (join_path(sub, sizeof(sub), q_dir, "samples/01.out") != 0 ||
        write_text_file(sub, out_text) != 0) {
        return -1;
    }

    if (join_path(sub, sizeof(sub), q_dir, "tests") != 0 || mkdir(sub, 0700) != 0) {
        return -1;
    }
    if (join_path(sub, sizeof(sub), q_dir, "tests/01.in") != 0 ||
        write_text_file(sub, in_text) != 0) {
        return -1;
    }
    if (join_path(sub, sizeof(sub), q_dir, "tests/01.out") != 0 ||
        write_text_file(sub, out_text) != 0) {
        return -1;
    }
    return 0;
}

static int resolve_abs_path(const char *path, char *out_abs, size_t out_size)
{
    char cwd[LABCHECK_PATH_MAX];
    size_t len;

    if (path == NULL || path[0] == '\0' || out_abs == NULL || out_size == 0) {
        return -1;
    }
    if (path[0] == '/') {
        len = strlen(path);
        if (len >= out_size) {
            return -1;
        }
        memcpy(out_abs, path, len + 1U);
        return 0;
    }
    if (getcwd(cwd, sizeof(cwd)) == NULL) {
        return -1;
    }
    return join_path(out_abs, out_size, cwd, path);
}

static int run_verifier_in_dir(const char *verifier_bin,
                               const char *work_dir,
                               const char *arg1,
                               const char *arg2,
                               const char *capture_dir,
                               int *out_exit_code,
                               char *out_stdout,
                               size_t out_stdout_cap,
                               char *out_stderr,
                               size_t out_stderr_cap)
{
    char stdout_path[LABCHECK_PATH_MAX];
    char stderr_path[LABCHECK_PATH_MAX];
    int out_fd;
    int err_fd;
    pid_t pid;
    pid_t waited;
    int status = 0;

    if (join_path(stdout_path, sizeof(stdout_path), capture_dir, "v_stdout.txt") != 0 ||
        join_path(stderr_path, sizeof(stderr_path), capture_dir, "v_stderr.txt") != 0) {
        return -1;
    }

    out_fd = open(stdout_path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    err_fd = open(stderr_path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (out_fd < 0 || err_fd < 0) {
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
        close(out_fd);
        close(err_fd);
        return -1;
    }
    if (pid == 0) {
        char bin_copy[LABCHECK_PATH_MAX];
        char arg1_copy[LABCHECK_PATH_MAX];
        char arg2_copy[LABCHECK_PATH_MAX];
        char *argv_exec[4];

        if (strlen(verifier_bin) >= sizeof(bin_copy)) {
            _exit(127);
        }
        memcpy(bin_copy, verifier_bin, strlen(verifier_bin) + 1U);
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

        if (work_dir != NULL && chdir(work_dir) != 0) {
            _exit(127);
        }

        if (dup2(out_fd, STDOUT_FILENO) == -1 || dup2(err_fd, STDERR_FILENO) == -1) {
            _exit(127);
        }
        close(out_fd);
        close(err_fd);
        execv(bin_copy, argv_exec);
        _exit(127);
    }

    close(out_fd);
    close(err_fd);

    do {
        waited = waitpid(pid, &status, 0);
    } while (waited == -1 && errno == EINTR);
    if (waited != pid || !WIFEXITED(status)) {
        return -1;
    }
    *out_exit_code = WEXITSTATUS(status);

    if (read_bounded_file(stdout_path, out_stdout, out_stdout_cap) != 0 ||
        read_bounded_file(stderr_path, out_stderr, out_stderr_cap) != 0) {
        return -1;
    }
    return 0;
}

static int run_verifier(const char *verifier_bin,
                        const char *arg1,
                        const char *arg2,
                        const char *capture_dir,
                        int *out_exit_code,
                        char *out_stdout,
                        size_t out_stdout_cap,
                        char *out_stderr,
                        size_t out_stderr_cap)
{
    return run_verifier_in_dir(verifier_bin, NULL, arg1, arg2, capture_dir,
                               out_exit_code, out_stdout, out_stdout_cap,
                               out_stderr, out_stderr_cap);
}

static int test_all_pass_and_spaces(const char *verifier_bin, const char *tmp_root)
{
    char root[LABCHECK_PATH_MAX];
    char cap[LABCHECK_PATH_MAX];
    char out_buf[4096];
    char err_buf[2048];
    int rc = -1;
    int before_tmp;

    ASSERT_EQ_INT(0, join_path(root, sizeof(root), tmp_root, "all pass root"));
    ASSERT_EQ_INT(0, mkdir(root, 0700));
    ASSERT_EQ_INT(0, join_path(cap, sizeof(cap), tmp_root, "cap_pass"));
    ASSERT_EQ_INT(0, mkdir(cap, 0700));

    ASSERT_EQ_INT(0, create_bundle(root, 1, 1,
        "#include <stdio.h>\n"
        "int main(void) { int a, b; if (scanf(\"%d %d\", &a, &b) != 2) return 1; printf(\"%d\\n\", a + b); return 0; }\n",
        "4 5\n", "9\n", false));
    ASSERT_EQ_INT(0, create_bundle(root, 2, 1,
        "#include <math.h>\n"
        "#include <stdio.h>\n"
        "int main(void) { double x; if (scanf(\"%lf\", &x) != 1) return 1; printf(\"%.0f\\n\", ceil(sqrt(x))); return 0; }\n",
        "10\n", "4\n", false));

    before_tmp = count_tmp_verify_dirs();
    ASSERT_EQ_INT(0, run_verifier(verifier_bin, root, NULL, cap, &rc,
                                  out_buf, sizeof(out_buf), err_buf, sizeof(err_buf)));
    ASSERT_EQ_INT(0, rc);
    ASSERT_EQ_INT(before_tmp, count_tmp_verify_dirs());
    ASSERT_TRUE(strstr(out_buf, "EXP01-Q01") != NULL);
    ASSERT_TRUE(strstr(out_buf, "EXP02-Q01") != NULL);
    ASSERT_TRUE(strstr(out_buf, "compile=PASS") != NULL);
    ASSERT_TRUE(strstr(out_buf, "status=ACCEPTED") != NULL);
    ASSERT_TRUE(strstr(out_buf, "Overall: 2 bundles, 2 accepted, 0 failed") != NULL);
    ASSERT_TRUE(strstr(out_buf, "PASS") != NULL);
    return 0;
}

static int test_wrong_answer_and_compile_error(const char *verifier_bin, const char *tmp_root)
{
    char root_wa[LABCHECK_PATH_MAX];
    char root_ce[LABCHECK_PATH_MAX];
    char cap[LABCHECK_PATH_MAX];
    char out_buf[4096];
    char err_buf[2048];
    int rc = 0;
    int before_tmp;

    ASSERT_EQ_INT(0, join_path(cap, sizeof(cap), tmp_root, "cap_fail"));
    ASSERT_EQ_INT(0, mkdir(cap, 0700));

    /* Wrong answer reference */
    ASSERT_EQ_INT(0, join_path(root_wa, sizeof(root_wa), tmp_root, "root_wa"));
    ASSERT_EQ_INT(0, mkdir(root_wa, 0700));
    ASSERT_EQ_INT(0, create_bundle(root_wa, 1, 1,
        "#include <stdio.h>\nint main(void) { printf(\"wrong\\n\"); return 0; }\n",
        "", "right\n", false));

    before_tmp = count_tmp_verify_dirs();
    ASSERT_EQ_INT(0, run_verifier(verifier_bin, root_wa, NULL, cap, &rc,
                                  out_buf, sizeof(out_buf), err_buf, sizeof(err_buf)));
    ASSERT_TRUE(rc != 0);
    ASSERT_EQ_INT(before_tmp, count_tmp_verify_dirs());
    ASSERT_TRUE(strstr(out_buf, "EXP01-Q01") != NULL);
    ASSERT_TRUE(strstr(out_buf, "compile=PASS") != NULL);
    ASSERT_TRUE(strstr(out_buf, "status=FAILED") != NULL);
    ASSERT_TRUE(strstr(out_buf, "WRONG_ANSWER") != NULL);
    ASSERT_TRUE(strstr(out_buf, "Overall: 1 bundles, 0 accepted, 1 failed") != NULL);

    /* Compile error reference */
    ASSERT_EQ_INT(0, join_path(root_ce, sizeof(root_ce), tmp_root, "root_ce"));
    ASSERT_EQ_INT(0, mkdir(root_ce, 0700));
    ASSERT_EQ_INT(0, create_bundle(root_ce, 3, 2,
        "int main(void) { int broken = ; return broken; }\n",
        "", "ok\n", false));

    before_tmp = count_tmp_verify_dirs();
    ASSERT_EQ_INT(0, run_verifier(verifier_bin, root_ce, NULL, cap, &rc,
                                  out_buf, sizeof(out_buf), err_buf, sizeof(err_buf)));
    ASSERT_TRUE(rc != 0);
    ASSERT_EQ_INT(before_tmp, count_tmp_verify_dirs());
    ASSERT_TRUE(strstr(out_buf, "EXP03-Q02") != NULL);
    ASSERT_TRUE(strstr(out_buf, "compile=FAIL") != NULL);
    ASSERT_TRUE(strstr(out_buf, "tests=0/1") != NULL);
    ASSERT_TRUE(strstr(out_buf, "status=COMPILE_ERROR") != NULL);
    ASSERT_TRUE(strstr(out_buf, "compile diagnostics") != NULL);
    ASSERT_TRUE(strstr(out_buf, "Overall: 1 bundles, 0 accepted, 1 failed") != NULL);
    return 0;
}

static int test_empty_missing_mixed_and_usage(const char *verifier_bin, const char *tmp_root)
{
    char root_empty[LABCHECK_PATH_MAX];
    char root_missing[LABCHECK_PATH_MAX];
    char root_mixed[LABCHECK_PATH_MAX];
    char cap[LABCHECK_PATH_MAX];
    char out_buf[4096];
    char err_buf[2048];
    int rc = 0;
    int before_tmp;

    ASSERT_EQ_INT(0, join_path(cap, sizeof(cap), tmp_root, "cap_neg"));
    ASSERT_EQ_INT(0, mkdir(cap, 0700));

    /* Empty root */
    ASSERT_EQ_INT(0, join_path(root_empty, sizeof(root_empty), tmp_root, "root_empty"));
    ASSERT_EQ_INT(0, mkdir(root_empty, 0700));
    before_tmp = count_tmp_verify_dirs();
    ASSERT_EQ_INT(0, run_verifier(verifier_bin, root_empty, NULL, cap, &rc,
                                  out_buf, sizeof(out_buf), err_buf, sizeof(err_buf)));
    ASSERT_TRUE(rc != 0);
    ASSERT_EQ_INT(before_tmp, count_tmp_verify_dirs());
    ASSERT_TRUE(strstr(err_buf, "no challenge bundles found") != NULL);

    /* Missing root */
    ASSERT_EQ_INT(0, join_path(root_missing, sizeof(root_missing), tmp_root, "does_not_exist"));
    before_tmp = count_tmp_verify_dirs();
    ASSERT_EQ_INT(0, run_verifier(verifier_bin, root_missing, NULL, cap, &rc,
                                  out_buf, sizeof(out_buf), err_buf, sizeof(err_buf)));
    ASSERT_TRUE(rc != 0);
    ASSERT_EQ_INT(before_tmp, count_tmp_verify_dirs());
    ASSERT_TRUE(strstr(err_buf, "Verification failed:") != NULL);

    /* Mixed valid + malformed recognized bundle -> all-or-nothing rejection */
    ASSERT_EQ_INT(0, join_path(root_mixed, sizeof(root_mixed), tmp_root, "root_mixed"));
    ASSERT_EQ_INT(0, mkdir(root_mixed, 0700));
    ASSERT_EQ_INT(0, create_bundle(root_mixed, 1, 1,
        "#include <stdio.h>\nint main(void) { printf(\"ok\\n\"); return 0; }\n",
        "", "ok\n", false));
    ASSERT_EQ_INT(0, create_bundle(root_mixed, 2, 1,
        "#include <stdio.h>\nint main(void) { printf(\"ok\\n\"); return 0; }\n",
        "", "ok\n", true));

    before_tmp = count_tmp_verify_dirs();
    ASSERT_EQ_INT(0, run_verifier(verifier_bin, root_mixed, NULL, cap, &rc,
                                  out_buf, sizeof(out_buf), err_buf, sizeof(err_buf)));
    ASSERT_TRUE(rc != 0);
    ASSERT_EQ_INT(before_tmp, count_tmp_verify_dirs());
    ASSERT_TRUE(strstr(err_buf, "Verification failed:") != NULL);
    ASSERT_TRUE(strstr(out_buf, "ACCEPTED") == NULL);

    /* Extra CLI argument -> usage error */
    ASSERT_EQ_INT(0, run_verifier(verifier_bin, root_empty, "extra_arg", cap, &rc,
                                  out_buf, sizeof(out_buf), err_buf, sizeof(err_buf)));
    ASSERT_TRUE(rc != 0);
    ASSERT_TRUE(strstr(err_buf, "Usage:") != NULL);
    return 0;
}

static int test_default_root_and_no_user_data_side_effect(const char *verifier_bin, const char *tmp_root)
{
    char abs_verifier[LABCHECK_PATH_MAX];
    char iso_template[] = "/tmp/labcheck_m5_def_XXXXXX";
    char *iso_root = NULL;
    char iso_data[LABCHECK_PATH_MAX];
    char iso_challenges[LABCHECK_PATH_MAX];
    char iso_user_data[LABCHECK_PATH_MAX];
    char iso_attempts[LABCHECK_PATH_MAX];
    char cap[LABCHECK_PATH_MAX];
    char out_buf[4096];
    char err_buf[2048];
    struct stat repo_attempts_st_before;
    struct stat repo_attempts_st_after;
    bool repo_attempts_existed;
    int repo_user_entries_before;
    int rc = 0;
    int before_tmp;

    ASSERT_EQ_INT(0, resolve_abs_path(verifier_bin, abs_verifier, sizeof(abs_verifier)));
    ASSERT_EQ_INT(0, join_path(cap, sizeof(cap), tmp_root, "cap_def"));
    ASSERT_EQ_INT(0, mkdir(cap, 0700));

    iso_root = mkdtemp(iso_template);
    ASSERT_TRUE(iso_root != NULL);

    if (join_path(iso_data, sizeof(iso_data), iso_root, "data") != 0 ||
        mkdir(iso_data, 0700) != 0 ||
        join_path(iso_challenges, sizeof(iso_challenges), iso_data, "challenges") != 0 ||
        mkdir(iso_challenges, 0700) != 0 ||
        join_path(iso_user_data, sizeof(iso_user_data), iso_root, "user_data") != 0 ||
        mkdir(iso_user_data, 0700) != 0 ||
        join_path(iso_attempts, sizeof(iso_attempts), iso_user_data, "attempts.tsv") != 0) {
        (void)remove_tree(iso_root);
        return 1;
    }

    ASSERT_EQ_INT(0, count_dir_entries(iso_challenges));
    ASSERT_EQ_INT(0, count_dir_entries(iso_user_data));
    repo_user_entries_before = count_dir_entries("user_data");
    repo_attempts_existed = (lstat("user_data/attempts.tsv", &repo_attempts_st_before) == 0);
    before_tmp = count_tmp_verify_dirs();

    /* Default invocation inside an isolated cwd with empty data/challenges fails closed. */
    if (run_verifier_in_dir(abs_verifier, iso_root, NULL, NULL, cap, &rc,
                            out_buf, sizeof(out_buf), err_buf, sizeof(err_buf)) != 0 ||
        rc == 0 ||
        count_tmp_verify_dirs() != before_tmp ||
        strstr(err_buf, "no challenge bundles found") == NULL ||
        count_dir_entries(iso_user_data) != 0 ||
        access(iso_attempts, F_OK) == 0 ||
        count_dir_entries("user_data") != repo_user_entries_before) {
        (void)remove_tree(iso_root);
        return 1;
    }

    if (!repo_attempts_existed) {
        if (access("user_data/attempts.tsv", F_OK) == 0) {
            (void)remove_tree(iso_root);
            return 1;
        }
    } else if (lstat("user_data/attempts.tsv", &repo_attempts_st_after) != 0 ||
               repo_attempts_st_after.st_size != repo_attempts_st_before.st_size ||
               repo_attempts_st_after.st_mtim.tv_sec != repo_attempts_st_before.st_mtim.tv_sec ||
               repo_attempts_st_after.st_mtim.tv_nsec != repo_attempts_st_before.st_mtim.tv_nsec) {
        (void)remove_tree(iso_root);
        return 1;
    }

    ASSERT_EQ_INT(0, remove_tree(iso_root));
    return 0;
}

int main(int argc, char **argv)
{
    const char *verifier_bin;
    char tmp_template[] = "/tmp/labcheck_m5_test_XXXXXX";
    char *tmp_root;
    int failures = 0;

    if (argc != 2 || argv[1][0] == '\0') {
        fprintf(stderr, "Usage: %s <abs_path_to_verify_challenges>\n", argv[0]);
        return 1;
    }
    verifier_bin = argv[1];

    tmp_root = mkdtemp(tmp_template);
    if (tmp_root == NULL) {
        fprintf(stderr, "mkdtemp failed\n");
        return 1;
    }

    if (test_all_pass_and_spaces(verifier_bin, tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: all_pass_and_spaces\n");
    }
    if (test_wrong_answer_and_compile_error(verifier_bin, tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: wrong_answer_and_compile_error\n");
    }
    if (test_empty_missing_mixed_and_usage(verifier_bin, tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: empty_missing_mixed_and_usage\n");
    }
    if (test_default_root_and_no_user_data_side_effect(verifier_bin, tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: default_root_and_no_user_data_side_effect\n");
    }

    (void)remove_tree(tmp_root);
    printf("Summary: %d/4 tests passed.\n", 4 - failures);
    return (failures == 0) ? 0 : 1;
}
