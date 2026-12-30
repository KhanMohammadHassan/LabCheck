#include "evaluator.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef O_NOFOLLOW
#define O_NOFOLLOW 0
#endif

typedef struct {
    char *data;
    size_t len;
} NormLine;

typedef struct {
    NormLine *lines;
    size_t count;
} NormLines;

static void set_buf_msg(char *buf, size_t buf_size, const char *fmt, ...)
{
    va_list ap;

    if (buf == NULL || buf_size == 0) {
        return;
    }
    va_start(ap, fmt);
    (void)vsnprintf(buf, buf_size, fmt, ap);
    va_end(ap);
}

static int join_two_paths(char *dst, size_t dst_size, const char *base, const char *leaf)
{
    size_t blen;
    size_t llen;
    bool has_slash;
    size_t need;

    if (dst == NULL || dst_size == 0 || base == NULL || leaf == NULL) {
        return -1;
    }
    blen = strlen(base);
    llen = strlen(leaf);
    has_slash = (blen > 0 && base[blen - 1] == '/');
    need = blen + (has_slash ? 0U : 1U) + llen + 1U;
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

static char *normalize_crlf_alloc(const char *src, size_t len, size_t *out_len)
{
    char *out = malloc(len + 1U);
    size_t j = 0;

    if (out == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < len; i++) {
        if (src[i] == '\r' && i + 1U < len && src[i + 1U] == '\n') {
            continue;
        }
        out[j++] = src[i];
    }
    out[j] = '\0';
    *out_len = j;
    return out;
}

static void free_norm_lines(NormLines *nl)
{
    if (nl == NULL) {
        return;
    }
    for (size_t i = 0; i < nl->count; i++) {
        free(nl->lines[i].data);
    }
    free(nl->lines);
    nl->lines = NULL;
    nl->count = 0;
}

/*
 * Normalize CRLF -> LF, trim and collapse horizontal spaces/tabs per line,
 * and strip trailing empty lines only after per-line normalization.
 */
static int build_norm_lines(const char *src, size_t src_len, NormLines *out_nl)
{
    size_t lf_len = 0;
    char *lf = NULL;
    size_t cap = 0;
    size_t start = 0;

    out_nl->lines = NULL;
    out_nl->count = 0;

    if (src_len == 0) {
        return 0;
    }

    lf = normalize_crlf_alloc(src, src_len, &lf_len);
    if (lf == NULL) {
        return -1;
    }

    for (size_t i = 0; i <= lf_len; i++) {
        if (i == lf_len || lf[i] == '\n') {
            size_t raw_len = i - start;
            const char *raw = lf + start;
            size_t left = 0;
            size_t right = raw_len;
            char *norm = NULL;
            size_t norm_len = 0;
            bool in_space = false;

            while (left < right && (raw[left] == ' ' || raw[left] == '\t')) {
                left++;
            }
            while (right > left && (raw[right - 1U] == ' ' || raw[right - 1U] == '\t')) {
                right--;
            }

            norm = malloc((right - left) + 1U);
            if (norm == NULL) {
                free(lf);
                free_norm_lines(out_nl);
                return -1;
            }
            for (size_t k = left; k < right; k++) {
                if (raw[k] == ' ' || raw[k] == '\t') {
                    if (!in_space) {
                        norm[norm_len++] = ' ';
                        in_space = true;
                    }
                } else {
                    norm[norm_len++] = raw[k];
                    in_space = false;
                }
            }
            norm[norm_len] = '\0';

            if (out_nl->count == cap) {
                size_t new_cap = (cap == 0) ? 16U : cap * 2U;
                NormLine *grown = realloc(out_nl->lines, new_cap * sizeof(NormLine));
                if (grown == NULL) {
                    free(norm);
                    free(lf);
                    free_norm_lines(out_nl);
                    return -1;
                }
                out_nl->lines = grown;
                cap = new_cap;
            }

            out_nl->lines[out_nl->count].data = norm;
            out_nl->lines[out_nl->count].len = norm_len;
            out_nl->count++;
            start = i + 1U;
        }
    }

    free(lf);

    while (out_nl->count > 0 && out_nl->lines[out_nl->count - 1U].len == 0) {
        free(out_nl->lines[out_nl->count - 1U].data);
        out_nl->count--;
    }

    return 0;
}

static bool compare_exact_impl(const char *expected,
                               size_t expected_len,
                               const char *actual,
                               size_t actual_len,
                               char *diff_buf,
                               size_t diff_buf_size)
{
    size_t exp_lf_len = 0;
    size_t act_lf_len = 0;
    char *exp_lf = normalize_crlf_alloc(expected, expected_len, &exp_lf_len);
    char *act_lf = normalize_crlf_alloc(actual, actual_len, &act_lf_len);
    bool equal = false;

    if (exp_lf == NULL || act_lf == NULL) {
        free(exp_lf);
        free(act_lf);
        set_buf_msg(diff_buf, diff_buf_size, "Out of memory during exact comparison");
        return false;
    }

    if (exp_lf_len == act_lf_len &&
        (exp_lf_len == 0 || memcmp(exp_lf, act_lf, exp_lf_len) == 0)) {
        equal = true;
    } else {
        size_t min_len = (exp_lf_len < act_lf_len) ? exp_lf_len : act_lf_len;
        size_t pos = 0;
        size_t line = 1;
        size_t col = 1;

        while (pos < min_len && exp_lf[pos] == act_lf[pos]) {
            if (exp_lf[pos] == '\n') {
                line++;
                col = 1;
            } else {
                col++;
            }
            pos++;
        }
        if (pos == min_len) {
            set_buf_msg(diff_buf, diff_buf_size,
                        "Exact mismatch at line %zu (expected %zu bytes, got %zu bytes)",
                        line, exp_lf_len, act_lf_len);
        } else {
            set_buf_msg(diff_buf, diff_buf_size,
                        "Exact mismatch at line %zu, col %zu", line, col);
        }
    }

    free(exp_lf);
    free(act_lf);
    return equal;
}

static bool compare_norm_ws_impl(const char *expected,
                                 size_t expected_len,
                                 const char *actual,
                                 size_t actual_len,
                                 char *diff_buf,
                                 size_t diff_buf_size)
{
    NormLines exp_lines;
    NormLines act_lines;
    bool equal = true;

    if (build_norm_lines(expected, expected_len, &exp_lines) != 0 ||
        build_norm_lines(actual, actual_len, &act_lines) != 0) {
        free_norm_lines(&exp_lines);
        free_norm_lines(&act_lines);
        set_buf_msg(diff_buf, diff_buf_size, "Out of memory during whitespace normalization");
        return false;
    }

    if (exp_lines.count != act_lines.count) {
        set_buf_msg(diff_buf, diff_buf_size,
                    "Line count mismatch (expected %zu, got %zu)",
                    exp_lines.count, act_lines.count);
        equal = false;
    } else {
        for (size_t i = 0; i < exp_lines.count; i++) {
            if (exp_lines.lines[i].len != act_lines.lines[i].len ||
                (exp_lines.lines[i].len > 0 &&
                 memcmp(exp_lines.lines[i].data, act_lines.lines[i].data,
                        exp_lines.lines[i].len) != 0)) {
                set_buf_msg(diff_buf, diff_buf_size,
                            "Line %zu content mismatch", i + 1U);
                equal = false;
                break;
            }
        }
    }

    free_norm_lines(&exp_lines);
    free_norm_lines(&act_lines);
    return equal;
}

static bool parse_decimal_numeric_prefix(const char *tok,
                                         size_t len,
                                         double *out_val,
                                         const char **out_suffix,
                                         size_t *out_suffix_len)
{
    const char *p;
    char *end = NULL;
    double val;

    if (tok == NULL || len == 0) {
        return false;
    }
    if (memchr(tok, '\0', len) != NULL) {
        return false;
    }
    if (isspace((unsigned char)tok[0])) {
        return false;
    }

    p = tok;
    if (*p == '+' || *p == '-') {
        p++;
    }
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
        return false;
    }

    errno = 0;
    val = strtod(tok, &end);
    if (errno != 0 || end == tok || !isfinite(val)) {
        return false;
    }

    *out_val = val;
    *out_suffix = end;
    *out_suffix_len = len - (size_t)(end - tok);
    return true;
}

static size_t split_norm_line_tokens(char *line_buf,
                                     size_t line_len,
                                     const char **tokens,
                                     size_t *tok_lens,
                                     size_t max_tokens)
{
    size_t count = 0;
    size_t start = 0;

    if (line_len == 0) {
        return 0;
    }

    for (size_t i = 0; i <= line_len; i++) {
        if (i == line_len || line_buf[i] == ' ') {
            if (count < max_tokens) {
                line_buf[i] = '\0';
                tokens[count] = line_buf + start;
                tok_lens[count] = i - start;
            }
            count++;
            start = i + 1U;
        }
    }
    return count;
}

static bool compare_float_tol_line(const NormLine *exp_line,
                                   const NormLine *act_line,
                                   size_t line_num,
                                   double float_tolerance,
                                   char *diff_buf,
                                   size_t diff_buf_size)
{
    size_t max_toks;
    char *exp_copy;
    char *act_copy;
    const char **exp_toks = NULL;
    const char **act_toks = NULL;
    size_t *exp_lens = NULL;
    size_t *act_lens = NULL;
    size_t exp_count = 0;
    size_t act_count = 0;
    bool equal = true;

    if (exp_line->len == 0 && act_line->len == 0) {
        return true;
    }

    max_toks = ((exp_line->len > act_line->len) ? exp_line->len : act_line->len) + 1U;
    exp_copy = malloc(exp_line->len + 1U);
    act_copy = malloc(act_line->len + 1U);
    exp_toks = malloc(max_toks * sizeof(const char *));
    act_toks = malloc(max_toks * sizeof(const char *));
    exp_lens = malloc(max_toks * sizeof(size_t));
    act_lens = malloc(max_toks * sizeof(size_t));

    if (exp_copy == NULL || act_copy == NULL || exp_toks == NULL ||
        act_toks == NULL || exp_lens == NULL || act_lens == NULL) {
        free(exp_copy);
        free(act_copy);
        free(exp_toks);
        free(act_toks);
        free(exp_lens);
        free(act_lens);
        set_buf_msg(diff_buf, diff_buf_size, "Out of memory during float comparison");
        return false;
    }

    memcpy(exp_copy, exp_line->data, exp_line->len + 1U);
    memcpy(act_copy, act_line->data, act_line->len + 1U);

    exp_count = split_norm_line_tokens(exp_copy, exp_line->len, exp_toks, exp_lens, max_toks);
    act_count = split_norm_line_tokens(act_copy, act_line->len, act_toks, act_lens, max_toks);

    if (exp_count != act_count) {
        set_buf_msg(diff_buf, diff_buf_size,
                    "Line %zu: token count mismatch (expected %zu, got %zu)",
                    line_num, exp_count, act_count);
        equal = false;
    } else {
        for (size_t t = 0; t < exp_count; t++) {
            double ev = 0.0;
            double av = 0.0;
            const char *esuf = NULL;
            const char *asuf = NULL;
            size_t esuf_len = 0;
            size_t asuf_len = 0;

            bool e_num = parse_decimal_numeric_prefix(exp_toks[t], exp_lens[t],
                                                      &ev, &esuf, &esuf_len);
            bool a_num = parse_decimal_numeric_prefix(act_toks[t], act_lens[t],
                                                      &av, &asuf, &asuf_len);

            if (e_num && a_num && esuf_len == asuf_len &&
                (esuf_len == 0 || memcmp(esuf, asuf, esuf_len) == 0)) {
                if (fabs(ev - av) > float_tolerance) {
                    set_buf_msg(diff_buf, diff_buf_size,
                                "Line %zu token %zu: float mismatch (expected '%s', got '%s')",
                                line_num, t + 1U, exp_toks[t], act_toks[t]);
                    equal = false;
                    break;
                }
            } else {
                if (exp_lens[t] != act_lens[t] ||
                    (exp_lens[t] > 0 && memcmp(exp_toks[t], act_toks[t], exp_lens[t]) != 0)) {
                    set_buf_msg(diff_buf, diff_buf_size,
                                "Line %zu token %zu: mismatch (expected '%s', got '%s')",
                                line_num, t + 1U, exp_toks[t], act_toks[t]);
                    equal = false;
                    break;
                }
            }
        }
    }

    free(exp_copy);
    free(act_copy);
    free(exp_toks);
    free(act_toks);
    free(exp_lens);
    free(act_lens);
    return equal;
}

static bool compare_float_tol_impl(const char *expected,
                                   size_t expected_len,
                                   const char *actual,
                                   size_t actual_len,
                                   double float_tolerance,
                                   char *diff_buf,
                                   size_t diff_buf_size)
{
    NormLines exp_lines;
    NormLines act_lines;
    bool equal = true;

    if (!isfinite(float_tolerance) || float_tolerance <= 0.0) {
        set_buf_msg(diff_buf, diff_buf_size, "Invalid float tolerance");
        return false;
    }

    if (build_norm_lines(expected, expected_len, &exp_lines) != 0 ||
        build_norm_lines(actual, actual_len, &act_lines) != 0) {
        free_norm_lines(&exp_lines);
        free_norm_lines(&act_lines);
        set_buf_msg(diff_buf, diff_buf_size, "Out of memory during float comparison");
        return false;
    }

    if (exp_lines.count != act_lines.count) {
        set_buf_msg(diff_buf, diff_buf_size,
                    "Line count mismatch (expected %zu, got %zu)",
                    exp_lines.count, act_lines.count);
        equal = false;
    } else {
        for (size_t i = 0; i < exp_lines.count; i++) {
            if (!compare_float_tol_line(&exp_lines.lines[i], &act_lines.lines[i],
                                        i + 1U, float_tolerance, diff_buf, diff_buf_size)) {
                equal = false;
                break;
            }
        }
    }

    free_norm_lines(&exp_lines);
    free_norm_lines(&act_lines);
    return equal;
}

static int read_verified_regular_file(const char *path,
                                      size_t max_bytes,
                                      char **out_buf,
                                      size_t *out_len)
{
    struct stat lst;
    struct stat fst;
    int fd;
    size_t file_size;
    char *buf;
    size_t got = 0;

    *out_buf = NULL;
    *out_len = 0;

    if (path == NULL || path[0] == '\0') {
        return -1;
    }
    if (lstat(path, &lst) != 0 || !S_ISREG(lst.st_mode)) {
        return -1;
    }
    fd = open(path, O_RDONLY | O_NOFOLLOW);
    if (fd < 0) {
        return -1;
    }
    if (fstat(fd, &fst) != 0 || !S_ISREG(fst.st_mode) ||
        fst.st_dev != lst.st_dev || fst.st_ino != lst.st_ino ||
        fst.st_size < 0 || (uint64_t)fst.st_size > (uint64_t)max_bytes) {
        (void)close(fd);
        return -1;
    }

    file_size = (size_t)fst.st_size;
    buf = malloc(file_size + 1U);
    if (buf == NULL) {
        (void)close(fd);
        return -1;
    }

    while (got < file_size) {
        ssize_t n = read(fd, buf + got, file_size - got);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            free(buf);
            (void)close(fd);
            return -1;
        }
        if (n == 0) {
            break;
        }
        got += (size_t)n;
    }
    buf[got] = '\0';

    if (close(fd) != 0) {
        free(buf);
        return -1;
    }

    *out_buf = buf;
    *out_len = got;
    return 0;
}

static int read_expected_artifact_file(const char *expected_dir,
                                       const char *rel_path,
                                       size_t max_bytes,
                                       char **out_buf,
                                       size_t *out_len)
{
    char full[LABCHECK_PATH_MAX];
    const char *p = rel_path;
    struct stat lst;

    *out_buf = NULL;
    *out_len = 0;

    if (expected_dir == NULL || !challenge_is_safe_rel_path(rel_path)) {
        return -1;
    }
    if (strlen(expected_dir) >= sizeof(full)) {
        return -1;
    }
    memcpy(full, expected_dir, strlen(expected_dir) + 1U);

    for (;;) {
        const char *slash = strchr(p, '/');
        if (slash == NULL) {
            break;
        }
        size_t clen = (size_t)(slash - p);
        char comp[LABCHECK_REL_PATH_MAX];
        if (clen == 0 || clen >= sizeof(comp)) {
            return -1;
        }
        memcpy(comp, p, clen);
        comp[clen] = '\0';
        if (join_two_paths(full, sizeof(full), full, comp) != 0) {
            return -1;
        }
        if (lstat(full, &lst) != 0 || S_ISLNK(lst.st_mode) || !S_ISDIR(lst.st_mode)) {
            return -1;
        }
        p = slash + 1;
    }

    if (join_two_paths(full, sizeof(full), full, p) != 0) {
        return -1;
    }
    return read_verified_regular_file(full, max_bytes, out_buf, out_len);
}

static void init_attempt_result(AttemptResult *result)
{
    if (result == NULL) {
        return;
    }
    memset(result, 0, sizeof(*result));
    result->status = ATTEMPT_INFRA_ERROR;
    for (int i = 0; i < LABCHECK_MAX_TESTS; i++) {
        result->tests[i].exit_code = -1;
    }
}

bool evaluator_compare_outputs(ComparatorType comparator,
                               double float_tolerance,
                               const char *expected,
                               size_t expected_len,
                               const char *actual,
                               size_t actual_len,
                               char *diff_buf,
                               size_t diff_buf_size)
{
    const char *safe_exp = (expected != NULL) ? expected : "";
    const char *safe_act = (actual != NULL) ? actual : "";

    if (diff_buf != NULL && diff_buf_size > 0) {
        diff_buf[0] = '\0';
    }
    if ((expected == NULL && expected_len > 0) ||
        (actual == NULL && actual_len > 0)) {
        set_buf_msg(diff_buf, diff_buf_size, "Invalid comparison buffer");
        return false;
    }

    switch (comparator) {
        case COMP_EXACT:
            return compare_exact_impl(safe_exp, expected_len, safe_act, actual_len,
                                      diff_buf, diff_buf_size);
        case COMP_NORM_WS:
            return compare_norm_ws_impl(safe_exp, expected_len, safe_act, actual_len,
                                        diff_buf, diff_buf_size);
        case COMP_FLOAT_TOL:
            return compare_float_tol_impl(safe_exp, expected_len, safe_act, actual_len,
                                          float_tolerance, diff_buf, diff_buf_size);
        default:
            set_buf_msg(diff_buf, diff_buf_size, "Unknown comparator mode");
            return false;
    }
}

AttemptStatus evaluator_rollup_status(bool compile_ok,
                                      bool infra_error,
                                      int passed_tests,
                                      int total_tests)
{
    if (infra_error) {
        return ATTEMPT_INFRA_ERROR;
    }
    if (!compile_ok) {
        return ATTEMPT_COMPILE_ERROR;
    }
    if (total_tests <= 0 || passed_tests < 0 || passed_tests > total_tests) {
        return ATTEMPT_INFRA_ERROR;
    }
    if (passed_tests == total_tests) {
        return ATTEMPT_ACCEPTED;
    }
    if (passed_tests > 0) {
        return ATTEMPT_PARTIAL;
    }
    return ATTEMPT_FAILED;
}

double evaluator_compute_marks(int max_marks, int passed_tests, int total_tests)
{
    if (max_marks <= 0 || total_tests <= 0 || passed_tests <= 0) {
        return 0.0;
    }
    if (passed_tests >= total_tests) {
        return (double)max_marks;
    }
    return ((double)max_marks * (double)passed_tests) / (double)total_tests;
}

static void evaluate_declared_artifacts(const Challenge *challenge,
                                        const ChallengeTestCase *tc,
                                        const ProcessRunResult *rres,
                                        size_t max_file_bytes,
                                        TestResult *tr,
                                        bool *out_infra_err)
{
    if (rres->artifact_count != challenge->file_check_count) {
        tr->status = TEST_INFRA_ERROR;
        *out_infra_err = true;
        set_buf_msg(tr->detail, sizeof(tr->detail),
                    "Artifact count mismatch from runner");
        return;
    }

    for (int f = 0; f < challenge->file_check_count; f++) {
        const CapturedArtifact *art = &rres->artifacts[f];
        char *exp_file_buf = NULL;
        size_t exp_file_len = 0;

        if (!art->exists) {
            tr->status = TEST_FILE_OUTPUT_MISMATCH;
            set_buf_msg(tr->detail, sizeof(tr->detail),
                        "Missing output file '%s'", challenge->file_checks[f]);
            return;
        }
        if (!art->is_regular_file) {
            tr->status = TEST_FILE_OUTPUT_MISMATCH;
            set_buf_msg(tr->detail, sizeof(tr->detail),
                        "Output file '%s' is not a regular file",
                        challenge->file_checks[f]);
            return;
        }
        if (art->size_exceeded || art->data == NULL) {
            tr->status = TEST_FILE_OUTPUT_MISMATCH;
            set_buf_msg(tr->detail, sizeof(tr->detail),
                        "Output file '%s' could not be captured",
                        challenge->file_checks[f]);
            return;
        }

        if (read_expected_artifact_file(tc->expected_files_dir,
                                        challenge->file_checks[f],
                                        max_file_bytes,
                                        &exp_file_buf,
                                        &exp_file_len) != 0) {
            tr->status = TEST_INFRA_ERROR;
            *out_infra_err = true;
            set_buf_msg(tr->detail, sizeof(tr->detail),
                        "Failed to read expected file '%s'",
                        challenge->file_checks[f]);
            return;
        }

        if (art->data_len != exp_file_len ||
            (exp_file_len > 0 && memcmp(art->data, exp_file_buf, exp_file_len) != 0)) {
            tr->status = TEST_FILE_OUTPUT_MISMATCH;
            set_buf_msg(tr->detail, sizeof(tr->detail),
                        "File '%s' content mismatch (expected %zu bytes, got %zu bytes)",
                        challenge->file_checks[f], exp_file_len, art->data_len);
            free(exp_file_buf);
            return;
        }

        free(exp_file_buf);
    }

    tr->status = TEST_PASS;
    set_buf_msg(tr->detail, sizeof(tr->detail), "Passed (%ld ms)", tr->elapsed_ms);
}

int evaluator_evaluate_submission(const Challenge *challenge,
                                  const char *source_path,
                                  const char *binary_path,
                                  const char *work_root_dir,
                                  AttemptResult *out_result)
{
    CompileRequest creq;
    CompileResult cres;
    int comp_rc;
    int passed_tests = 0;
    bool any_infra_error = false;
    size_t max_expected_bytes;

    if (out_result == NULL) {
        return -1;
    }
    init_attempt_result(out_result);

    if (challenge == NULL || source_path == NULL || binary_path == NULL ||
        work_root_dir == NULL) {
        set_buf_msg(out_result->summary, sizeof(out_result->summary),
                    "Invalid evaluator arguments");
        return -1;
    }
    if (strlen(challenge->id) >= sizeof(out_result->challenge_id)) {
        set_buf_msg(out_result->summary, sizeof(out_result->summary),
                    "Invalid challenge ID");
        return -1;
    }
    memcpy(out_result->challenge_id, challenge->id, strlen(challenge->id) + 1U);

    if (challenge->marks <= 0 || challenge->test_count <= 0 ||
        challenge->test_count > LABCHECK_MAX_TESTS) {
        set_buf_msg(out_result->summary, sizeof(out_result->summary),
                    "Invalid challenge marks or test count");
        return -1;
    }
    if (challenge->comparator == COMP_FLOAT_TOL &&
        (!isfinite(challenge->float_tolerance) || challenge->float_tolerance <= 0.0)) {
        set_buf_msg(out_result->summary, sizeof(out_result->summary),
                    "Invalid float tolerance for float_tol challenge");
        return -1;
    }
    if (challenge->output_mode != OUTPUT_MODE_STDOUT &&
        challenge->output_mode != OUTPUT_MODE_STDOUT_FILES) {
        set_buf_msg(out_result->summary, sizeof(out_result->summary),
                    "Invalid challenge output mode");
        return -1;
    }
    if (challenge->output_mode == OUTPUT_MODE_STDOUT_FILES &&
        (challenge->file_check_count < 0 ||
         challenge->file_check_count > LABCHECK_MAX_FILE_CHECKS)) {
        set_buf_msg(out_result->summary, sizeof(out_result->summary),
                    "Invalid challenge file check count");
        return -1;
    }

    out_result->max_marks = challenge->marks;
    out_result->total_tests = challenge->test_count;

    memset(&creq, 0, sizeof(creq));
    creq.source_path = source_path;
    creq.output_path = binary_path;
    creq.diag_dir = work_root_dir;
    creq.timeout_ms = LABCHECK_COMPILE_TIMEOUT_MS;

    comp_rc = compiler_compile(&creq, &cres);
    out_result->compile_diagnostics = cres.diagnostics;
    cres.diagnostics = NULL;

    if (comp_rc != 0 || cres.infra_error) {
        out_result->status = ATTEMPT_INFRA_ERROR;
        out_result->earned_marks = 0.0;
        out_result->passed_tests = 0;
        set_buf_msg(out_result->summary, sizeof(out_result->summary),
                    "Infrastructure error during compilation");
        compiler_result_free(&cres);
        return -1;
    }

    if (!cres.compiled_ok) {
        out_result->status = ATTEMPT_COMPILE_ERROR;
        out_result->earned_marks = 0.0;
        out_result->passed_tests = 0;
        out_result->has_warnings = false;
        set_buf_msg(out_result->summary, sizeof(out_result->summary),
                    cres.timed_out ? "Compilation timed out (0/%d tests run)"
                                   : "Compilation failed (0/%d tests run)",
                    challenge->test_count);
        compiler_result_free(&cres);
        return 0;
    }

    out_result->has_warnings = (out_result->compile_diagnostics != NULL &&
                                out_result->compile_diagnostics[0] != '\0');
    compiler_result_free(&cres);

    max_expected_bytes = (challenge->limits.output_limit_bytes > 0)
                             ? (size_t)challenge->limits.output_limit_bytes
                             : (size_t)LABCHECK_TEXT_FILE_MAX;
    if (max_expected_bytes < LABCHECK_TEXT_FILE_MAX) {
        max_expected_bytes = LABCHECK_TEXT_FILE_MAX;
    }

    for (int i = 0; i < challenge->test_count; i++) {
        const ChallengeTestCase *tc = &challenge->tests[i];
        TestResult *tr = &out_result->tests[i];
        ProcessRunRequest rreq;
        ProcessRunResult rres;
        char *exp_stdout = NULL;
        size_t exp_stdout_len = 0;
        char diff_buf[LABCHECK_TEST_DETAIL_MAX];
        int run_rc;

        tr->test_index = (tc->index > 0) ? tc->index : (i + 1);

        if (read_verified_regular_file(tc->expected_stdout_path,
                                       max_expected_bytes,
                                       &exp_stdout,
                                       &exp_stdout_len) != 0) {
            tr->status = TEST_INFRA_ERROR;
            any_infra_error = true;
            set_buf_msg(tr->detail, sizeof(tr->detail),
                        "Failed to read expected stdout file");
            continue;
        }

        memset(&rreq, 0, sizeof(rreq));
        rreq.binary_path = binary_path;
        rreq.stdin_path = tc->input_path;
        rreq.temp_parent_dir = work_root_dir;
        rreq.limits = challenge->limits;
        if (challenge->output_mode == OUTPUT_MODE_STDOUT_FILES) {
            rreq.artifact_count = challenge->file_check_count;
            for (int f = 0; f < challenge->file_check_count; f++) {
                rreq.artifact_rel_paths[f] = challenge->file_checks[f];
            }
        }

        run_rc = process_runner_run(&rreq, &rres);
        tr->exit_code = rres.exited_normally ? rres.exit_code : -1;
        tr->term_signal = rres.term_signal;
        tr->elapsed_ms = rres.elapsed_ms;

        /* Mandatory fixed precedence: infra -> TLE -> OLE -> RE -> WA -> file -> PASS. */
        if (run_rc != 0 || rres.infra_error) {
            tr->status = TEST_INFRA_ERROR;
            any_infra_error = true;
            set_buf_msg(tr->detail, sizeof(tr->detail),
                        "Process runner infrastructure failure");
        } else if (rres.timed_out) {
            tr->status = TEST_TIME_LIMIT_EXCEEDED;
            set_buf_msg(tr->detail, sizeof(tr->detail),
                        "Time limit exceeded (%ld ms)", tr->elapsed_ms);
        } else if (rres.output_limit_exceeded) {
            tr->status = TEST_OUTPUT_LIMIT_EXCEEDED;
            set_buf_msg(tr->detail, sizeof(tr->detail),
                        "Output limit exceeded");
        } else if (!rres.exited_normally || rres.term_signal != 0 ||
                   rres.exit_code != 0) {
            tr->status = TEST_RUNTIME_ERROR;
            if (rres.term_signal != 0) {
                set_buf_msg(tr->detail, sizeof(tr->detail),
                            "Terminated by signal %d", rres.term_signal);
            } else {
                set_buf_msg(tr->detail, sizeof(tr->detail),
                            "Exited with non-zero status %d", rres.exit_code);
            }
        } else if (!evaluator_compare_outputs(challenge->comparator,
                                              challenge->float_tolerance,
                                              exp_stdout,
                                              exp_stdout_len,
                                              rres.stdout_data,
                                              rres.stdout_len,
                                              diff_buf,
                                              sizeof(diff_buf))) {
            tr->status = TEST_WRONG_ANSWER;
            set_buf_msg(tr->detail, sizeof(tr->detail), "%s", diff_buf);
        } else if (challenge->output_mode == OUTPUT_MODE_STDOUT_FILES) {
            evaluate_declared_artifacts(challenge, tc, &rres, max_expected_bytes,
                                        tr, &any_infra_error);
        } else {
            tr->status = TEST_PASS;
            set_buf_msg(tr->detail, sizeof(tr->detail),
                        "Passed (%ld ms)", tr->elapsed_ms);
        }

        if (tr->status == TEST_PASS) {
            passed_tests++;
        }

        free(exp_stdout);
        process_run_result_free(&rres);
    }

    out_result->passed_tests = passed_tests;
    out_result->status = evaluator_rollup_status(true, any_infra_error,
                                                 passed_tests,
                                                 challenge->test_count);
    if (out_result->status == ATTEMPT_INFRA_ERROR) {
        out_result->earned_marks = 0.0;
        set_buf_msg(out_result->summary, sizeof(out_result->summary),
                    "Infrastructure error during test execution");
        return -1;
    }

    out_result->earned_marks = evaluator_compute_marks(challenge->marks,
                                                       passed_tests,
                                                       challenge->test_count);
    set_buf_msg(out_result->summary, sizeof(out_result->summary),
                "%s (%d/%d tests passed, %.2f/%d marks)",
                evaluator_attempt_status_str(out_result->status),
                passed_tests, challenge->test_count,
                out_result->earned_marks, challenge->marks);
    return 0;
}

void attempt_result_free(AttemptResult *result)
{
    if (result == NULL) {
        return;
    }
    free(result->compile_diagnostics);
    memset(result, 0, sizeof(*result));
    result->status = ATTEMPT_COMPILE_ERROR;
    for (int i = 0; i < LABCHECK_MAX_TESTS; i++) {
        result->tests[i].exit_code = -1;
    }
}

const char *evaluator_test_status_str(TestStatus status)
{
    switch (status) {
        case TEST_PASS:
            return "PASS";
        case TEST_WRONG_ANSWER:
            return "WRONG_ANSWER";
        case TEST_RUNTIME_ERROR:
            return "RUNTIME_ERROR";
        case TEST_TIME_LIMIT_EXCEEDED:
            return "TIME_LIMIT_EXCEEDED";
        case TEST_OUTPUT_LIMIT_EXCEEDED:
            return "OUTPUT_LIMIT_EXCEEDED";
        case TEST_FILE_OUTPUT_MISMATCH:
            return "FILE_OUTPUT_MISMATCH";
        case TEST_INFRA_ERROR:
            return "INFRA_ERROR";
        default:
            return "UNKNOWN";
    }
}

const char *evaluator_attempt_status_str(AttemptStatus status)
{
    switch (status) {
        case ATTEMPT_COMPILE_ERROR:
            return "COMPILE_ERROR";
        case ATTEMPT_ACCEPTED:
            return "ACCEPTED";
        case ATTEMPT_PARTIAL:
            return "PARTIAL";
        case ATTEMPT_FAILED:
            return "FAILED";
        case ATTEMPT_INFRA_ERROR:
            return "INFRA_ERROR";
        default:
            return "UNKNOWN";
    }
}
