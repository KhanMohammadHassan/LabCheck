#include "challenge.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_tests_run = 0;
static int g_tests_failed = 0;

#define ASSERT_TRUE(cond) do {                                            \
    if (!(cond)) {                                                        \
        fprintf(stderr, "FAIL %s:%d: expected true: %s\n",                \
                __FILE__, __LINE__, #cond);                               \
        return 1;                                                         \
    }                                                                     \
} while (0)

#define ASSERT_FALSE(cond) ASSERT_TRUE(!(cond))

#define ASSERT_EQ_INT(expected, actual) do {                              \
    int _e = (expected);                                                  \
    int _a = (actual);                                                    \
    if (_e != _a) {                                                       \
        fprintf(stderr, "FAIL %s:%d: expected %d, got %d\n",              \
                __FILE__, __LINE__, _e, _a);                              \
        return 1;                                                         \
    }                                                                     \
} while (0)

#define ASSERT_EQ_STR(expected, actual) do {                              \
    const char *_e = (expected);                                          \
    const char *_a = (actual);                                            \
    if (_e == NULL || _a == NULL || strcmp(_e, _a) != 0) {                \
        fprintf(stderr, "FAIL %s:%d: expected '%s', got '%s'\n",          \
                __FILE__, __LINE__, _e ? _e : "(null)", _a ? _a : "(null)"); \
        return 1;                                                         \
    }                                                                     \
} while (0)

typedef int (*TestFn)(void);

static void run_test(const char *name, TestFn fn)
{
    int rc;
    g_tests_run++;
    rc = fn();
    if (rc == 0) {
        printf("PASS: %s\n", name);
    } else {
        g_tests_failed++;
        printf("FAIL: %s\n", name);
    }
}

/* Bounded recursive cleanup without following symlinks. */
static int remove_tree_bounded(const char *path, int depth)
{
    struct stat st;
    DIR *d;
    struct dirent *ent;

    if (depth > LABCHECK_CLEANUP_MAX_DEPTH) {
        return -1;
    }
    if (lstat(path, &st) != 0) {
        return (errno == ENOENT) ? 0 : -1;
    }
    if (!S_ISDIR(st.st_mode) || S_ISLNK(st.st_mode)) {
        return unlink(path);
    }

    d = opendir(path);
    if (d == NULL) {
        return -1;
    }
    while ((ent = readdir(d)) != NULL) {
        char child[LABCHECK_PATH_MAX];
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
            continue;
        }
        if (snprintf(child, sizeof(child), "%s/%s", path, ent->d_name) >= (int)sizeof(child)) {
            closedir(d);
            return -1;
        }
        if (remove_tree_bounded(child, depth + 1) != 0) {
            closedir(d);
            return -1;
        }
    }
    closedir(d);
    return rmdir(path);
}

static int make_temp_root(char *out_dir, size_t out_size)
{
    static int seq = 0;

    for (int attempt = 0; attempt < 100; attempt++) {
        char candidate[LABCHECK_PATH_MAX];
        int written = snprintf(candidate, sizeof(candidate),
                               "/tmp/labcheck_m1_%ld_%d",
                               (long)getpid(), seq++);
        if (written < 0 || (size_t)written >= sizeof(candidate) ||
            (size_t)written >= out_size) {
            return -1;
        }
        if (mkdir(candidate, 0700) == 0) {
            memcpy(out_dir, candidate, (size_t)written + 1);
            return 0;
        }
        if (errno != EEXIST) {
            return -1;
        }
    }
    return -1;
}

static int mkdir_p_one(const char *path)
{
    if (mkdir(path, 0755) != 0 && errno != EEXIST) {
        return -1;
    }
    return 0;
}

static int write_text_file(const char *path, const char *content)
{
    FILE *fp = fopen(path, "wb");
    size_t len;

    if (fp == NULL) {
        return -1;
    }
    len = (content != NULL) ? strlen(content) : 0;
    if (len > 0 && fwrite(content, 1, len, fp) != len) {
        fclose(fp);
        return -1;
    }
    if (fclose(fp) != 0) {
        return -1;
    }
    return 0;
}

static int join_path(char *dst, size_t dst_size, const char *base, const char *leaf)
{
    size_t blen;
    size_t llen;
    size_t need;

    if (dst == NULL || dst_size == 0 || base == NULL || leaf == NULL) {
        return -1;
    }
    blen = strlen(base);
    llen = strlen(leaf);
    if (blen > 0 && base[blen - 1] == '/') {
        blen--;
    }
    need = blen + 1 + llen + 1;
    if (need > dst_size) {
        return -1;
    }
    memcpy(dst, base, blen);
    dst[blen] = '/';
    memcpy(dst + blen + 1, leaf, llen + 1);
    return 0;
}

static int create_bundle_skeleton(const char *root,
                                  int exp_num,
                                  int q_num,
                                  const char *meta_cfg,
                                  int sample_count,
                                  int test_count,
                                  bool with_files_dir,
                                  char *out_bundle_dir,
                                  size_t out_bundle_size,
                                  char *out_rel_dir,
                                  size_t out_rel_size)
{
    char exp_leaf[64];
    char q_leaf[64];
    char leaf[64];
    char exp_dir[LABCHECK_PATH_MAX];
    char q_dir[LABCHECK_PATH_MAX];
    char sub[LABCHECK_PATH_MAX];

    if (snprintf(exp_leaf, sizeof(exp_leaf), "experiment_%02d", exp_num) >= (int)sizeof(exp_leaf) ||
        snprintf(q_leaf, sizeof(q_leaf), "Q%02d", q_num) >= (int)sizeof(q_leaf) ||
        join_path(exp_dir, sizeof(exp_dir), root, exp_leaf) != 0 ||
        join_path(q_dir, sizeof(q_dir), exp_dir, q_leaf) != 0) {
        return -1;
    }
    if (mkdir_p_one(exp_dir) != 0 || mkdir_p_one(q_dir) != 0) {
        return -1;
    }
    if (out_bundle_dir != NULL && out_bundle_size > 0) {
        size_t qlen = strlen(q_dir);
        if (qlen >= out_bundle_size) {
            return -1;
        }
        memcpy(out_bundle_dir, q_dir, qlen + 1);
    }
    if (out_rel_dir != NULL && out_rel_size > 0) {
        if (join_path(out_rel_dir, out_rel_size, exp_leaf, q_leaf) != 0) {
            return -1;
        }
    }

    if (join_path(sub, sizeof(sub), q_dir, "meta.cfg") != 0 ||
        write_text_file(sub, meta_cfg) != 0) {
        return -1;
    }
    if (join_path(sub, sizeof(sub), q_dir, "problem.txt") != 0 ||
        write_text_file(sub, "Sample problem statement.\n") != 0) {
        return -1;
    }
    if (join_path(sub, sizeof(sub), q_dir, "source_note.txt") != 0 ||
        write_text_file(sub, "Sample provenance note.\n") != 0) {
        return -1;
    }
    if (join_path(sub, sizeof(sub), q_dir, "reference.c") != 0 ||
        write_text_file(sub, "#include <stdio.h>\nint main(void){return 0;}\n") != 0) {
        return -1;
    }

    if (sample_count > 0) {
        char samples_dir[LABCHECK_PATH_MAX];
        if (join_path(samples_dir, sizeof(samples_dir), q_dir, "samples") != 0 ||
            mkdir_p_one(samples_dir) != 0) {
            return -1;
        }
        for (int i = 1; i <= sample_count; i++) {
            if (snprintf(leaf, sizeof(leaf), "%02d.in", i) >= (int)sizeof(leaf) ||
                join_path(sub, sizeof(sub), samples_dir, leaf) != 0 ||
                write_text_file(sub, "") != 0) {
                return -1;
            }
            if (snprintf(leaf, sizeof(leaf), "%02d.out", i) >= (int)sizeof(leaf) ||
                join_path(sub, sizeof(sub), samples_dir, leaf) != 0 ||
                write_text_file(sub, "ok\n") != 0) {
                return -1;
            }
        }
    }

    {
        char tests_dir[LABCHECK_PATH_MAX];
        if (join_path(tests_dir, sizeof(tests_dir), q_dir, "tests") != 0 ||
            mkdir_p_one(tests_dir) != 0) {
            return -1;
        }
        for (int i = 1; i <= test_count; i++) {
            if (snprintf(leaf, sizeof(leaf), "%02d.in", i) >= (int)sizeof(leaf) ||
                join_path(sub, sizeof(sub), tests_dir, leaf) != 0 ||
                write_text_file(sub, "") != 0) {
                return -1;
            }
            if (snprintf(leaf, sizeof(leaf), "%02d.out", i) >= (int)sizeof(leaf) ||
                join_path(sub, sizeof(sub), tests_dir, leaf) != 0 ||
                write_text_file(sub, "ok\n") != 0) {
                return -1;
            }
            if (with_files_dir) {
                char files_dir[LABCHECK_PATH_MAX];
                if (snprintf(leaf, sizeof(leaf), "%02d.files", i) >= (int)sizeof(leaf) ||
                    join_path(files_dir, sizeof(files_dir), tests_dir, leaf) != 0 ||
                    mkdir_p_one(files_dir) != 0) {
                    return -1;
                }
                if (join_path(sub, sizeof(sub), files_dir, "encrypted.txt") != 0 ||
                    write_text_file(sub, "ABC") != 0) {
                    return -1;
                }
            }
        }
    }
    return 0;
}

static int test_safe_rel_path(void)
{
    char too_long[LABCHECK_REL_PATH_MAX + 8];

    ASSERT_TRUE(challenge_is_safe_rel_path("reference.c"));
    ASSERT_TRUE(challenge_is_safe_rel_path("encrypted.txt"));
    ASSERT_TRUE(challenge_is_safe_rel_path("sub/dir/out.txt"));

    ASSERT_FALSE(challenge_is_safe_rel_path(NULL));
    ASSERT_FALSE(challenge_is_safe_rel_path(""));
    ASSERT_FALSE(challenge_is_safe_rel_path("/etc/passwd"));
    ASSERT_FALSE(challenge_is_safe_rel_path("../secret.txt"));
    ASSERT_FALSE(challenge_is_safe_rel_path("a/../b"));
    ASSERT_FALSE(challenge_is_safe_rel_path("a//b"));
    ASSERT_FALSE(challenge_is_safe_rel_path("./reference.c"));
    ASSERT_FALSE(challenge_is_safe_rel_path("sub/"));

    memset(too_long, 'a', sizeof(too_long) - 1);
    too_long[sizeof(too_long) - 1] = '\0';
    ASSERT_FALSE(challenge_is_safe_rel_path(too_long));
    return 0;
}

static int test_repo_fixture_bundle_from_cwd(void)
{
    ChallengeList list;
    char err[256] = {0};

    ASSERT_EQ_INT(0, challenge_load_all("tests/fixtures/bundles", &list, err, sizeof(err)));
    ASSERT_EQ_INT(1, (int)list.count);
    ASSERT_EQ_STR("EXP01-Q01", list.items[0].id);
    ASSERT_EQ_INT(1, list.items[0].experiment);
    ASSERT_EQ_STR("1.1", list.items[0].question);
    ASSERT_EQ_STR("Fixture Sample = Demo", list.items[0].title);
    ASSERT_EQ_INT(10, list.items[0].marks);
    ASSERT_EQ_INT(COMP_NORM_WS, list.items[0].comparator);
    ASSERT_EQ_INT(1, list.items[0].sample_count);
    ASSERT_EQ_INT(1, list.items[0].test_count);
    ASSERT_TRUE(list.items[0].samples[0].input_text != NULL);
    ASSERT_EQ_STR("", list.items[0].samples[0].input_text);
    ASSERT_EQ_STR("ok\n", list.items[0].samples[0].expected_text);
    challenge_list_free(&list);
    ASSERT_TRUE(list.items == NULL);
    ASSERT_EQ_INT(0, (int)list.count);
    return 0;
}

static int test_valid_float_tol_and_zero_samples(void)
{
    char root[LABCHECK_PATH_MAX];
    char bdir[LABCHECK_PATH_MAX];
    char rdir[LABCHECK_REL_PATH_MAX];
    char err[256] = {0};
    Challenge ch;
    const char *meta =
        "# comment line\r\n"
        "\r\n"
        "  id = EXP02-Q02  \r\n"
        "experiment = 2\r\n"
        "question = 2.2\r\n"
        "title = Formula i = 2 + y\r\n"
        "marks = 10\r\n"
        "comparator = float_tol\r\n"
        "float_tolerance = 0.01\r\n"
        "test_count = 2\r\n"
        "sample_count = 0\r\n"
        "timeout_ms = 1000\r\n"
        "memory_limit_mb = 256\r\n"
        "output_limit_bytes = 65536\r\n"
        "max_open_fds = 64\r\n"
        "reference_solution = reference.c\r\n"
        "input_mode = stdin\r\n"
        "output_mode = stdout\r\n"
        "file_check_count = 0\r\n"
        "source_status = professor_supplied"; /* no trailing newline */

    ASSERT_EQ_INT(0, make_temp_root(root, sizeof(root)));
    ASSERT_EQ_INT(0, create_bundle_skeleton(root, 2, 2, meta, 0, 2, false,
                                            bdir, sizeof(bdir), rdir, sizeof(rdir)));
    ASSERT_EQ_INT(0, challenge_load_bundle(bdir, rdir, &ch, err, sizeof(err)));
    ASSERT_EQ_STR("EXP02-Q02", ch.id);
    ASSERT_EQ_STR("2.2", ch.question);
    ASSERT_EQ_STR("Formula i = 2 + y", ch.title);
    ASSERT_EQ_INT(COMP_FLOAT_TOL, ch.comparator);
    ASSERT_TRUE(ch.float_tolerance > 0.009 && ch.float_tolerance < 0.011);
    ASSERT_EQ_INT(0, ch.sample_count);
    ASSERT_EQ_INT(2, ch.test_count);
    ASSERT_EQ_INT(SOURCE_PROFESSOR_SUPPLIED, ch.source_status);
    challenge_free(&ch);
    challenge_free(&ch); /* double-free safety */
    challenge_free(NULL);
    ASSERT_EQ_INT(0, remove_tree_bounded(root, 0));
    return 0;
}

static int test_valid_stdout_files_and_unknown_key(void)
{
    char root[LABCHECK_PATH_MAX];
    char bdir[LABCHECK_PATH_MAX];
    char rdir[LABCHECK_REL_PATH_MAX];
    char err[256] = {0};
    Challenge ch;
    const char *meta =
        "id=EXP12-Q01\n"
        "experiment=12\n"
        "question=12\n"
        "title=File Shift\n"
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
        "output_mode=stdout_files\n"
        "file_check_count=1\n"
        "file_check_01=encrypted.txt\n"
        "source_status=repaired\n"
        "future_optional_note=non_fatal_warning\n";

    ASSERT_EQ_INT(0, make_temp_root(root, sizeof(root)));
    ASSERT_EQ_INT(0, create_bundle_skeleton(root, 12, 1, meta, 1, 1, true,
                                            bdir, sizeof(bdir), rdir, sizeof(rdir)));
    ASSERT_EQ_INT(0, challenge_load_bundle(bdir, rdir, &ch, err, sizeof(err)));
    ASSERT_EQ_INT(OUTPUT_MODE_STDOUT_FILES, ch.output_mode);
    ASSERT_EQ_INT(1, ch.file_check_count);
    ASSERT_EQ_STR("encrypted.txt", ch.file_checks[0]);
    ASSERT_EQ_INT(SOURCE_REPAIRED, ch.source_status);
    challenge_free(&ch);
    ASSERT_EQ_INT(0, remove_tree_bounded(root, 0));
    return 0;
}

static int expect_bundle_rejected(const char *meta, bool with_files_dir, int exp_num, int q_num)
{
    char root[LABCHECK_PATH_MAX];
    char bdir[LABCHECK_PATH_MAX];
    char rdir[LABCHECK_REL_PATH_MAX];
    char err[256] = {0};
    Challenge ch;
    int rc;

    if (make_temp_root(root, sizeof(root)) != 0) {
        return 1;
    }
    if (create_bundle_skeleton(root, exp_num, q_num, meta, 1, 1, with_files_dir,
                               bdir, sizeof(bdir), rdir, sizeof(rdir)) != 0) {
        (void)remove_tree_bounded(root, 0);
        return 1;
    }
    rc = challenge_load_bundle(bdir, rdir, &ch, err, sizeof(err));
    if (rc == 0) {
        challenge_free(&ch);
        (void)remove_tree_bounded(root, 0);
        return 1;
    }
    (void)remove_tree_bounded(root, 0);
    return 0;
}

static int test_metadata_rejections(void)
{
    /* Missing required key (marks omitted). */
    ASSERT_EQ_INT(0, expect_bundle_rejected(
        "id=EXP01-Q01\nexperiment=1\nquestion=1.1\ntitle=T\n"
        "comparator=exact\ntest_count=1\nsample_count=1\n"
        "timeout_ms=1000\nmemory_limit_mb=256\noutput_limit_bytes=65536\nmax_open_fds=64\n"
        "reference_solution=reference.c\ninput_mode=stdin\noutput_mode=stdout\n"
        "file_check_count=0\nsource_status=generated\n", false, 1, 1));

    /* Duplicate required key. */
    ASSERT_EQ_INT(0, expect_bundle_rejected(
        "id=EXP01-Q01\nexperiment=1\nquestion=1.1\ntitle=T\nmarks=10\nmarks=10\n"
        "comparator=exact\ntest_count=1\nsample_count=1\n"
        "timeout_ms=1000\nmemory_limit_mb=256\noutput_limit_bytes=65536\nmax_open_fds=64\n"
        "reference_solution=reference.c\ninput_mode=stdin\noutput_mode=stdout\n"
        "file_check_count=0\nsource_status=generated\n", false, 1, 1));

    /* Duplicate unknown key. */
    ASSERT_EQ_INT(0, expect_bundle_rejected(
        "id=EXP01-Q01\nexperiment=1\nquestion=1.1\ntitle=T\nmarks=10\n"
        "comparator=exact\ntest_count=1\nsample_count=1\n"
        "timeout_ms=1000\nmemory_limit_mb=256\noutput_limit_bytes=65536\nmax_open_fds=64\n"
        "reference_solution=reference.c\ninput_mode=stdin\noutput_mode=stdout\n"
        "file_check_count=0\nsource_status=generated\nextra=1\nextra=2\n", false, 1, 1));

    /* Empty required value. */
    ASSERT_EQ_INT(0, expect_bundle_rejected(
        "id=EXP01-Q01\nexperiment=1\nquestion=1.1\ntitle=   \nmarks=10\n"
        "comparator=exact\ntest_count=1\nsample_count=1\n"
        "timeout_ms=1000\nmemory_limit_mb=256\noutput_limit_bytes=65536\nmax_open_fds=64\n"
        "reference_solution=reference.c\ninput_mode=stdin\noutput_mode=stdout\n"
        "file_check_count=0\nsource_status=generated\n", false, 1, 1));

    /* Malformed line without '='. */
    ASSERT_EQ_INT(0, expect_bundle_rejected(
        "id=EXP01-Q01\nnot_a_key_value_line\nexperiment=1\n", false, 1, 1));

    /* Empty key. */
    ASSERT_EQ_INT(0, expect_bundle_rejected(
        "=EXP01-Q01\nexperiment=1\n", false, 1, 1));

    /* Invalid enums & ranges & numeric conversions. */
    ASSERT_EQ_INT(0, expect_bundle_rejected(
        "id=EXP01-Q01\nexperiment=13\nquestion=1.1\ntitle=T\nmarks=10\n"
        "comparator=exact\ntest_count=1\nsample_count=1\n"
        "timeout_ms=1000\nmemory_limit_mb=256\noutput_limit_bytes=65536\nmax_open_fds=64\n"
        "reference_solution=reference.c\ninput_mode=stdin\noutput_mode=stdout\n"
        "file_check_count=0\nsource_status=generated\n", false, 1, 1));

    ASSERT_EQ_INT(0, expect_bundle_rejected(
        "id=EXP01-Q01\nexperiment=1\nquestion=1.1\ntitle=T\nmarks=10abc\n"
        "comparator=exact\ntest_count=1\nsample_count=1\n"
        "timeout_ms=1000\nmemory_limit_mb=256\noutput_limit_bytes=65536\nmax_open_fds=64\n"
        "reference_solution=reference.c\ninput_mode=stdin\noutput_mode=stdout\n"
        "file_check_count=0\nsource_status=generated\n", false, 1, 1));

    ASSERT_EQ_INT(0, expect_bundle_rejected(
        "id=EXP01-Q01\nexperiment=1\nquestion=1.1\ntitle=T\nmarks=99999999999999999999\n"
        "comparator=exact\ntest_count=1\nsample_count=1\n"
        "timeout_ms=1000\nmemory_limit_mb=256\noutput_limit_bytes=65536\nmax_open_fds=64\n"
        "reference_solution=reference.c\ninput_mode=stdin\noutput_mode=stdout\n"
        "file_check_count=0\nsource_status=generated\n", false, 1, 1));

    ASSERT_EQ_INT(0, expect_bundle_rejected(
        "id=EXP01-Q01\nexperiment=1\nquestion=1.1\ntitle=T\nmarks=10\n"
        "comparator=exact\ntest_count=0\nsample_count=1\n"
        "timeout_ms=1000\nmemory_limit_mb=256\noutput_limit_bytes=65536\nmax_open_fds=64\n"
        "reference_solution=reference.c\ninput_mode=stdin\noutput_mode=stdout\n"
        "file_check_count=0\nsource_status=generated\n", false, 1, 1));

    ASSERT_EQ_INT(0, expect_bundle_rejected(
        "id=EXP01-Q01\nexperiment=1\nquestion=1.1\ntitle=T\nmarks=10\n"
        "comparator=exact\ntest_count=1\nsample_count=1\n"
        "timeout_ms=-5\nmemory_limit_mb=256\noutput_limit_bytes=65536\nmax_open_fds=64\n"
        "reference_solution=reference.c\ninput_mode=stdin\noutput_mode=stdout\n"
        "file_check_count=0\nsource_status=generated\n", false, 1, 1));

    /* float_tol missing, 0, negative, NaN, hex, trailing junk. */
    ASSERT_EQ_INT(0, expect_bundle_rejected(
        "id=EXP01-Q01\nexperiment=1\nquestion=1.1\ntitle=T\nmarks=10\n"
        "comparator=float_tol\ntest_count=1\nsample_count=1\n"
        "timeout_ms=1000\nmemory_limit_mb=256\noutput_limit_bytes=65536\nmax_open_fds=64\n"
        "reference_solution=reference.c\ninput_mode=stdin\noutput_mode=stdout\n"
        "file_check_count=0\nsource_status=generated\n", false, 1, 1));

    ASSERT_EQ_INT(0, expect_bundle_rejected(
        "id=EXP01-Q01\nexperiment=1\nquestion=1.1\ntitle=T\nmarks=10\n"
        "comparator=float_tol\nfloat_tolerance=0.0\ntest_count=1\nsample_count=1\n"
        "timeout_ms=1000\nmemory_limit_mb=256\noutput_limit_bytes=65536\nmax_open_fds=64\n"
        "reference_solution=reference.c\ninput_mode=stdin\noutput_mode=stdout\n"
        "file_check_count=0\nsource_status=generated\n", false, 1, 1));

    ASSERT_EQ_INT(0, expect_bundle_rejected(
        "id=EXP01-Q01\nexperiment=1\nquestion=1.1\ntitle=T\nmarks=10\n"
        "comparator=float_tol\nfloat_tolerance=NaN\ntest_count=1\nsample_count=1\n"
        "timeout_ms=1000\nmemory_limit_mb=256\noutput_limit_bytes=65536\nmax_open_fds=64\n"
        "reference_solution=reference.c\ninput_mode=stdin\noutput_mode=stdout\n"
        "file_check_count=0\nsource_status=generated\n", false, 1, 1));

    ASSERT_EQ_INT(0, expect_bundle_rejected(
        "id=EXP01-Q01\nexperiment=1\nquestion=1.1\ntitle=T\nmarks=10\n"
        "comparator=float_tol\nfloat_tolerance=0x1.0p-4\ntest_count=1\nsample_count=1\n"
        "timeout_ms=1000\nmemory_limit_mb=256\noutput_limit_bytes=65536\nmax_open_fds=64\n"
        "reference_solution=reference.c\ninput_mode=stdin\noutput_mode=stdout\n"
        "file_check_count=0\nsource_status=generated\n", false, 1, 1));

    ASSERT_EQ_INT(0, expect_bundle_rejected(
        "id=EXP01-Q01\nexperiment=1\nquestion=1.1\ntitle=T\nmarks=10\n"
        "comparator=float_tol\nfloat_tolerance=0.01x\ntest_count=1\nsample_count=1\n"
        "timeout_ms=1000\nmemory_limit_mb=256\noutput_limit_bytes=65536\nmax_open_fds=64\n"
        "reference_solution=reference.c\ninput_mode=stdin\noutput_mode=stdout\n"
        "file_check_count=0\nsource_status=generated\n", false, 1, 1));

    /* Non-float comparator must reject malformed float_tolerance if present. */
    ASSERT_EQ_INT(0, expect_bundle_rejected(
        "id=EXP01-Q01\nexperiment=1\nquestion=1.1\ntitle=T\nmarks=10\n"
        "comparator=exact\nfloat_tolerance=not_a_number\ntest_count=1\nsample_count=1\n"
        "timeout_ms=1000\nmemory_limit_mb=256\noutput_limit_bytes=65536\nmax_open_fds=64\n"
        "reference_solution=reference.c\ninput_mode=stdin\noutput_mode=stdout\n"
        "file_check_count=0\nsource_status=generated\n", false, 1, 1));

    /* stdout vs stdout_files mismatches & gaps. */
    ASSERT_EQ_INT(0, expect_bundle_rejected(
        "id=EXP01-Q01\nexperiment=1\nquestion=1.1\ntitle=T\nmarks=10\n"
        "comparator=exact\ntest_count=1\nsample_count=1\n"
        "timeout_ms=1000\nmemory_limit_mb=256\noutput_limit_bytes=65536\nmax_open_fds=64\n"
        "reference_solution=reference.c\ninput_mode=stdin\noutput_mode=stdout\n"
        "file_check_count=1\nfile_check_01=encrypted.txt\nsource_status=generated\n",
        true, 1, 1));

    ASSERT_EQ_INT(0, expect_bundle_rejected(
        "id=EXP01-Q01\nexperiment=1\nquestion=1.1\ntitle=T\nmarks=10\n"
        "comparator=exact\ntest_count=1\nsample_count=1\n"
        "timeout_ms=1000\nmemory_limit_mb=256\noutput_limit_bytes=65536\nmax_open_fds=64\n"
        "reference_solution=reference.c\ninput_mode=stdin\noutput_mode=stdout_files\n"
        "file_check_count=0\nsource_status=generated\n", true, 1, 1));

    ASSERT_EQ_INT(0, expect_bundle_rejected(
        "id=EXP01-Q01\nexperiment=1\nquestion=1.1\ntitle=T\nmarks=10\n"
        "comparator=exact\ntest_count=1\nsample_count=1\n"
        "timeout_ms=1000\nmemory_limit_mb=256\noutput_limit_bytes=65536\nmax_open_fds=64\n"
        "reference_solution=reference.c\ninput_mode=stdin\noutput_mode=stdout_files\n"
        "file_check_count=2\nfile_check_01=encrypted.txt\nfile_check_03=extra.txt\n"
        "source_status=generated\n", true, 1, 1));

    /* ID mismatch with directory ordinal. */
    ASSERT_EQ_INT(0, expect_bundle_rejected(
        "id=EXP01-Q02\nexperiment=1\nquestion=1.1\ntitle=T\nmarks=10\n"
        "comparator=exact\ntest_count=1\nsample_count=1\n"
        "timeout_ms=1000\nmemory_limit_mb=256\noutput_limit_bytes=65536\nmax_open_fds=64\n"
        "reference_solution=reference.c\ninput_mode=stdin\noutput_mode=stdout\n"
        "file_check_count=0\nsource_status=generated\n", false, 1, 1));

    return 0;
}

static int test_overlong_meta_line_rejected(void)
{
    char root[LABCHECK_PATH_MAX];
    char bdir[LABCHECK_PATH_MAX];
    char rdir[LABCHECK_REL_PATH_MAX];
    char err[256] = {0};
    char long_meta[LABCHECK_CFG_LINE_MAX + 512];
    char big_val[LABCHECK_CFG_LINE_MAX + 32];
    Challenge ch;

    memset(big_val, 'x', sizeof(big_val) - 1);
    big_val[sizeof(big_val) - 1] = '\0';
    snprintf(long_meta, sizeof(long_meta),
             "id=EXP01-Q01\nexperiment=1\nquestion=1.1\ntitle=%s\n", big_val);

    ASSERT_EQ_INT(0, make_temp_root(root, sizeof(root)));
    ASSERT_EQ_INT(0, create_bundle_skeleton(root, 1, 1, long_meta, 1, 1, false,
                                            bdir, sizeof(bdir), rdir, sizeof(rdir)));
    ASSERT_EQ_INT(-1, challenge_load_bundle(bdir, rdir, &ch, err, sizeof(err)));
    ASSERT_EQ_INT(0, remove_tree_bounded(root, 0));
    return 0;
}

static int test_symlinks_and_missing_or_wrong_type_files(void)
{
    char root[LABCHECK_PATH_MAX];
    char bdir[LABCHECK_PATH_MAX];
    char rdir[LABCHECK_REL_PATH_MAX];
    char path[LABCHECK_PATH_MAX];
    char target[LABCHECK_PATH_MAX];
    char err[256] = {0};
    Challenge ch;
    const char *meta_stdout =
        "id=EXP01-Q01\nexperiment=1\nquestion=1.1\ntitle=T\nmarks=10\n"
        "comparator=exact\ntest_count=1\nsample_count=1\n"
        "timeout_ms=1000\nmemory_limit_mb=256\noutput_limit_bytes=65536\nmax_open_fds=64\n"
        "reference_solution=reference.c\ninput_mode=stdin\noutput_mode=stdout\n"
        "file_check_count=0\nsource_status=generated\n";
    const char *meta_files =
        "id=EXP12-Q01\nexperiment=12\nquestion=12\ntitle=T\nmarks=10\n"
        "comparator=exact\ntest_count=1\nsample_count=1\n"
        "timeout_ms=1000\nmemory_limit_mb=256\noutput_limit_bytes=65536\nmax_open_fds=64\n"
        "reference_solution=reference.c\ninput_mode=stdin\noutput_mode=stdout_files\n"
        "file_check_count=1\nfile_check_01=encrypted.txt\nsource_status=generated\n";

    /* Symlink as reference_solution rejected. */
    ASSERT_EQ_INT(0, make_temp_root(root, sizeof(root)));
    ASSERT_EQ_INT(0, create_bundle_skeleton(root, 1, 1, meta_stdout, 1, 1, false,
                                            bdir, sizeof(bdir), rdir, sizeof(rdir)));
    ASSERT_EQ_INT(0, join_path(path, sizeof(path), bdir, "reference.c"));
    ASSERT_EQ_INT(0, join_path(target, sizeof(target), bdir, "problem.txt"));
    ASSERT_EQ_INT(0, unlink(path));
    ASSERT_EQ_INT(0, symlink(target, path));
    ASSERT_EQ_INT(-1, challenge_load_bundle(bdir, rdir, &ch, err, sizeof(err)));
    ASSERT_EQ_INT(0, remove_tree_bounded(root, 0));

    /* Symlink as declared expected output file rejected. */
    ASSERT_EQ_INT(0, make_temp_root(root, sizeof(root)));
    ASSERT_EQ_INT(0, create_bundle_skeleton(root, 12, 1, meta_files, 1, 1, true,
                                            bdir, sizeof(bdir), rdir, sizeof(rdir)));
    ASSERT_EQ_INT(0, join_path(path, sizeof(path), bdir, "tests/01.files/encrypted.txt"));
    ASSERT_EQ_INT(0, join_path(target, sizeof(target), bdir, "problem.txt"));
    ASSERT_EQ_INT(0, unlink(path));
    ASSERT_EQ_INT(0, symlink(target, path));
    ASSERT_EQ_INT(-1, challenge_load_bundle(bdir, rdir, &ch, err, sizeof(err)));
    ASSERT_EQ_INT(0, remove_tree_bounded(root, 0));

    /* Missing tests/01.files/<declared-file> rejected. */
    ASSERT_EQ_INT(0, make_temp_root(root, sizeof(root)));
    ASSERT_EQ_INT(0, create_bundle_skeleton(root, 12, 1, meta_files, 1, 1, true,
                                            bdir, sizeof(bdir), rdir, sizeof(rdir)));
    ASSERT_EQ_INT(0, join_path(path, sizeof(path), bdir, "tests/01.files/encrypted.txt"));
    ASSERT_EQ_INT(0, unlink(path));
    ASSERT_EQ_INT(-1, challenge_load_bundle(bdir, rdir, &ch, err, sizeof(err)));
    ASSERT_EQ_INT(0, remove_tree_bounded(root, 0));

    /* Missing problem.txt rejected. */
    ASSERT_EQ_INT(0, make_temp_root(root, sizeof(root)));
    ASSERT_EQ_INT(0, create_bundle_skeleton(root, 1, 1, meta_stdout, 1, 1, false,
                                            bdir, sizeof(bdir), rdir, sizeof(rdir)));
    ASSERT_EQ_INT(0, join_path(path, sizeof(path), bdir, "problem.txt"));
    ASSERT_EQ_INT(0, unlink(path));
    ASSERT_EQ_INT(-1, challenge_load_bundle(bdir, rdir, &ch, err, sizeof(err)));
    ASSERT_EQ_INT(0, remove_tree_bounded(root, 0));

    /* Directory where regular file expected rejected. */
    ASSERT_EQ_INT(0, make_temp_root(root, sizeof(root)));
    ASSERT_EQ_INT(0, create_bundle_skeleton(root, 1, 1, meta_stdout, 1, 1, false,
                                            bdir, sizeof(bdir), rdir, sizeof(rdir)));
    ASSERT_EQ_INT(0, join_path(path, sizeof(path), bdir, "source_note.txt"));
    ASSERT_EQ_INT(0, unlink(path));
    ASSERT_EQ_INT(0, mkdir_p_one(path));
    ASSERT_EQ_INT(-1, challenge_load_bundle(bdir, rdir, &ch, err, sizeof(err)));
    ASSERT_EQ_INT(0, remove_tree_bounded(root, 0));

    /* Regular file where directory expected rejected. */
    ASSERT_EQ_INT(0, make_temp_root(root, sizeof(root)));
    ASSERT_EQ_INT(0, create_bundle_skeleton(root, 1, 1, meta_stdout, 1, 1, false,
                                            bdir, sizeof(bdir), rdir, sizeof(rdir)));
    ASSERT_EQ_INT(0, join_path(path, sizeof(path), bdir, "tests"));
    ASSERT_EQ_INT(0, remove_tree_bounded(path, 0));
    ASSERT_EQ_INT(0, write_text_file(path, "not a dir\n"));
    ASSERT_EQ_INT(-1, challenge_load_bundle(bdir, rdir, &ch, err, sizeof(err)));
    ASSERT_EQ_INT(0, remove_tree_bounded(root, 0));

    /* Valid nested relative path accepted, and symlink intermediate component rejected. */
    {
        const char *meta_nested =
            "id=EXP05-Q01\nexperiment=5\nquestion=5.1\ntitle=Nested\nmarks=10\n"
            "comparator=exact\ntest_count=1\nsample_count=0\n"
            "timeout_ms=1000\nmemory_limit_mb=256\noutput_limit_bytes=65536\nmax_open_fds=64\n"
            "reference_solution=reference.c\ninput_mode=stdin\noutput_mode=stdout_files\n"
            "file_check_count=1\nfile_check_01=sub/nested.txt\nsource_status=generated\n";
        char sub_dir[LABCHECK_PATH_MAX];
        char real_dir[LABCHECK_PATH_MAX];

        ASSERT_EQ_INT(0, make_temp_root(root, sizeof(root)));
        ASSERT_EQ_INT(0, create_bundle_skeleton(root, 5, 1, meta_nested, 0, 1, false,
                                                bdir, sizeof(bdir), rdir, sizeof(rdir)));
        ASSERT_EQ_INT(0, join_path(sub_dir, sizeof(sub_dir), bdir, "tests/01.files"));
        ASSERT_EQ_INT(0, mkdir_p_one(sub_dir));
        ASSERT_EQ_INT(0, join_path(sub_dir, sizeof(sub_dir), bdir, "tests/01.files/sub"));
        ASSERT_EQ_INT(0, mkdir_p_one(sub_dir));
        ASSERT_EQ_INT(0, join_path(path, sizeof(path), bdir, "tests/01.files/sub/nested.txt"));
        ASSERT_EQ_INT(0, write_text_file(path, "ok"));
        ASSERT_EQ_INT(0, challenge_load_bundle(bdir, rdir, &ch, err, sizeof(err)));
        challenge_free(&ch);

        /* Replace intermediate dir sub with a symlink and verify rejection. */
        ASSERT_EQ_INT(0, remove_tree_bounded(sub_dir, 0));
        ASSERT_EQ_INT(0, join_path(real_dir, sizeof(real_dir), bdir, "real_sub"));
        ASSERT_EQ_INT(0, mkdir_p_one(real_dir));
        ASSERT_EQ_INT(0, join_path(path, sizeof(path), real_dir, "nested.txt"));
        ASSERT_EQ_INT(0, write_text_file(path, "ok"));
        ASSERT_EQ_INT(0, symlink(real_dir, sub_dir));
        ASSERT_EQ_INT(-1, challenge_load_bundle(bdir, rdir, &ch, err, sizeof(err)));
        ASSERT_EQ_INT(0, remove_tree_bounded(root, 0));
    }

    return 0;
}

static int test_discovery_numeric_order_and_partial_cleanup(void)
{
    char root[LABCHECK_PATH_MAX];
    char path[LABCHECK_PATH_MAX];
    char err[256] = {0};
    ChallengeList list;
    const char *meta_2_10 =
        "id=EXP02-Q10\nexperiment=2\nquestion=2.10\ntitle=T10\nmarks=10\n"
        "comparator=exact\ntest_count=1\nsample_count=0\n"
        "timeout_ms=1000\nmemory_limit_mb=256\noutput_limit_bytes=65536\nmax_open_fds=64\n"
        "reference_solution=reference.c\ninput_mode=stdin\noutput_mode=stdout\n"
        "file_check_count=0\nsource_status=generated\n";
    const char *meta_2_2 =
        "id=EXP02-Q02\nexperiment=2\nquestion=2.2\ntitle=T2\nmarks=10\n"
        "comparator=exact\ntest_count=1\nsample_count=0\n"
        "timeout_ms=1000\nmemory_limit_mb=256\noutput_limit_bytes=65536\nmax_open_fds=64\n"
        "reference_solution=reference.c\ninput_mode=stdin\noutput_mode=stdout\n"
        "file_check_count=0\nsource_status=generated\n";
    const char *meta_10_1 =
        "id=EXP10-Q01\nexperiment=10\nquestion=10\ntitle=T10_1\nmarks=10\n"
        "comparator=exact\ntest_count=1\nsample_count=0\n"
        "timeout_ms=1000\nmemory_limit_mb=256\noutput_limit_bytes=65536\nmax_open_fds=64\n"
        "reference_solution=reference.c\ninput_mode=stdin\noutput_mode=stdout\n"
        "file_check_count=0\nsource_status=generated\n";

    ASSERT_EQ_INT(0, make_temp_root(root, sizeof(root)));

    /* Unrelated files/dirs ignored; missing experiment dirs allowed. */
    ASSERT_EQ_INT(0, join_path(path, sizeof(path), root, ".gitkeep"));
    ASSERT_EQ_INT(0, write_text_file(path, ""));
    ASSERT_EQ_INT(0, join_path(path, sizeof(path), root, "unrelated_notes"));
    ASSERT_EQ_INT(0, mkdir_p_one(path));

    ASSERT_EQ_INT(0, create_bundle_skeleton(root, 10, 1, meta_10_1, 0, 1, false,
                                            NULL, 0, NULL, 0));
    ASSERT_EQ_INT(0, create_bundle_skeleton(root, 2, 10, meta_2_10, 0, 1, false,
                                            NULL, 0, NULL, 0));
    ASSERT_EQ_INT(0, create_bundle_skeleton(root, 2, 2, meta_2_2, 0, 1, false,
                                            NULL, 0, NULL, 0));

    for (int iter = 0; iter < 5; iter++) {
        ASSERT_EQ_INT(0, challenge_load_all(root, &list, err, sizeof(err)));
        ASSERT_EQ_INT(3, (int)list.count);
        ASSERT_EQ_STR("EXP02-Q02", list.items[0].id);
        ASSERT_EQ_STR("EXP02-Q10", list.items[1].id);
        ASSERT_EQ_STR("EXP10-Q01", list.items[2].id);
        challenge_list_free(&list);
        challenge_list_free(&list); /* double-free safety */
    }

    /* Break EXP10-Q01 and verify challenge_load_all fails and cleans up partially loaded bundles. */
    ASSERT_EQ_INT(0, join_path(path, sizeof(path), root, "experiment_10/Q01/meta.cfg"));
    ASSERT_EQ_INT(0, write_text_file(path, "id=BROKEN\n"));
    ASSERT_EQ_INT(-1, challenge_load_all(root, &list, err, sizeof(err)));
    ASSERT_TRUE(list.items == NULL);
    ASSERT_EQ_INT(0, (int)list.count);

    ASSERT_EQ_INT(0, remove_tree_bounded(root, 0));
    return 0;
}

int main(void)
{
    run_test("safe_rel_path", test_safe_rel_path);
    run_test("repo_fixture_bundle_from_cwd", test_repo_fixture_bundle_from_cwd);
    run_test("valid_float_tol_and_zero_samples", test_valid_float_tol_and_zero_samples);
    run_test("valid_stdout_files_and_unknown_key", test_valid_stdout_files_and_unknown_key);
    run_test("metadata_rejections", test_metadata_rejections);
    run_test("overlong_meta_line_rejected", test_overlong_meta_line_rejected);
    run_test("symlinks_and_missing_or_wrong_type_files", test_symlinks_and_missing_or_wrong_type_files);
    run_test("discovery_numeric_order_and_partial_cleanup", test_discovery_numeric_order_and_partial_cleanup);

    printf("Summary: %d/%d tests passed.\n", g_tests_run - g_tests_failed, g_tests_run);
    return (g_tests_failed == 0) ? 0 : 1;
}
