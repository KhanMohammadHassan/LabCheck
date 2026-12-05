#include "storage.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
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

static AttemptRecord make_record(const char *id,
                                 int attempt_no,
                                 time_t ts,
                                 AttemptStatus status,
                                 int passed,
                                 int total,
                                 int max_marks,
                                 double earned,
                                 const char *src_rel)
{
    AttemptRecord r;
    memset(&r, 0, sizeof(r));
    memcpy(r.challenge_id, id, strlen(id) + 1U);
    r.attempt_no = attempt_no;
    r.timestamp = ts;
    r.status = status;
    r.passed_tests = passed;
    r.total_tests = total;
    r.max_marks = max_marks;
    r.earned_marks = earned;
    memcpy(r.source_rel_path, src_rel, strlen(src_rel) + 1U);
    return r;
}

static int test_init_dirs_and_path_builders(const char *tmp_root)
{
    char udir[LABCHECK_DIR_MAX];
    char sub[LABCHECK_PATH_MAX];
    char bld[LABCHECK_PATH_MAX];
    char abs_p[LABCHECK_PATH_MAX];
    char rel_p[LABCHECK_REL_PATH_MAX];
    char small_buf[8];
    char overlong[LABCHECK_DIR_MAX + 16];
    char err[256];
    struct stat st;

    ASSERT_EQ_INT(0, join_path(udir, sizeof(udir), tmp_root, "user_data_new"));
    ASSERT_EQ_INT(0, storage_init_dirs(udir, err, sizeof(err)));
    ASSERT_EQ_INT(0, storage_init_dirs(udir, err, sizeof(err)));

    ASSERT_EQ_INT(0, join_path(sub, sizeof(sub), udir, "submissions"));
    ASSERT_EQ_INT(0, join_path(bld, sizeof(bld), udir, "build"));
    ASSERT_EQ_INT(0, lstat(udir, &st));
    ASSERT_TRUE(S_ISDIR(st.st_mode));
    ASSERT_EQ_INT(0, lstat(sub, &st));
    ASSERT_TRUE(S_ISDIR(st.st_mode));
    ASSERT_EQ_INT(0, lstat(bld, &st));
    ASSERT_TRUE(S_ISDIR(st.st_mode));

    ASSERT_EQ_INT(0, storage_build_submission_path(udir, "EXP01-Q01",
                                                   abs_p, sizeof(abs_p),
                                                   rel_p, sizeof(rel_p)));
    ASSERT_TRUE(strstr(abs_p, "/submissions/EXP01-Q01.c") != NULL);
    ASSERT_TRUE(strcmp(rel_p, "submissions/EXP01-Q01.c") == 0);

    ASSERT_EQ_INT(0, storage_build_submission_path(udir, "EXP01-Q01",
                                                   abs_p, sizeof(abs_p),
                                                   NULL, 0));
    ASSERT_EQ_INT(0, storage_build_binary_path(udir, "EXP01-Q01",
                                               abs_p, sizeof(abs_p)));
    ASSERT_TRUE(strstr(abs_p, "/build/EXP01-Q01") != NULL);

    /* Reject traversal, invalid IDs, control chars, small buffers, and overlong paths. */
    ASSERT_EQ_INT(-1, storage_build_submission_path(udir, "../bad", abs_p, sizeof(abs_p), rel_p, sizeof(rel_p)));
    ASSERT_EQ_INT(-1, storage_build_submission_path(udir, "EXP01/Q01", abs_p, sizeof(abs_p), rel_p, sizeof(rel_p)));
    ASSERT_EQ_INT(-1, storage_build_submission_path(udir, "", abs_p, sizeof(abs_p), rel_p, sizeof(rel_p)));
    ASSERT_EQ_INT(-1, storage_build_submission_path(udir, "EXP01\tQ01", abs_p, sizeof(abs_p), rel_p, sizeof(rel_p)));
    ASSERT_EQ_INT(-1, storage_build_submission_path(udir, "EXP01-Q01", small_buf, sizeof(small_buf), rel_p, sizeof(rel_p)));
    ASSERT_EQ_INT(-1, storage_build_submission_path(udir, "EXP01-Q01", abs_p, sizeof(abs_p), small_buf, sizeof(small_buf)));
    ASSERT_EQ_INT(-1, storage_build_binary_path(udir, "../bad", abs_p, sizeof(abs_p)));
    ASSERT_EQ_INT(-1, storage_build_binary_path(udir, "EXP01-Q01", small_buf, sizeof(small_buf)));

    memset(overlong, 'a', sizeof(overlong) - 1U);
    overlong[sizeof(overlong) - 1U] = '\0';
    ASSERT_EQ_INT(-1, storage_init_dirs(overlong, err, sizeof(err)));
    ASSERT_EQ_INT(-1, storage_init_dirs(NULL, err, sizeof(err)));
    return 0;
}

static int test_append_compile_err_and_infra_rejection(const char *tmp_root)
{
    char tsv_path[LABCHECK_PATH_MAX];
    char err[256];
    char warn[256];
    ProgressSummary sum;
    AttemptRecord r;
    FILE *fp;
    char line[512];
    int line_count = 0;

    ASSERT_EQ_INT(0, join_path(tsv_path, sizeof(tsv_path), tmp_root, "attempts_append.tsv"));

    /* Missing history loads empty with 0 return. */
    ASSERT_EQ_INT(0, storage_load_progress(tsv_path, NULL, &sum, warn, sizeof(warn)));
    ASSERT_EQ_INT(0, (int)sum.count);
    ASSERT_EQ_INT(0, sum.skipped_corrupt_lines);
    ASSERT_EQ_INT(1, storage_next_attempt_no(&sum, "EXP01-Q01"));
    ASSERT_TRUE(storage_find_progress(&sum, "EXP01-Q01") == NULL);

    /* Attempt 1: compile error persisted with 0 marks and consumes attempt #1. */
    r = make_record("EXP01-Q01", 1, (time_t)1700000000, ATTEMPT_COMPILE_ERROR,
                    0, 4, 10, 0.0, "submissions/EXP01-Q01.c");
    ASSERT_EQ_INT(0, storage_append_attempt(tsv_path, &r, err, sizeof(err)));

    /* Infrastructure error must be rejected and NOT persisted. */
    r = make_record("EXP01-Q01", 2, (time_t)1700000010, ATTEMPT_INFRA_ERROR,
                    0, 4, 10, 0.0, "submissions/EXP01-Q01.c");
    ASSERT_EQ_INT(-1, storage_append_attempt(tsv_path, &r, err, sizeof(err)));

    /* Unsafe paths rejected on append. */
    r = make_record("EXP01-Q01", 2, (time_t)1700000020, ATTEMPT_FAILED,
                    0, 4, 10, 0.0, "/abs/path.c");
    ASSERT_EQ_INT(-1, storage_append_attempt(tsv_path, &r, err, sizeof(err)));
    r = make_record("EXP01-Q01", 2, (time_t)1700000020, ATTEMPT_FAILED,
                    0, 4, 10, 0.0, "../escape.c");
    ASSERT_EQ_INT(-1, storage_append_attempt(tsv_path, &r, err, sizeof(err)));

    /* Attempt 2: partial appended without overwriting attempt 1. */
    r = make_record("EXP01-Q01", 2, (time_t)1700000030, ATTEMPT_PARTIAL,
                    2, 4, 10, 5.0, "submissions/EXP01-Q01.c");
    ASSERT_EQ_INT(0, storage_append_attempt(tsv_path, &r, err, sizeof(err)));

    /* Verify exact 9-column TSV lines preserved on disk. */
    fp = fopen(tsv_path, "r");
    ASSERT_TRUE(fp != NULL);
    while (fgets(line, sizeof(line), fp) != NULL) {
        if (line_count == 0) {
            ASSERT_TRUE(strstr(line, "2023-11-14T22:13:20Z\tEXP01-Q01\t1\tCOMPILE_ERROR\t0\t4\t0.00\t10\tsubmissions/EXP01-Q01.c") != NULL);
        } else if (line_count == 1) {
            ASSERT_TRUE(strstr(line, "2023-11-14T22:13:50Z\tEXP01-Q01\t2\tPARTIAL\t2\t4\t5.00\t10\tsubmissions/EXP01-Q01.c") != NULL);
        }
        line_count++;
    }
    fclose(fp);
    ASSERT_EQ_INT(2, line_count);

    ASSERT_EQ_INT(0, storage_load_progress(tsv_path, NULL, &sum, warn, sizeof(warn)));
    ASSERT_EQ_INT(1, (int)sum.count);
    ASSERT_EQ_INT(3, storage_next_attempt_no(&sum, "EXP01-Q01"));
    return 0;
}

static int test_aggregation_best_latest_ever_accepted_and_isolation(const char *tmp_root)
{
    char tsv_path[LABCHECK_PATH_MAX];
    char warn[256];
    ProgressSummary sum;
    const ChallengeProgress *cp1;
    const ChallengeProgress *cp2;

    ASSERT_EQ_INT(0, join_path(tsv_path, sizeof(tsv_path), tmp_root, "attempts_agg.tsv"));

    /* Write out-of-order attempt numbers and two separate challenges. */
    ASSERT_EQ_INT(0, write_text_file(tsv_path,
        "2026-01-01T10:00:00Z\tEXP01-Q01\t2\tACCEPTED\t4\t4\t20.00\t20\tsubmissions/EXP01-Q01.c\n"
        "2026-01-01T09:00:00Z\tEXP01-Q01\t1\tPARTIAL\t2\t4\t10.00\t20\tsubmissions/EXP01-Q01.c\n"
        "2026-01-01T11:00:00Z\tEXP01-Q01\t3\tFAILED\t0\t4\t0.00\t20\tsubmissions/EXP01-Q01.c\n"
        "2026-01-01T10:30:00Z\tEXP02-Q01\t1\tPARTIAL\t1\t2\t5.00\t10\tsubmissions/EXP02-Q01.c\n"));

    ASSERT_EQ_INT(0, storage_load_progress(tsv_path, NULL, &sum, warn, sizeof(warn)));
    ASSERT_EQ_INT(2, (int)sum.count);
    ASSERT_EQ_INT(0, sum.skipped_corrupt_lines);

    cp1 = storage_find_progress(&sum, "EXP01-Q01");
    ASSERT_TRUE(cp1 != NULL);
    ASSERT_EQ_INT(3, cp1->attempt_count);
    ASSERT_TRUE(cp1->ever_accepted);
    ASSERT_TRUE(fabs(cp1->best_marks - 20.0) < 1e-9);
    ASSERT_TRUE(cp1->has_latest);
    ASSERT_EQ_INT(ATTEMPT_FAILED, cp1->latest_status);
    ASSERT_TRUE(fabs(cp1->latest_marks - 0.0) < 1e-9);
    ASSERT_EQ_INT(0, cp1->latest_passed_tests);
    ASSERT_EQ_INT(4, cp1->latest_total_tests);

    cp2 = storage_find_progress(&sum, "EXP02-Q01");
    ASSERT_TRUE(cp2 != NULL);
    ASSERT_EQ_INT(1, cp2->attempt_count);
    ASSERT_TRUE(!cp2->ever_accepted);
    ASSERT_TRUE(fabs(cp2->best_marks - 5.0) < 1e-9);
    ASSERT_EQ_INT(ATTEMPT_PARTIAL, cp2->latest_status);

    ASSERT_TRUE(storage_find_progress(&sum, "EXP99-Q99") == NULL);
    ASSERT_EQ_INT(4, storage_next_attempt_no(&sum, "EXP01-Q01"));
    ASSERT_EQ_INT(2, storage_next_attempt_no(&sum, "EXP02-Q01"));
    ASSERT_EQ_INT(1, storage_next_attempt_no(&sum, "EXP99-Q99"));

    /* Zero-byte history file is valid and empty. */
    ASSERT_EQ_INT(0, write_text_file(tsv_path, ""));
    ASSERT_EQ_INT(0, storage_load_progress(tsv_path, NULL, &sum, warn, sizeof(warn)));
    ASSERT_EQ_INT(0, (int)sum.count);
    return 0;
}

static int test_corrupt_lines_and_overlong_line_skipped(const char *tmp_root)
{
    char tsv_path[LABCHECK_PATH_MAX];
    char warn[256];
    char long_line[LABCHECK_TSV_LINE_MAX + 128];
    FILE *fp;
    ProgressSummary sum;
    const ChallengeProgress *cp;

    ASSERT_EQ_INT(0, join_path(tsv_path, sizeof(tsv_path), tmp_root, "attempts_corrupt.tsv"));

    fp = fopen(tsv_path, "wb");
    ASSERT_TRUE(fp != NULL);
    /* 1. Valid row */
    fprintf(fp, "2026-01-01T00:00:00Z\tEXP03-Q01\t1\tPARTIAL\t1\t2\t5.00\t10\tsubmissions/EXP03-Q01.c\n");
    /* 2. Wrong column count */
    fprintf(fp, "2026-01-01T00:00:00Z\tEXP03-Q01\t2\tPARTIAL\n");
    /* 3. Invalid status / INFRA_ERROR */
    fprintf(fp, "2026-01-01T00:00:00Z\tEXP03-Q01\t2\tINFRA_ERROR\t0\t2\t0.00\t10\tsubmissions/EXP03-Q01.c\n");
    /* 4. Non-numeric attempt_no */
    fprintf(fp, "2026-01-01T00:00:00Z\tEXP03-Q01\tabc\tFAILED\t0\t2\t0.00\t10\tsubmissions/EXP03-Q01.c\n");
    /* 5. Negative passed_tests */
    fprintf(fp, "2026-01-01T00:00:00Z\tEXP03-Q01\t2\tFAILED\t-1\t2\t0.00\t10\tsubmissions/EXP03-Q01.c\n");
    /* 6. Impossible passed > total */
    fprintf(fp, "2026-01-01T00:00:00Z\tEXP03-Q01\t2\tACCEPTED\t3\t2\t10.00\t10\tsubmissions/EXP03-Q01.c\n");
    /* 7. Earned marks exceeding max_marks */
    fprintf(fp, "2026-01-01T00:00:00Z\tEXP03-Q01\t2\tACCEPTED\t2\t2\t12.00\t10\tsubmissions/EXP03-Q01.c\n");
    /* 8. Traversal / absolute source path */
    fprintf(fp, "2026-01-01T00:00:00Z\tEXP03-Q01\t2\tACCEPTED\t2\t2\t10.00\t10\t../bad.c\n");
    fprintf(fp, "2026-01-01T00:00:00Z\tEXP03-Q01\t2\tACCEPTED\t2\t2\t10.00\t10\t/abs/bad.c\n");
    /* 9. Bad timestamp */
    fprintf(fp, "2026-02-30T00:00:00Z\tEXP03-Q01\t2\tACCEPTED\t2\t2\t10.00\t10\tsubmissions/EXP03-Q01.c\n");
    /* 10. Overlong physical line (> LABCHECK_TSV_LINE_MAX) */
    memset(long_line, 'x', sizeof(long_line) - 2U);
    long_line[sizeof(long_line) - 2U] = '\n';
    long_line[sizeof(long_line) - 1U] = '\0';
    fwrite(long_line, 1, strlen(long_line), fp);
    /* 11. Valid row AFTER all malformed rows */
    fprintf(fp, "2026-01-01T01:00:00Z\tEXP03-Q01\t2\tACCEPTED\t2\t2\t10.00\t10\tsubmissions/EXP03-Q01.c\n");
    fclose(fp);

    ASSERT_EQ_INT(0, storage_load_progress(tsv_path, NULL, &sum, warn, sizeof(warn)));
    ASSERT_EQ_INT(10, sum.skipped_corrupt_lines);
    ASSERT_TRUE(warn[0] != '\0');
    ASSERT_EQ_INT(1, (int)sum.count);

    cp = storage_find_progress(&sum, "EXP03-Q01");
    ASSERT_TRUE(cp != NULL);
    ASSERT_EQ_INT(2, cp->attempt_count);
    ASSERT_TRUE(cp->ever_accepted);
    ASSERT_TRUE(fabs(cp->best_marks - 10.0) < 1e-9);
    ASSERT_EQ_INT(ATTEMPT_ACCEPTED, cp->latest_status);
    return 0;
}

static int test_symlinks_rejected_and_no_fd_leak(const char *tmp_root)
{
    char real_file[LABCHECK_PATH_MAX];
    char sym_tsv[LABCHECK_PATH_MAX];
    char real_dir[LABCHECK_DIR_MAX];
    char sym_udir[LABCHECK_DIR_MAX];
    char err[256];
    char warn[256];
    AttemptRecord r;
    ProgressSummary sum;
    int initial_fds;

    ASSERT_EQ_INT(0, join_path(real_file, sizeof(real_file), tmp_root, "real_attempts.tsv"));
    ASSERT_EQ_INT(0, write_text_file(real_file, ""));
    ASSERT_EQ_INT(0, join_path(sym_tsv, sizeof(sym_tsv), tmp_root, "sym_attempts.tsv"));
    ASSERT_EQ_INT(0, symlink(real_file, sym_tsv));

    r = make_record("EXP04-Q01", 1, (time_t)1700000000, ATTEMPT_ACCEPTED,
                    1, 1, 10, 10.0, "submissions/EXP04-Q01.c");
    ASSERT_EQ_INT(-1, storage_append_attempt(sym_tsv, &r, err, sizeof(err)));
    ASSERT_EQ_INT(-1, storage_load_progress(sym_tsv, NULL, &sum, warn, sizeof(warn)));

    ASSERT_EQ_INT(0, join_path(real_dir, sizeof(real_dir), tmp_root, "real_udir"));
    ASSERT_EQ_INT(0, mkdir(real_dir, 0700));
    ASSERT_EQ_INT(0, join_path(sym_udir, sizeof(sym_udir), tmp_root, "sym_udir"));
    ASSERT_EQ_INT(0, symlink(real_dir, sym_udir));
    ASSERT_EQ_INT(-1, storage_init_dirs(sym_udir, err, sizeof(err)));

    initial_fds = count_open_fds();
    for (int i = 1; i <= 15; i++) {
        r = make_record("EXP04-Q01", i, (time_t)(1700000000 + i), ATTEMPT_ACCEPTED,
                        1, 1, 10, 10.0, "submissions/EXP04-Q01.c");
        ASSERT_EQ_INT(0, storage_append_attempt(real_file, &r, err, sizeof(err)));
        ASSERT_EQ_INT(0, storage_load_progress(real_file, NULL, &sum, warn, sizeof(warn)));
    }
    ASSERT_EQ_INT(initial_fds, count_open_fds());
    ASSERT_EQ_INT(16, storage_next_attempt_no(&sum, "EXP04-Q01"));
    return 0;
}

int main(void)
{
    char tmp_template[] = "/tmp/labcheck_m3_storage_XXXXXX";
    char *tmp_root = mkdtemp(tmp_template);
    int failures = 0;

    if (tmp_root == NULL) {
        fprintf(stderr, "mkdtemp failed\n");
        return 1;
    }

    if (test_init_dirs_and_path_builders(tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: init_dirs_and_path_builders\n");
    }
    if (test_append_compile_err_and_infra_rejection(tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: append_compile_err_and_infra_rejection\n");
    }
    if (test_aggregation_best_latest_ever_accepted_and_isolation(tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: aggregation_best_latest_ever_accepted_and_isolation\n");
    }
    if (test_corrupt_lines_and_overlong_line_skipped(tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: corrupt_lines_and_overlong_line_skipped\n");
    }
    if (test_symlinks_rejected_and_no_fd_leak(tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: symlinks_rejected_and_no_fd_leak\n");
    }

    (void)remove_tree(tmp_root);
    printf("Summary: %d/5 tests passed.\n", 5 - failures);
    return (failures == 0) ? 0 : 1;
}
