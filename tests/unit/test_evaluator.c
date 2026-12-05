#include "evaluator.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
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

static void init_test_challenge(Challenge *ch,
                                const char *id,
                                int marks,
                                ComparatorType comp,
                                double tol,
                                OutputMode out_mode,
                                int test_count)
{
    memset(ch, 0, sizeof(*ch));
    memcpy(ch->id, id, strlen(id) + 1U);
    ch->experiment = 1;
    ch->marks = marks;
    ch->comparator = comp;
    ch->float_tolerance = tol;
    ch->input_mode = INPUT_MODE_STDIN;
    ch->output_mode = out_mode;
    ch->limits.timeout_ms = LABCHECK_DEFAULT_TIMEOUT_MS;
    ch->limits.memory_limit_mb = LABCHECK_DEFAULT_MEM_LIMIT_MB;
    ch->limits.output_limit_bytes = LABCHECK_DEFAULT_OUTPUT_LIMIT_BYTES;
    ch->limits.max_open_fds = LABCHECK_DEFAULT_MAX_OPEN_FDS;
    ch->test_count = test_count;
}

static int test_comparator_exact(void)
{
    char diff[128];
    char tiny[10];

    ASSERT_TRUE(evaluator_compare_outputs(COMP_EXACT, 0.0, "", 0, "", 0, diff, sizeof(diff)));
    ASSERT_TRUE(evaluator_compare_outputs(COMP_EXACT, 0.0, NULL, 0, "", 0, diff, sizeof(diff)));
    ASSERT_TRUE(evaluator_compare_outputs(COMP_EXACT, 0.0, "a\r\nb\r\n", 6, "a\nb\n", 4, diff, sizeof(diff)));

    /* Exact preserves spaces, trailing empty lines, and lone CR. */
    ASSERT_TRUE(!evaluator_compare_outputs(COMP_EXACT, 0.0, "a\n", 2, "a \n", 3, diff, sizeof(diff)));
    ASSERT_TRUE(diff[0] != '\0');
    ASSERT_TRUE(!evaluator_compare_outputs(COMP_EXACT, 0.0, "a\n", 2, "a\n\n", 3, diff, sizeof(diff)));
    ASSERT_TRUE(!evaluator_compare_outputs(COMP_EXACT, 0.0, "a\nb", 3, "a\rb", 3, diff, sizeof(diff)));
    ASSERT_TRUE(!evaluator_compare_outputs(COMP_EXACT, 0.0, "", 0, "\n", 1, diff, sizeof(diff)));

    /* Tiny diff_buf must remain bounded and NUL-terminated. */
    memset(tiny, 'X', sizeof(tiny));
    ASSERT_TRUE(!evaluator_compare_outputs(COMP_EXACT, 0.0, "abc", 3, "axc", 3, tiny, sizeof(tiny)));
    ASSERT_TRUE(tiny[sizeof(tiny) - 1U] == '\0');
    ASSERT_TRUE(!evaluator_compare_outputs(COMP_EXACT, 0.0, "abc", 3, "axc", 3, NULL, 0));
    return 0;
}

static int test_comparator_norm_ws(void)
{
    char diff[128];

    ASSERT_TRUE(evaluator_compare_outputs(COMP_NORM_WS, 0.0, "", 0, "", 0, diff, sizeof(diff)));
    ASSERT_TRUE(evaluator_compare_outputs(COMP_NORM_WS, 0.0, "", 0, "  \t \r\n\n", 7, diff, sizeof(diff)));
    ASSERT_TRUE(evaluator_compare_outputs(COMP_NORM_WS, 0.0,
                                          "  hello\t\tworld \r\n  foo   bar\t\r\n  \t \r\n", 37,
                                          "hello world\nfoo bar", 19,
                                          diff, sizeof(diff)));

    /* Middle blank lines and row boundaries are preserved. */
    ASSERT_TRUE(evaluator_compare_outputs(COMP_NORM_WS, 0.0,
                                          "row1\n   \t  \nrow2\n", 17,
                                          "row1\n\nrow2\n\n", 12,
                                          diff, sizeof(diff)));
    ASSERT_TRUE(!evaluator_compare_outputs(COMP_NORM_WS, 0.0,
                                           "row1\nrow2\n", 10,
                                           "row1\n\nrow2\n", 11,
                                           diff, sizeof(diff)));
    ASSERT_TRUE(!evaluator_compare_outputs(COMP_NORM_WS, 0.0,
                                           "1 2\n3 4\n", 8,
                                           "1 2 3 4\n", 8,
                                           diff, sizeof(diff)));
    return 0;
}

static int test_comparator_float_tol(void)
{
    char diff[128];

    /* Within and outside tolerance, CRLF, whitespace normalization. */
    ASSERT_TRUE(evaluator_compare_outputs(COMP_FLOAT_TOL, 0.01,
                                          "Area: 188.40\r\nCost: 2835\r\n  \t \r\n", 32,
                                          "  Area:\t188.409\nCost:   2835\n", 29,
                                          diff, sizeof(diff)));
    ASSERT_TRUE(!evaluator_compare_outputs(COMP_FLOAT_TOL, 0.01,
                                           "Area: 188.40\n", 13,
                                           "Area: 188.42\n", 13,
                                           diff, sizeof(diff)));
    ASSERT_TRUE(strstr(diff, "Line 1") != NULL);
    ASSERT_TRUE(strstr(diff, "token 2") != NULL);

    /* Suffix matching vs mismatch. */
    ASSERT_TRUE(evaluator_compare_outputs(COMP_FLOAT_TOL, 0.01,
                                          "85.5%\n", 6, "85.5000%\n", 9,
                                          diff, sizeof(diff)));
    ASSERT_TRUE(!evaluator_compare_outputs(COMP_FLOAT_TOL, 0.01,
                                           "85.5%\n", 6, "85.5kg\n", 7,
                                           diff, sizeof(diff)));
    ASSERT_TRUE(!evaluator_compare_outputs(COMP_FLOAT_TOL, 0.01,
                                           "85.5%\n", 6, "85.5 kg\n", 8,
                                           diff, sizeof(diff)));

    /* Row boundaries and token count preserved. */
    ASSERT_TRUE(!evaluator_compare_outputs(COMP_FLOAT_TOL, 0.01,
                                           "1.0 2.0\n3.0 4.0\n", 16,
                                           "1.0 2.0 3.0 4.0\n", 16,
                                           diff, sizeof(diff)));

    /* Reject hex floats, NaN, Inf, ERANGE, malformed numbers, and bad tolerances. */
    ASSERT_TRUE(!evaluator_compare_outputs(COMP_FLOAT_TOL, 0.01,
                                           "0x1.0p0\n", 8, "1.0\n", 4,
                                           diff, sizeof(diff)));
    ASSERT_TRUE(!evaluator_compare_outputs(COMP_FLOAT_TOL, 0.01,
                                           "+0X1p0\n", 7, "1.0\n", 4,
                                           diff, sizeof(diff)));
    ASSERT_TRUE(evaluator_compare_outputs(COMP_FLOAT_TOL, 0.01,
                                          "0x1.0p0\n", 8, "0x1.0p0\n", 8,
                                          diff, sizeof(diff)));
    ASSERT_TRUE(!evaluator_compare_outputs(COMP_FLOAT_TOL, 0.01,
                                           "NaN\n", 4, "0.0\n", 4,
                                           diff, sizeof(diff)));
    ASSERT_TRUE(!evaluator_compare_outputs(COMP_FLOAT_TOL, 0.01,
                                           "nan\n", 4, "NaN\n", 4,
                                           diff, sizeof(diff)));
    ASSERT_TRUE(evaluator_compare_outputs(COMP_FLOAT_TOL, 0.01,
                                          "NaN\n", 4, "NaN\n", 4,
                                          diff, sizeof(diff)));
    ASSERT_TRUE(!evaluator_compare_outputs(COMP_FLOAT_TOL, 0.01,
                                           "Inf\n", 4, "1e308\n", 6,
                                           diff, sizeof(diff)));
    ASSERT_TRUE(!evaluator_compare_outputs(COMP_FLOAT_TOL, 0.01,
                                           "1e400\n", 6, "1e401\n", 6,
                                           diff, sizeof(diff)));
    ASSERT_TRUE(!evaluator_compare_outputs(COMP_FLOAT_TOL, 0.01,
                                           "1e-400\n", 7, "0.0\n", 4,
                                           diff, sizeof(diff)));
    ASSERT_TRUE(!evaluator_compare_outputs(COMP_FLOAT_TOL, 0.0,
                                           "1.0\n", 4, "1.0\n", 4,
                                           diff, sizeof(diff)));
    ASSERT_TRUE(!evaluator_compare_outputs(COMP_FLOAT_TOL, -0.01,
                                           "1.0\n", 4, "1.0\n", 4,
                                           diff, sizeof(diff)));
    ASSERT_TRUE(!evaluator_compare_outputs((ComparatorType)99, 0.01,
                                           "1.0\n", 4, "1.0\n", 4,
                                           diff, sizeof(diff)));
    return 0;
}

static int test_rollup_and_scoring(void)
{
    ASSERT_EQ_INT(ATTEMPT_INFRA_ERROR, evaluator_rollup_status(false, true, 0, 3));
    ASSERT_EQ_INT(ATTEMPT_INFRA_ERROR, evaluator_rollup_status(true, true, 3, 3));
    ASSERT_EQ_INT(ATTEMPT_COMPILE_ERROR, evaluator_rollup_status(false, false, 0, 3));
    ASSERT_EQ_INT(ATTEMPT_ACCEPTED, evaluator_rollup_status(true, false, 3, 3));
    ASSERT_EQ_INT(ATTEMPT_PARTIAL, evaluator_rollup_status(true, false, 2, 3));
    ASSERT_EQ_INT(ATTEMPT_FAILED, evaluator_rollup_status(true, false, 0, 3));
    ASSERT_EQ_INT(ATTEMPT_INFRA_ERROR, evaluator_rollup_status(true, false, 0, 0));

    /* Non-10 marks (25 and 40) and zero/divide-by-zero protection. */
    ASSERT_TRUE(fabs(evaluator_compute_marks(25, 0, 3) - 0.0) < 1e-12);
    ASSERT_TRUE(fabs(evaluator_compute_marks(25, 2, 3) - (50.0 / 3.0)) < 1e-12);
    ASSERT_TRUE(fabs(evaluator_compute_marks(25, 3, 3) - 25.0) < 1e-12);
    ASSERT_TRUE(fabs(evaluator_compute_marks(40, 3, 5) - 24.0) < 1e-12);
    ASSERT_TRUE(fabs(evaluator_compute_marks(25, 1, 0) - 0.0) < 1e-12);
    ASSERT_TRUE(fabs(evaluator_compute_marks(0, 1, 1) - 0.0) < 1e-12);

    ASSERT_TRUE(strcmp(evaluator_test_status_str(TEST_PASS), "PASS") == 0);
    ASSERT_TRUE(strcmp(evaluator_test_status_str(TEST_FILE_OUTPUT_MISMATCH), "FILE_OUTPUT_MISMATCH") == 0);
    ASSERT_TRUE(strcmp(evaluator_attempt_status_str(ATTEMPT_PARTIAL), "PARTIAL") == 0);
    ASSERT_TRUE(strcmp(evaluator_attempt_status_str(ATTEMPT_INFRA_ERROR), "INFRA_ERROR") == 0);
    return 0;
}

static int test_eval_all_pass_partial_and_non10_marks(const char *tmp_root)
{
    char work_root[LABCHECK_DIR_MAX];
    char src[LABCHECK_PATH_MAX];
    char bin[LABCHECK_PATH_MAX];
    Challenge ch;
    AttemptResult res;

    ASSERT_EQ_INT(0, join_path(work_root, sizeof(work_root), tmp_root, "work_marks"));
    ASSERT_EQ_INT(0, mkdir(work_root, 0700));
    ASSERT_EQ_INT(0, join_path(src, sizeof(src), tmp_root, "add_prog.c"));
    ASSERT_EQ_INT(0, join_path(bin, sizeof(bin), tmp_root, "add_prog_bin"));

    ASSERT_EQ_INT(0, write_text_file(src,
        "#include <stdio.h>\n"
        "int main(void) {\n"
        "    int a = 0, b = 0;\n"
        "    if (scanf(\"%d %d\", &a, &b) != 2) return 1;\n"
        "    printf(\"%d\\n\", a + b);\n"
        "    return 0;\n"
        "}\n"));

    init_test_challenge(&ch, "EXP99-Q01", 25, COMP_EXACT, 0.0, OUTPUT_MODE_STDOUT, 3);
    for (int i = 0; i < 3; i++) {
        char in_name[32];
        char out_name[32];
        snprintf(in_name, sizeof(in_name), "t%d.in", i + 1);
        snprintf(out_name, sizeof(out_name), "t%d.out", i + 1);
        ASSERT_EQ_INT(0, join_path(ch.tests[i].input_path, sizeof(ch.tests[i].input_path), tmp_root, in_name));
        ASSERT_EQ_INT(0, join_path(ch.tests[i].expected_stdout_path, sizeof(ch.tests[i].expected_stdout_path), tmp_root, out_name));
        ch.tests[i].index = i + 1;
    }
    ASSERT_EQ_INT(0, write_text_file(ch.tests[0].input_path, "2 3\n"));
    ASSERT_EQ_INT(0, write_text_file(ch.tests[0].expected_stdout_path, "5\n"));
    ASSERT_EQ_INT(0, write_text_file(ch.tests[1].input_path, "10 20\n"));
    ASSERT_EQ_INT(0, write_text_file(ch.tests[1].expected_stdout_path, "30\n"));
    ASSERT_EQ_INT(0, write_text_file(ch.tests[2].input_path, "-4 9\n"));
    ASSERT_EQ_INT(0, write_text_file(ch.tests[2].expected_stdout_path, "5\n"));

    ASSERT_EQ_INT(0, evaluator_evaluate_submission(&ch, src, bin, work_root, &res));
    ASSERT_EQ_INT(ATTEMPT_ACCEPTED, res.status);
    ASSERT_EQ_INT(3, res.total_tests);
    ASSERT_EQ_INT(3, res.passed_tests);
    ASSERT_EQ_INT(25, res.max_marks);
    ASSERT_TRUE(fabs(res.earned_marks - 25.0) < 1e-12);
    ASSERT_TRUE(!res.has_warnings);
    for (int i = 0; i < 3; i++) {
        ASSERT_EQ_INT(TEST_PASS, res.tests[i].status);
    }
    attempt_result_free(&res);

    /* Make test 2 fail with wrong answer -> PARTIAL, 2/3 of 25 marks. */
    ASSERT_EQ_INT(0, write_text_file(ch.tests[1].expected_stdout_path, "999\n"));
    ASSERT_EQ_INT(0, evaluator_evaluate_submission(&ch, src, bin, work_root, &res));
    ASSERT_EQ_INT(ATTEMPT_PARTIAL, res.status);
    ASSERT_EQ_INT(2, res.passed_tests);
    ASSERT_TRUE(fabs(res.earned_marks - (50.0 / 3.0)) < 1e-12);
    ASSERT_EQ_INT(TEST_PASS, res.tests[0].status);
    ASSERT_EQ_INT(TEST_WRONG_ANSWER, res.tests[1].status);
    ASSERT_EQ_INT(TEST_PASS, res.tests[2].status);
    ASSERT_EQ_INT(0, count_dir_entries(work_root));
    attempt_result_free(&res);
    return 0;
}

static int test_eval_compile_error_warnings_and_infra_error(const char *tmp_root)
{
    char work_root[LABCHECK_DIR_MAX];
    char src_bad[LABCHECK_PATH_MAX];
    char src_warn[LABCHECK_PATH_MAX];
    char bin[LABCHECK_PATH_MAX];
    char empty_path_dir[LABCHECK_DIR_MAX];
    const char *orig_path = getenv("PATH");
    char saved_path[4096];
    Challenge ch;
    AttemptResult res;

    ASSERT_TRUE(orig_path != NULL);
    ASSERT_TRUE(strlen(orig_path) < sizeof(saved_path));
    memcpy(saved_path, orig_path, strlen(orig_path) + 1U);

    ASSERT_EQ_INT(0, join_path(work_root, sizeof(work_root), tmp_root, "work_comp"));
    ASSERT_EQ_INT(0, mkdir(work_root, 0700));
    ASSERT_EQ_INT(0, join_path(src_bad, sizeof(src_bad), tmp_root, "bad.c"));
    ASSERT_EQ_INT(0, join_path(src_warn, sizeof(src_warn), tmp_root, "warn.c"));
    ASSERT_EQ_INT(0, join_path(bin, sizeof(bin), tmp_root, "comp_bin"));

    ASSERT_EQ_INT(0, write_text_file(src_bad, "int main(void) { int x = ; return x; }\n"));
    ASSERT_EQ_INT(0, write_text_file(src_warn,
        "#include <stdio.h>\n"
        "int main(void) { int unused = 5; printf(\"hi\\n\"); return 0; }\n"));

    init_test_challenge(&ch, "EXP99-Q02", 15, COMP_EXACT, 0.0, OUTPUT_MODE_STDOUT, 1);
    ch.tests[0].index = 1;
    ASSERT_EQ_INT(0, join_path(ch.tests[0].input_path, sizeof(ch.tests[0].input_path), tmp_root, "comp.in"));
    ASSERT_EQ_INT(0, join_path(ch.tests[0].expected_stdout_path, sizeof(ch.tests[0].expected_stdout_path), tmp_root, "comp.out"));
    ASSERT_EQ_INT(0, write_text_file(ch.tests[0].input_path, ""));
    ASSERT_EQ_INT(0, write_text_file(ch.tests[0].expected_stdout_path, "hi\n"));

    /* Compile failure -> ATTEMPT_COMPILE_ERROR, 0 marks, diagnostics preserved. */
    ASSERT_EQ_INT(0, evaluator_evaluate_submission(&ch, src_bad, bin, work_root, &res));
    ASSERT_EQ_INT(ATTEMPT_COMPILE_ERROR, res.status);
    ASSERT_EQ_INT(0, res.passed_tests);
    ASSERT_EQ_INT(1, res.total_tests);
    ASSERT_TRUE(fabs(res.earned_marks - 0.0) < 1e-12);
    ASSERT_TRUE(res.compile_diagnostics != NULL);
    attempt_result_free(&res);

    /* Compile with warnings -> ATTEMPT_ACCEPTED and has_warnings == true. */
    ASSERT_EQ_INT(0, evaluator_evaluate_submission(&ch, src_warn, bin, work_root, &res));
    ASSERT_EQ_INT(ATTEMPT_ACCEPTED, res.status);
    ASSERT_TRUE(res.has_warnings);
    ASSERT_TRUE(res.compile_diagnostics != NULL);
    ASSERT_TRUE(strstr(res.compile_diagnostics, "unused") != NULL);
    attempt_result_free(&res);

    /* Compiler infra failure (no gcc in PATH) -> ATTEMPT_INFRA_ERROR, returns -1. */
    ASSERT_EQ_INT(0, join_path(empty_path_dir, sizeof(empty_path_dir), tmp_root, "no_gcc_dir"));
    ASSERT_EQ_INT(0, mkdir(empty_path_dir, 0700));
    ASSERT_EQ_INT(0, setenv("PATH", empty_path_dir, 1));
    ASSERT_EQ_INT(-1, evaluator_evaluate_submission(&ch, src_warn, bin, work_root, &res));
    (void)setenv("PATH", saved_path, 1);
    ASSERT_EQ_INT(ATTEMPT_INFRA_ERROR, res.status);
    ASSERT_TRUE(fabs(res.earned_marks - 0.0) < 1e-12);
    attempt_result_free(&res);

    /* Runner/bundle infra error (missing expected stdout file) -> ATTEMPT_INFRA_ERROR, returns -1. */
    ASSERT_EQ_INT(0, join_path(ch.tests[0].expected_stdout_path, sizeof(ch.tests[0].expected_stdout_path), tmp_root, "missing_exp.out"));
    ASSERT_EQ_INT(-1, evaluator_evaluate_submission(&ch, src_warn, bin, work_root, &res));
    ASSERT_EQ_INT(ATTEMPT_INFRA_ERROR, res.status);
    ASSERT_EQ_INT(TEST_INFRA_ERROR, res.tests[0].status);
    attempt_result_free(&res);
    return 0;
}

static int test_eval_status_precedence_and_runtime_limits(const char *tmp_root)
{
    char work_root[LABCHECK_DIR_MAX];
    char src[LABCHECK_PATH_MAX];
    char bin[LABCHECK_PATH_MAX];
    char files_dir[LABCHECK_PATH_MAX];
    char exp_file[LABCHECK_PATH_MAX];
    Challenge ch;
    AttemptResult res;

    ASSERT_EQ_INT(0, join_path(work_root, sizeof(work_root), tmp_root, "work_prec"));
    ASSERT_EQ_INT(0, mkdir(work_root, 0700));
    ASSERT_EQ_INT(0, join_path(src, sizeof(src), tmp_root, "prec_prog.c"));
    ASSERT_EQ_INT(0, join_path(bin, sizeof(bin), tmp_root, "prec_bin"));
    ASSERT_EQ_INT(0, join_path(files_dir, sizeof(files_dir), tmp_root, "prec_files"));
    ASSERT_EQ_INT(0, mkdir(files_dir, 0700));
    ASSERT_EQ_INT(0, join_path(exp_file, sizeof(exp_file), files_dir, "out.txt"));
    ASSERT_EQ_INT(0, write_text_file(exp_file, "expected-file\n"));

    /*
     * Mode 0: PASS (stdout + file match)
     * Mode 1: Wrong stdout AND wrong file -> TEST_WRONG_ANSWER (WA > file)
     * Mode 2: Right stdout AND missing file -> TEST_FILE_OUTPUT_MISMATCH
     * Mode 3: Exit code 3 AND wrong stdout -> TEST_RUNTIME_ERROR (RE > WA)
     * Mode 4: SIGSEGV -> TEST_RUNTIME_ERROR
     * Mode 5: Output > limit (triggers SIGXFSZ + truncated) -> TEST_OUTPUT_LIMIT_EXCEEDED (OLE > RE)
     * Mode 6: Infinite loop (triggers timed_out + SIGKILL) -> TEST_TIME_LIMIT_EXCEEDED (TLE > RE)
     */
    ASSERT_EQ_INT(0, write_text_file(src,
        "#include <signal.h>\n"
        "#include <stdio.h>\n"
        "int main(void) {\n"
        "    int mode = 0;\n"
        "    if (scanf(\"%d\", &mode) != 1) return 9;\n"
        "    if (mode == 0) {\n"
        "        FILE *fp = fopen(\"out.txt\", \"w\");\n"
        "        if (!fp) return 2;\n"
        "        fprintf(fp, \"expected-file\\n\"); fclose(fp);\n"
        "        printf(\"ok\\n\"); return 0;\n"
        "    } else if (mode == 1) {\n"
        "        FILE *fp = fopen(\"out.txt\", \"w\");\n"
        "        if (fp) { fprintf(fp, \"wrong-file\\n\"); fclose(fp); }\n"
        "        printf(\"wrong-stdout\\n\"); return 0;\n"
        "    } else if (mode == 2) {\n"
        "        printf(\"ok\\n\"); return 0;\n"
        "    } else if (mode == 3) {\n"
        "        printf(\"wrong-stdout\\n\"); return 3;\n"
        "    } else if (mode == 4) {\n"
        "        raise(SIGSEGV); return 0;\n"
        "    } else if (mode == 5) {\n"
        "        char buf[1024];\n"
        "        for (size_t i = 0; i < sizeof(buf); i++) buf[i] = 'A';\n"
        "        for (int i = 0; i < 80; i++) fwrite(buf, 1, sizeof(buf), stdout);\n"
        "        fflush(stdout); return 0;\n"
        "    } else if (mode == 6) {\n"
        "        volatile int k = 1; while (k) {}\n"
        "    }\n"
        "    return 0;\n"
        "}\n"));

    init_test_challenge(&ch, "EXP99-Q03", 35, COMP_EXACT, 0.0, OUTPUT_MODE_STDOUT_FILES, 7);
    ch.limits.timeout_ms = 150;
    ch.file_check_count = 1;
    memcpy(ch.file_checks[0], "out.txt", 8);

    for (int i = 0; i < 7; i++) {
        char in_name[32];
        char out_name[32];
        char mode_buf[16];
        snprintf(in_name, sizeof(in_name), "p%d.in", i);
        snprintf(out_name, sizeof(out_name), "p%d.out", i);
        snprintf(mode_buf, sizeof(mode_buf), "%d\n", i);
        ch.tests[i].index = i + 1;
        ASSERT_EQ_INT(0, join_path(ch.tests[i].input_path, sizeof(ch.tests[i].input_path), tmp_root, in_name));
        ASSERT_EQ_INT(0, join_path(ch.tests[i].expected_stdout_path, sizeof(ch.tests[i].expected_stdout_path), tmp_root, out_name));
        memcpy(ch.tests[i].expected_files_dir, files_dir, strlen(files_dir) + 1U);
        ASSERT_EQ_INT(0, write_text_file(ch.tests[i].input_path, mode_buf));
        ASSERT_EQ_INT(0, write_text_file(ch.tests[i].expected_stdout_path, "ok\n"));
    }

    ASSERT_EQ_INT(0, evaluator_evaluate_submission(&ch, src, bin, work_root, &res));
    ASSERT_EQ_INT(ATTEMPT_PARTIAL, res.status);
    ASSERT_EQ_INT(1, res.passed_tests);
    ASSERT_EQ_INT(7, res.total_tests);
    ASSERT_TRUE(fabs(res.earned_marks - 5.0) < 1e-12);

    ASSERT_EQ_INT(TEST_PASS, res.tests[0].status);
    ASSERT_EQ_INT(TEST_WRONG_ANSWER, res.tests[1].status);
    ASSERT_EQ_INT(TEST_FILE_OUTPUT_MISMATCH, res.tests[2].status);
    ASSERT_EQ_INT(TEST_RUNTIME_ERROR, res.tests[3].status);
    ASSERT_EQ_INT(TEST_RUNTIME_ERROR, res.tests[4].status);
    ASSERT_EQ_INT(SIGSEGV, res.tests[4].term_signal);
    ASSERT_EQ_INT(TEST_OUTPUT_LIMIT_EXCEEDED, res.tests[5].status);
    ASSERT_EQ_INT(TEST_TIME_LIMIT_EXCEEDED, res.tests[6].status);
    attempt_result_free(&res);

    /* Oversized declared file triggers OLE precedence over FILE_OUTPUT_MISMATCH. */
    ASSERT_EQ_INT(0, write_text_file(src,
        "#include <stdio.h>\n"
        "int main(void) {\n"
        "    FILE *fp = fopen(\"out.txt\", \"wb\");\n"
        "    if (fp) { for (int i = 0; i < 600; i++) fputc('Z', fp); fclose(fp); }\n"
        "    printf(\"ok\\n\"); return 0;\n"
        "}\n"));
    ch.test_count = 1;
    ch.limits.output_limit_bytes = 256;
    ASSERT_EQ_INT(0, evaluator_evaluate_submission(&ch, src, bin, work_root, &res));
    ASSERT_EQ_INT(ATTEMPT_FAILED, res.status);
    ASSERT_EQ_INT(TEST_OUTPUT_LIMIT_EXCEEDED, res.tests[0].status);
    ASSERT_EQ_INT(0, count_dir_entries(work_root));
    attempt_result_free(&res);
    attempt_result_free(&res);
    attempt_result_free(NULL);
    return 0;
}

static int test_repeated_eval_no_fd_or_dir_leak(const char *tmp_root)
{
    char work_root[LABCHECK_DIR_MAX];
    char src[LABCHECK_PATH_MAX];
    char bin[LABCHECK_PATH_MAX];
    Challenge ch;
    int initial_fds;

    ASSERT_EQ_INT(0, join_path(work_root, sizeof(work_root), tmp_root, "work_rep"));
    ASSERT_EQ_INT(0, mkdir(work_root, 0700));
    ASSERT_EQ_INT(0, join_path(src, sizeof(src), tmp_root, "rep.c"));
    ASSERT_EQ_INT(0, join_path(bin, sizeof(bin), tmp_root, "rep_bin"));
    ASSERT_EQ_INT(0, write_text_file(src,
        "#include <stdio.h>\nint main(void) { printf(\"ok\\n\"); return 0; }\n"));

    init_test_challenge(&ch, "EXP99-Q04", 10, COMP_EXACT, 0.0, OUTPUT_MODE_STDOUT, 1);
    ch.tests[0].index = 1;
    ASSERT_EQ_INT(0, join_path(ch.tests[0].input_path, sizeof(ch.tests[0].input_path), tmp_root, "rep.in"));
    ASSERT_EQ_INT(0, join_path(ch.tests[0].expected_stdout_path, sizeof(ch.tests[0].expected_stdout_path), tmp_root, "rep.out"));
    ASSERT_EQ_INT(0, write_text_file(ch.tests[0].input_path, ""));
    ASSERT_EQ_INT(0, write_text_file(ch.tests[0].expected_stdout_path, "ok\n"));

    initial_fds = count_open_fds();
    for (int i = 0; i < 6; i++) {
        AttemptResult res;
        ASSERT_EQ_INT(0, evaluator_evaluate_submission(&ch, src, bin, work_root, &res));
        ASSERT_EQ_INT(ATTEMPT_ACCEPTED, res.status);
        attempt_result_free(&res);
    }

    ASSERT_EQ_INT(initial_fds, count_open_fds());
    ASSERT_EQ_INT(0, count_dir_entries(work_root));
    return 0;
}

int main(void)
{
    char tmp_template[] = "/tmp/labcheck_m3_eval_XXXXXX";
    char *tmp_root = mkdtemp(tmp_template);
    int failures = 0;

    if (tmp_root == NULL) {
        fprintf(stderr, "mkdtemp failed\n");
        return 1;
    }

    if (test_comparator_exact() != 0) {
        failures++;
    } else {
        printf("PASS: comparator_exact\n");
    }
    if (test_comparator_norm_ws() != 0) {
        failures++;
    } else {
        printf("PASS: comparator_norm_ws\n");
    }
    if (test_comparator_float_tol() != 0) {
        failures++;
    } else {
        printf("PASS: comparator_float_tol\n");
    }
    if (test_rollup_and_scoring() != 0) {
        failures++;
    } else {
        printf("PASS: rollup_and_scoring\n");
    }
    if (test_eval_all_pass_partial_and_non10_marks(tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: eval_all_pass_partial_and_non10_marks\n");
    }
    if (test_eval_compile_error_warnings_and_infra_error(tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: eval_compile_error_warnings_and_infra_error\n");
    }
    if (test_eval_status_precedence_and_runtime_limits(tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: eval_status_precedence_and_runtime_limits\n");
    }
    if (test_repeated_eval_no_fd_or_dir_leak(tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: repeated_eval_no_fd_or_dir_leak\n");
    }

    (void)remove_tree(tmp_root);
    printf("Summary: %d/8 tests passed.\n", 8 - failures);
    return (failures == 0) ? 0 : 1;
}
