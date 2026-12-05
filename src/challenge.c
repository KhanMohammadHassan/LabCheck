#include "challenge.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define MAX_UNKNOWN_KEYS 64

typedef struct {
    int exp_num;
    int q_num;
    char bundle_dir[LABCHECK_PATH_MAX];
    char rel_dir[LABCHECK_REL_PATH_MAX];
} DiscoveredBundle;

typedef struct {
    bool id;
    bool experiment;
    bool question;
    bool title;
    bool marks;
    bool comparator;
    bool float_tolerance;
    bool test_count;
    bool sample_count;
    bool timeout_ms;
    bool memory_limit_mb;
    bool output_limit_bytes;
    bool max_open_fds;
    bool reference_solution;
    bool input_mode;
    bool output_mode;
    bool file_check_count;
    bool source_status;
    bool file_checks[LABCHECK_MAX_FILE_CHECKS];
} SeenMetaKeys;

static void set_err(char *err_buf, size_t err_buf_size, const char *fmt, ...)
{
    va_list ap;

    if (err_buf == NULL || err_buf_size == 0) {
        return;
    }
    va_start(ap, fmt);
    (void)vsnprintf(err_buf, err_buf_size, fmt, ap);
    va_end(ap);
}

static int join_path(char *dst, size_t dst_size, const char *a, const char *b)
{
    size_t len_a;
    int written;

    if (dst == NULL || dst_size == 0 || a == NULL || b == NULL) {
        return -1;
    }
    len_a = strlen(a);
    if (len_a > 0 && a[len_a - 1] == '/') {
        written = snprintf(dst, dst_size, "%s%s", a, b);
    } else {
        written = snprintf(dst, dst_size, "%s/%s", a, b);
    }
    if (written < 0 || (size_t)written >= dst_size) {
        return -1;
    }
    return 0;
}

static char *trim_ascii(char *s)
{
    size_t len;

    if (s == NULL) {
        return NULL;
    }
    while (*s != '\0' && (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n')) {
        s++;
    }
    len = strlen(s);
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t' ||
                       s[len - 1] == '\r' || s[len - 1] == '\n')) {
        s[len - 1] = '\0';
        len--;
    }
    return s;
}

static int parse_two_digits(const char *s, int *out_val)
{
    if (s == NULL || !isdigit((unsigned char)s[0]) || !isdigit((unsigned char)s[1])) {
        return -1;
    }
    *out_val = (s[0] - '0') * 10 + (s[1] - '0');
    return 0;
}

static int parse_strict_int(const char *s, int min_val, int max_val, int *out_val)
{
    char *end = NULL;
    long val;

    if (s == NULL || s[0] == '\0' || isspace((unsigned char)s[0])) {
        return -1;
    }
    errno = 0;
    val = strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0') {
        return -1;
    }
    if (val < (long)min_val || val > (long)max_val) {
        return -1;
    }
    *out_val = (int)val;
    return 0;
}

static int parse_strict_positive_double(const char *s, double *out_val)
{
    char *end = NULL;
    const char *p = s;
    double val;

    if (s == NULL || s[0] == '\0' || isspace((unsigned char)s[0])) {
        return -1;
    }
    if (*p == '+' || *p == '-') {
        p++;
    }
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
        return -1;
    }
    errno = 0;
    val = strtod(s, &end);
    if (errno != 0 || end == s || *end != '\0') {
        return -1;
    }
    if (!isfinite(val) || val <= 0.0) {
        return -1;
    }
    *out_val = val;
    return 0;
}

static int parse_challenge_id(const char *id, int *out_exp, int *out_q)
{
    int exp_num = 0;
    int q_num = 0;

    if (id == NULL || strlen(id) != 9) {
        return -1;
    }
    if (strncmp(id, "EXP", 3) != 0 || id[5] != '-' || id[6] != 'Q') {
        return -1;
    }
    if (parse_two_digits(id + 3, &exp_num) != 0 ||
        parse_two_digits(id + 7, &q_num) != 0) {
        return -1;
    }
    if (exp_num < 1 || exp_num > LABCHECK_MAX_EXPERIMENTS || q_num < 1) {
        return -1;
    }
    *out_exp = exp_num;
    *out_q = q_num;
    return 0;
}

static int parse_experiment_dirname(const char *name, int *out_exp)
{
    int exp_num = 0;

    if (name == NULL || strlen(name) != 13) {
        return -1;
    }
    if (strncmp(name, "experiment_", 11) != 0) {
        return -1;
    }
    if (parse_two_digits(name + 11, &exp_num) != 0) {
        return -1;
    }
    if (exp_num < 1 || exp_num > LABCHECK_MAX_EXPERIMENTS) {
        return -1;
    }
    *out_exp = exp_num;
    return 0;
}

static int parse_question_dirname(const char *name, int *out_q)
{
    int q_num = 0;

    if (name == NULL || strlen(name) != 3 || name[0] != 'Q') {
        return -1;
    }
    if (parse_two_digits(name + 1, &q_num) != 0 || q_num < 1) {
        return -1;
    }
    *out_q = q_num;
    return 0;
}

static int extract_dir_ordinals(const char *path, int *out_exp, int *out_q)
{
    char buf[LABCHECK_PATH_MAX];
    size_t len;
    char *last_slash;
    char *prev_slash;
    int exp_num = 0;
    int q_num = 0;

    if (path == NULL || path[0] == '\0') {
        return -1;
    }
    len = strlen(path);
    if (len >= sizeof(buf)) {
        return -1;
    }
    memcpy(buf, path, len + 1);
    while (len > 1 && buf[len - 1] == '/') {
        buf[len - 1] = '\0';
        len--;
    }

    last_slash = strrchr(buf, '/');
    if (last_slash == NULL) {
        return -1;
    }
    if (parse_question_dirname(last_slash + 1, &q_num) != 0) {
        return -1;
    }
    *last_slash = '\0';
    prev_slash = strrchr(buf, '/');
    if (parse_experiment_dirname(prev_slash != NULL ? prev_slash + 1 : buf, &exp_num) != 0) {
        return -1;
    }
    *out_exp = exp_num;
    *out_q = q_num;
    return 0;
}

bool challenge_is_safe_rel_path(const char *rel_path)
{
    size_t len;
    size_t i = 0;
    size_t seg_start = 0;
    bool has_segment = false;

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

    while (i <= len) {
        unsigned char c = (unsigned char)rel_path[i];
        if (c != '\0' && (c < 0x20 || c == 0x7F)) {
            return false;
        }
        if (c == '/' || c == '\0') {
            size_t seg_len = i - seg_start;
            if (seg_len == 0) {
                return false;
            }
            if (seg_len == 1 && rel_path[seg_start] == '.') {
                return false;
            }
            if (seg_len == 2 && rel_path[seg_start] == '.' && rel_path[seg_start + 1] == '.') {
                return false;
            }
            has_segment = true;
            seg_start = i + 1;
        }
        i++;
    }
    return has_segment;
}

/*
 * Verify every component of rel_path inside base_dir using lstat() so symlinks
 * in intermediate directories or at the target are never followed.
 */
static int verify_bundle_subpath(const char *base_dir,
                                 const char *rel_path,
                                 bool expect_dir,
                                 char *out_full_path,
                                 size_t out_full_size,
                                 char *err_buf,
                                 size_t err_buf_size)
{
    struct stat st;
    char curr[LABCHECK_PATH_MAX];
    const char *p;
    size_t base_len;

    if (base_dir == NULL || !challenge_is_safe_rel_path(rel_path)) {
        set_err(err_buf, err_buf_size, "Invalid bundle subpath '%s'",
                rel_path != NULL ? rel_path : "(null)");
        return -1;
    }

    if (lstat(base_dir, &st) != 0) {
        set_err(err_buf, err_buf_size, "Cannot stat bundle directory '%s': %s",
                base_dir, strerror(errno));
        return -1;
    }
    if (S_ISLNK(st.st_mode) || !S_ISDIR(st.st_mode)) {
        set_err(err_buf, err_buf_size, "Bundle directory '%s' is not a real directory", base_dir);
        return -1;
    }

    base_len = strlen(base_dir);
    if (base_len >= sizeof(curr)) {
        set_err(err_buf, err_buf_size, "Bundle directory path too long");
        return -1;
    }
    memcpy(curr, base_dir, base_len + 1);
    while (base_len > 1 && curr[base_len - 1] == '/') {
        curr[base_len - 1] = '\0';
        base_len--;
    }

    p = rel_path;
    while (*p != '\0') {
        const char *slash = strchr(p, '/');
        size_t seg_len = (slash != NULL) ? (size_t)(slash - p) : strlen(p);
        bool is_last = (slash == NULL);
        char segment[LABCHECK_REL_PATH_MAX];
        char next_path[LABCHECK_PATH_MAX];

        if (seg_len >= sizeof(segment)) {
            set_err(err_buf, err_buf_size, "Path segment too long in '%s'", rel_path);
            return -1;
        }
        memcpy(segment, p, seg_len);
        segment[seg_len] = '\0';

        if (join_path(next_path, sizeof(next_path), curr, segment) != 0) {
            set_err(err_buf, err_buf_size, "Resolved path exceeds LABCHECK_PATH_MAX");
            return -1;
        }
        memcpy(curr, next_path, strlen(next_path) + 1);

        if (lstat(curr, &st) != 0) {
            set_err(err_buf, err_buf_size, "Missing bundle entry '%s': %s",
                    rel_path, strerror(errno));
            return -1;
        }
        if (S_ISLNK(st.st_mode)) {
            set_err(err_buf, err_buf_size, "Symlink rejected in bundle path '%s'", rel_path);
            return -1;
        }
        if (!is_last || expect_dir) {
            if (!S_ISDIR(st.st_mode)) {
                set_err(err_buf, err_buf_size, "Expected directory at '%s'", curr);
                return -1;
            }
        } else {
            if (!S_ISREG(st.st_mode)) {
                set_err(err_buf, err_buf_size, "Expected regular file at '%s'", curr);
                return -1;
            }
        }

        if (is_last) {
            break;
        }
        p = slash + 1;
    }

    if (out_full_path != NULL) {
        size_t len = strlen(curr);
        if (len >= out_full_size) {
            set_err(err_buf, err_buf_size, "Output path buffer too small");
            return -1;
        }
        memcpy(out_full_path, curr, len + 1);
    }
    return 0;
}

static int open_verified_regular_readonly(const char *path,
                                        struct stat *out_st,
                                        char *err_buf,
                                        size_t err_buf_size)
{
    struct stat lst;
    struct stat fst;
    int flags = O_RDONLY;
    int fd;

#ifdef O_NOFOLLOW
    flags |= O_NOFOLLOW;
#endif
    if (lstat(path, &lst) != 0 || S_ISLNK(lst.st_mode) || !S_ISREG(lst.st_mode)) {
        set_err(err_buf, err_buf_size, "Entry '%s' is missing, a symlink, or not a regular file", path);
        return -1;
    }
    fd = open(path, flags);
    if (fd < 0) {
        set_err(err_buf, err_buf_size, "Cannot open '%s': %s", path, strerror(errno));
        return -1;
    }
    if (fstat(fd, &fst) != 0 || !S_ISREG(fst.st_mode) ||
        fst.st_dev != lst.st_dev || fst.st_ino != lst.st_ino) {
        set_err(err_buf, err_buf_size, "Entry '%s' changed or is not a regular file", path);
        close(fd);
        return -1;
    }
    if (out_st != NULL) {
        *out_st = fst;
    }
    return fd;
}

static int read_bundle_text_file(const char *base_dir,
                                 const char *rel_path,
                                 char **out_text,
                                 char *err_buf,
                                 size_t err_buf_size)
{
    char full_path[LABCHECK_PATH_MAX];
    int fd;
    struct stat st;
    size_t expected_size;
    size_t total_read = 0;
    char *buf;

    *out_text = NULL;
    if (verify_bundle_subpath(base_dir, rel_path, false, full_path, sizeof(full_path),
                              err_buf, err_buf_size) != 0) {
        return -1;
    }

    fd = open_verified_regular_readonly(full_path, &st, err_buf, err_buf_size);
    if (fd < 0) {
        return -1;
    }
    if (st.st_size < 0 || (unsigned long long)st.st_size > (unsigned long long)LABCHECK_TEXT_FILE_MAX) {
        set_err(err_buf, err_buf_size, "File '%s' exceeds %d-byte limit",
                rel_path, LABCHECK_TEXT_FILE_MAX);
        close(fd);
        return -1;
    }

    expected_size = (size_t)st.st_size;
    buf = malloc(expected_size + 1);
    if (buf == NULL) {
        set_err(err_buf, err_buf_size, "Out of memory reading '%s'", rel_path);
        close(fd);
        return -1;
    }

    while (total_read < expected_size) {
        ssize_t n = read(fd, buf + total_read, expected_size - total_read);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            set_err(err_buf, err_buf_size, "Read error in '%s': %s", rel_path, strerror(errno));
            free(buf);
            close(fd);
            return -1;
        }
        if (n == 0) {
            break;
        }
        total_read += (size_t)n;
    }

    /* Check if file grew past expected_size while reading. */
    {
        char extra;
        ssize_t n = read(fd, &extra, 1);
        if (n > 0) {
            set_err(err_buf, err_buf_size, "File '%s' changed size concurrently", rel_path);
            free(buf);
            close(fd);
            return -1;
        }
    }

    buf[total_read] = '\0';
    close(fd);
    *out_text = buf;
    return 0;
}

static int apply_meta_key(Challenge *ch,
                          SeenMetaKeys *seen,
                          char unknown_keys[MAX_UNKNOWN_KEYS][LABCHECK_CFG_LINE_MAX],
                          int *unknown_count,
                          const char *bundle_dir,
                          const char *key,
                          const char *val,
                          char *err_buf,
                          size_t err_buf_size)
{
    if (strcmp(key, "id") == 0) {
        if (seen->id) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'id'");
            return -1;
        }
        if (val[0] == '\0' || strlen(val) >= sizeof(ch->id)) {
            set_err(err_buf, err_buf_size, "Invalid or empty 'id'");
            return -1;
        }
        memcpy(ch->id, val, strlen(val) + 1);
        seen->id = true;
        return 0;
    }
    if (strcmp(key, "experiment") == 0) {
        if (seen->experiment) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'experiment'");
            return -1;
        }
        if (parse_strict_int(val, 1, LABCHECK_MAX_EXPERIMENTS, &ch->experiment) != 0) {
            set_err(err_buf, err_buf_size, "Invalid 'experiment' value '%s'", val);
            return -1;
        }
        seen->experiment = true;
        return 0;
    }
    if (strcmp(key, "question") == 0) {
        if (seen->question) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'question'");
            return -1;
        }
        if (val[0] == '\0' || strlen(val) >= sizeof(ch->question)) {
            set_err(err_buf, err_buf_size, "Invalid or empty 'question'");
            return -1;
        }
        memcpy(ch->question, val, strlen(val) + 1);
        seen->question = true;
        return 0;
    }
    if (strcmp(key, "title") == 0) {
        if (seen->title) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'title'");
            return -1;
        }
        if (val[0] == '\0' || strlen(val) >= sizeof(ch->title)) {
            set_err(err_buf, err_buf_size, "Invalid or empty 'title'");
            return -1;
        }
        memcpy(ch->title, val, strlen(val) + 1);
        seen->title = true;
        return 0;
    }
    if (strcmp(key, "marks") == 0) {
        if (seen->marks) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'marks'");
            return -1;
        }
        if (parse_strict_int(val, 1, INT_MAX, &ch->marks) != 0) {
            set_err(err_buf, err_buf_size, "Invalid 'marks' value '%s'", val);
            return -1;
        }
        seen->marks = true;
        return 0;
    }
    if (strcmp(key, "comparator") == 0) {
        if (seen->comparator) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'comparator'");
            return -1;
        }
        if (strcmp(val, "exact") == 0) {
            ch->comparator = COMP_EXACT;
        } else if (strcmp(val, "norm_ws") == 0) {
            ch->comparator = COMP_NORM_WS;
        } else if (strcmp(val, "float_tol") == 0) {
            ch->comparator = COMP_FLOAT_TOL;
        } else {
            set_err(err_buf, err_buf_size, "Unknown 'comparator' value '%s'", val);
            return -1;
        }
        seen->comparator = true;
        return 0;
    }
    if (strcmp(key, "float_tolerance") == 0) {
        if (seen->float_tolerance) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'float_tolerance'");
            return -1;
        }
        if (parse_strict_positive_double(val, &ch->float_tolerance) != 0) {
            set_err(err_buf, err_buf_size, "Invalid 'float_tolerance' value '%s'", val);
            return -1;
        }
        seen->float_tolerance = true;
        return 0;
    }
    if (strcmp(key, "test_count") == 0) {
        if (seen->test_count) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'test_count'");
            return -1;
        }
        if (parse_strict_int(val, 1, LABCHECK_MAX_TESTS, &ch->test_count) != 0) {
            set_err(err_buf, err_buf_size, "Invalid 'test_count' value '%s'", val);
            return -1;
        }
        seen->test_count = true;
        return 0;
    }
    if (strcmp(key, "sample_count") == 0) {
        if (seen->sample_count) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'sample_count'");
            return -1;
        }
        if (parse_strict_int(val, 0, LABCHECK_MAX_SAMPLES, &ch->sample_count) != 0) {
            set_err(err_buf, err_buf_size, "Invalid 'sample_count' value '%s'", val);
            return -1;
        }
        seen->sample_count = true;
        return 0;
    }
    if (strcmp(key, "timeout_ms") == 0) {
        if (seen->timeout_ms) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'timeout_ms'");
            return -1;
        }
        if (parse_strict_int(val, 1, INT_MAX, &ch->limits.timeout_ms) != 0) {
            set_err(err_buf, err_buf_size, "Invalid 'timeout_ms' value '%s'", val);
            return -1;
        }
        seen->timeout_ms = true;
        return 0;
    }
    if (strcmp(key, "memory_limit_mb") == 0) {
        if (seen->memory_limit_mb) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'memory_limit_mb'");
            return -1;
        }
        if (parse_strict_int(val, 1, INT_MAX, &ch->limits.memory_limit_mb) != 0) {
            set_err(err_buf, err_buf_size, "Invalid 'memory_limit_mb' value '%s'", val);
            return -1;
        }
        seen->memory_limit_mb = true;
        return 0;
    }
    if (strcmp(key, "output_limit_bytes") == 0) {
        if (seen->output_limit_bytes) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'output_limit_bytes'");
            return -1;
        }
        if (parse_strict_int(val, 1, INT_MAX, &ch->limits.output_limit_bytes) != 0) {
            set_err(err_buf, err_buf_size, "Invalid 'output_limit_bytes' value '%s'", val);
            return -1;
        }
        seen->output_limit_bytes = true;
        return 0;
    }
    if (strcmp(key, "max_open_fds") == 0) {
        if (seen->max_open_fds) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'max_open_fds'");
            return -1;
        }
        if (parse_strict_int(val, 1, INT_MAX, &ch->limits.max_open_fds) != 0) {
            set_err(err_buf, err_buf_size, "Invalid 'max_open_fds' value '%s'", val);
            return -1;
        }
        seen->max_open_fds = true;
        return 0;
    }
    if (strcmp(key, "reference_solution") == 0) {
        if (seen->reference_solution) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'reference_solution'");
            return -1;
        }
        if (!challenge_is_safe_rel_path(val)) {
            set_err(err_buf, err_buf_size, "Unsafe 'reference_solution' path '%s'", val);
            return -1;
        }
        memcpy(ch->reference_rel_path, val, strlen(val) + 1);
        seen->reference_solution = true;
        return 0;
    }
    if (strcmp(key, "input_mode") == 0) {
        if (seen->input_mode) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'input_mode'");
            return -1;
        }
        if (strcmp(val, "stdin") == 0) {
            ch->input_mode = INPUT_MODE_STDIN;
        } else {
            set_err(err_buf, err_buf_size, "Unsupported 'input_mode' value '%s'", val);
            return -1;
        }
        seen->input_mode = true;
        return 0;
    }
    if (strcmp(key, "output_mode") == 0) {
        if (seen->output_mode) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'output_mode'");
            return -1;
        }
        if (strcmp(val, "stdout") == 0) {
            ch->output_mode = OUTPUT_MODE_STDOUT;
        } else if (strcmp(val, "stdout_files") == 0) {
            ch->output_mode = OUTPUT_MODE_STDOUT_FILES;
        } else {
            set_err(err_buf, err_buf_size, "Unknown 'output_mode' value '%s'", val);
            return -1;
        }
        seen->output_mode = true;
        return 0;
    }
    if (strcmp(key, "file_check_count") == 0) {
        if (seen->file_check_count) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'file_check_count'");
            return -1;
        }
        if (parse_strict_int(val, 0, LABCHECK_MAX_FILE_CHECKS, &ch->file_check_count) != 0) {
            set_err(err_buf, err_buf_size, "Invalid 'file_check_count' value '%s'", val);
            return -1;
        }
        seen->file_check_count = true;
        return 0;
    }
    if (strcmp(key, "source_status") == 0) {
        if (seen->source_status) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key 'source_status'");
            return -1;
        }
        if (strcmp(val, "professor_supplied") == 0) {
            ch->source_status = SOURCE_PROFESSOR_SUPPLIED;
        } else if (strcmp(val, "repaired") == 0) {
            ch->source_status = SOURCE_REPAIRED;
        } else if (strcmp(val, "generated") == 0) {
            ch->source_status = SOURCE_GENERATED;
        } else {
            set_err(err_buf, err_buf_size, "Unknown 'source_status' value '%s'", val);
            return -1;
        }
        seen->source_status = true;
        return 0;
    }
    if (strncmp(key, "file_check_", 11) == 0) {
        int idx = 0;

        if (strlen(key) != 13 || parse_two_digits(key + 11, &idx) != 0 ||
            idx < 1 || idx > LABCHECK_MAX_FILE_CHECKS) {
            set_err(err_buf, err_buf_size, "Invalid file check key '%s'", key);
            return -1;
        }
        if (seen->file_checks[idx - 1]) {
            set_err(err_buf, err_buf_size, "Duplicate meta.cfg key '%s'", key);
            return -1;
        }
        if (!challenge_is_safe_rel_path(val)) {
            set_err(err_buf, err_buf_size, "Unsafe path in '%s': '%s'", key, val);
            return -1;
        }
        memcpy(ch->file_checks[idx - 1], val, strlen(val) + 1);
        seen->file_checks[idx - 1] = true;
        return 0;
    }

    /* Unknown key: reject duplicates, emit non-fatal stderr warning otherwise. */
    for (int i = 0; i < *unknown_count; i++) {
        if (strcmp(unknown_keys[i], key) == 0) {
            set_err(err_buf, err_buf_size, "Duplicate unknown meta.cfg key '%s'", key);
            return -1;
        }
    }
    if (*unknown_count < MAX_UNKNOWN_KEYS) {
        size_t klen = strlen(key);
        memcpy(unknown_keys[*unknown_count], key, klen + 1);
        (*unknown_count)++;
    }
    fprintf(stderr, "LabCheck warning: ignoring unknown meta.cfg key '%s' in %s\n",
            key, bundle_dir);
    return 0;
}

static int parse_meta_cfg(const char *bundle_dir,
                          Challenge *ch,
                          SeenMetaKeys *seen,
                          char *err_buf,
                          size_t err_buf_size)
{
    char meta_path[LABCHECK_PATH_MAX];
    int fd;
    FILE *fp;
    char line[LABCHECK_CFG_LINE_MAX];
    char unknown_keys[MAX_UNKNOWN_KEYS][LABCHECK_CFG_LINE_MAX];
    int unknown_count = 0;
    int line_no = 0;

    if (verify_bundle_subpath(bundle_dir, "meta.cfg", false, meta_path, sizeof(meta_path),
                              err_buf, err_buf_size) != 0) {
        return -1;
    }

    fd = open_verified_regular_readonly(meta_path, NULL, err_buf, err_buf_size);
    if (fd < 0) {
        return -1;
    }
    fp = fdopen(fd, "r");
    if (fp == NULL) {
        set_err(err_buf, err_buf_size, "fdopen failed for meta.cfg: %s", strerror(errno));
        close(fd);
        return -1;
    }

    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        char *trimmed;
        char *eq;
        char *key;
        char *val;

        line_no++;
        if (strchr(line, '\n') == NULL) {
            int next_ch = fgetc(fp);
            if (next_ch != EOF) {
                while (next_ch != '\n' && next_ch != EOF) {
                    next_ch = fgetc(fp);
                }
                set_err(err_buf, err_buf_size,
                        "meta.cfg line %d exceeds maximum length (%d)",
                        line_no, LABCHECK_CFG_LINE_MAX - 1);
                fclose(fp);
                return -1;
            }
            if (ferror(fp)) {
                set_err(err_buf, err_buf_size, "Read error in meta.cfg");
                fclose(fp);
                return -1;
            }
        }

        trimmed = trim_ascii(line);
        if (trimmed[0] == '\0' || trimmed[0] == '#') {
            continue;
        }

        eq = strchr(trimmed, '=');
        if (eq == NULL) {
            set_err(err_buf, err_buf_size, "Malformed meta.cfg line %d (missing '=')", line_no);
            fclose(fp);
            return -1;
        }

        *eq = '\0';
        key = trim_ascii(trimmed);
        val = trim_ascii(eq + 1);
        if (key[0] == '\0') {
            set_err(err_buf, err_buf_size, "Empty key on meta.cfg line %d", line_no);
            fclose(fp);
            return -1;
        }

        if (apply_meta_key(ch, seen, unknown_keys, &unknown_count,
                           bundle_dir, key, val, err_buf, err_buf_size) != 0) {
            fclose(fp);
            return -1;
        }
    }

    if (ferror(fp)) {
        set_err(err_buf, err_buf_size, "I/O error while reading meta.cfg");
        fclose(fp);
        return -1;
    }
    fclose(fp);

    if (!seen->id || !seen->experiment || !seen->question || !seen->title ||
        !seen->marks || !seen->comparator || !seen->test_count || !seen->sample_count ||
        !seen->timeout_ms || !seen->memory_limit_mb || !seen->output_limit_bytes ||
        !seen->max_open_fds || !seen->reference_solution || !seen->input_mode ||
        !seen->output_mode || !seen->file_check_count || !seen->source_status) {
        set_err(err_buf, err_buf_size, "Missing required key(s) in meta.cfg");
        return -1;
    }

    if (ch->comparator == COMP_FLOAT_TOL && !seen->float_tolerance) {
        set_err(err_buf, err_buf_size, "comparator=float_tol requires 'float_tolerance'");
        return -1;
    }

    if (ch->output_mode == OUTPUT_MODE_STDOUT) {
        if (ch->file_check_count != 0) {
            set_err(err_buf, err_buf_size, "output_mode=stdout requires file_check_count=0");
            return -1;
        }
        for (int i = 0; i < LABCHECK_MAX_FILE_CHECKS; i++) {
            if (seen->file_checks[i]) {
                set_err(err_buf, err_buf_size,
                        "file_check_%02d is not allowed when output_mode=stdout", i + 1);
                return -1;
            }
        }
    } else {
        if (ch->file_check_count < 1) {
            set_err(err_buf, err_buf_size,
                    "output_mode=stdout_files requires file_check_count >= 1");
            return -1;
        }
        for (int i = 0; i < LABCHECK_MAX_FILE_CHECKS; i++) {
            bool expected = (i < ch->file_check_count);
            if (expected && !seen->file_checks[i]) {
                set_err(err_buf, err_buf_size, "Missing file_check_%02d in meta.cfg", i + 1);
                return -1;
            }
            if (!expected && seen->file_checks[i]) {
                set_err(err_buf, err_buf_size,
                        "Unexpected file_check_%02d beyond file_check_count=%d",
                        i + 1, ch->file_check_count);
                return -1;
            }
        }
    }

    return 0;
}

static int compare_discovered_bundles(const void *a, const void *b)
{
    const DiscoveredBundle *da = (const DiscoveredBundle *)a;
    const DiscoveredBundle *db = (const DiscoveredBundle *)b;

    if (da->exp_num != db->exp_num) {
        return (da->exp_num < db->exp_num) ? -1 : 1;
    }
    if (da->q_num != db->q_num) {
        return (da->q_num < db->q_num) ? -1 : 1;
    }
    return strcmp(da->rel_dir, db->rel_dir);
}

int challenge_load_bundle(const char *bundle_dir,
                          const char *rel_dir,
                          Challenge *out_challenge,
                          char *err_buf,
                          size_t err_buf_size)
{
    SeenMetaKeys seen;
    size_t bdir_len;

    if (bundle_dir == NULL || bundle_dir[0] == '\0' || out_challenge == NULL) {
        set_err(err_buf, err_buf_size, "Invalid arguments to challenge_load_bundle");
        return -1;
    }

    memset(out_challenge, 0, sizeof(*out_challenge));
    memset(&seen, 0, sizeof(seen));

    bdir_len = strlen(bundle_dir);
    if (bdir_len >= sizeof(out_challenge->bundle_dir)) {
        set_err(err_buf, err_buf_size, "bundle_dir exceeds LABCHECK_PATH_MAX");
        return -1;
    }
    memcpy(out_challenge->bundle_dir, bundle_dir, bdir_len + 1);

    if (rel_dir != NULL && rel_dir[0] != '\0') {
        size_t rlen = strlen(rel_dir);
        if (rlen >= sizeof(out_challenge->rel_dir)) {
            set_err(err_buf, err_buf_size, "rel_dir exceeds LABCHECK_REL_PATH_MAX");
            return -1;
        }
        memcpy(out_challenge->rel_dir, rel_dir, rlen + 1);
    }

    if (parse_meta_cfg(bundle_dir, out_challenge, &seen, err_buf, err_buf_size) != 0) {
        challenge_free(out_challenge);
        return -1;
    }

    if (read_bundle_text_file(bundle_dir, "problem.txt", &out_challenge->problem_text,
                              err_buf, err_buf_size) != 0) {
        challenge_free(out_challenge);
        return -1;
    }

    if (read_bundle_text_file(bundle_dir, "source_note.txt", &out_challenge->source_note,
                              err_buf, err_buf_size) != 0) {
        challenge_free(out_challenge);
        return -1;
    }

    if (join_path(out_challenge->reference_path, sizeof(out_challenge->reference_path),
                  out_challenge->bundle_dir, out_challenge->reference_rel_path) != 0) {
        set_err(err_buf, err_buf_size, "Resolved reference_path too long");
        challenge_free(out_challenge);
        return -1;
    }

    for (int i = 0; i < out_challenge->sample_count; i++) {
        char rel_in[LABCHECK_REL_PATH_MAX];
        char rel_out[LABCHECK_REL_PATH_MAX];
        ChallengeSample *s = &out_challenge->samples[i];

        s->index = i + 1;
        snprintf(rel_in, sizeof(rel_in), "samples/%02d.in", i + 1);
        snprintf(rel_out, sizeof(rel_out), "samples/%02d.out", i + 1);

        if (join_path(s->input_path, sizeof(s->input_path), out_challenge->bundle_dir, rel_in) != 0 ||
            join_path(s->expected_path, sizeof(s->expected_path), out_challenge->bundle_dir, rel_out) != 0) {
            set_err(err_buf, err_buf_size, "Sample path exceeds LABCHECK_PATH_MAX");
            challenge_free(out_challenge);
            return -1;
        }
        if (read_bundle_text_file(bundle_dir, rel_in, &s->input_text, err_buf, err_buf_size) != 0 ||
            read_bundle_text_file(bundle_dir, rel_out, &s->expected_text, err_buf, err_buf_size) != 0) {
            challenge_free(out_challenge);
            return -1;
        }
    }

    for (int i = 0; i < out_challenge->test_count; i++) {
        char rel_in[LABCHECK_REL_PATH_MAX];
        char rel_out[LABCHECK_REL_PATH_MAX];
        ChallengeTestCase *tc = &out_challenge->tests[i];

        tc->index = i + 1;
        snprintf(rel_in, sizeof(rel_in), "tests/%02d.in", i + 1);
        snprintf(rel_out, sizeof(rel_out), "tests/%02d.out", i + 1);

        if (join_path(tc->input_path, sizeof(tc->input_path), out_challenge->bundle_dir, rel_in) != 0 ||
            join_path(tc->expected_stdout_path, sizeof(tc->expected_stdout_path),
                      out_challenge->bundle_dir, rel_out) != 0) {
            set_err(err_buf, err_buf_size, "Test path exceeds LABCHECK_PATH_MAX");
            challenge_free(out_challenge);
            return -1;
        }

        if (out_challenge->output_mode == OUTPUT_MODE_STDOUT_FILES) {
            char rel_files[LABCHECK_REL_PATH_MAX];
            snprintf(rel_files, sizeof(rel_files), "tests/%02d.files", i + 1);
            if (join_path(tc->expected_files_dir, sizeof(tc->expected_files_dir),
                          out_challenge->bundle_dir, rel_files) != 0) {
                set_err(err_buf, err_buf_size, "Test files dir path exceeds LABCHECK_PATH_MAX");
                challenge_free(out_challenge);
                return -1;
            }
        }
    }

    if (challenge_validate_bundle(out_challenge, err_buf, err_buf_size) != 0) {
        challenge_free(out_challenge);
        return -1;
    }

    return 0;
}

int challenge_validate_bundle(const Challenge *challenge,
                              char *err_buf,
                              size_t err_buf_size)
{
    int id_exp = 0;
    int id_q = 0;
    int dir_exp = 0;
    int dir_q = 0;

    if (challenge == NULL) {
        set_err(err_buf, err_buf_size, "Challenge pointer is NULL");
        return -1;
    }
    if (challenge->experiment < 1 || challenge->experiment > LABCHECK_MAX_EXPERIMENTS) {
        set_err(err_buf, err_buf_size, "Invalid experiment number %d", challenge->experiment);
        return -1;
    }
    if (challenge->marks <= 0) {
        set_err(err_buf, err_buf_size, "Marks must be positive");
        return -1;
    }
    if (challenge->question[0] == '\0' || challenge->title[0] == '\0') {
        set_err(err_buf, err_buf_size, "Question and title must be non-empty");
        return -1;
    }
    if (parse_challenge_id(challenge->id, &id_exp, &id_q) != 0) {
        set_err(err_buf, err_buf_size, "Invalid challenge id format '%s'", challenge->id);
        return -1;
    }
    if (id_exp != challenge->experiment) {
        set_err(err_buf, err_buf_size, "Challenge id '%s' disagrees with experiment=%d",
                challenge->id, challenge->experiment);
        return -1;
    }
    if (extract_dir_ordinals(challenge->rel_dir, &dir_exp, &dir_q) == 0 ||
        extract_dir_ordinals(challenge->bundle_dir, &dir_exp, &dir_q) == 0) {
        if (dir_exp != challenge->experiment || dir_q != id_q) {
            set_err(err_buf, err_buf_size,
                    "Challenge id '%s' disagrees with directory experiment_%02d/Q%02d",
                    challenge->id, dir_exp, dir_q);
            return -1;
        }
    }

    if (challenge->comparator < COMP_EXACT || challenge->comparator > COMP_FLOAT_TOL) {
        set_err(err_buf, err_buf_size, "Invalid comparator enum");
        return -1;
    }
    if (challenge->comparator == COMP_FLOAT_TOL &&
        (!isfinite(challenge->float_tolerance) || challenge->float_tolerance <= 0.0)) {
        set_err(err_buf, err_buf_size, "float_tol requires finite positive float_tolerance");
        return -1;
    }
    if (challenge->input_mode != INPUT_MODE_STDIN) {
        set_err(err_buf, err_buf_size, "Unsupported input_mode");
        return -1;
    }
    if (challenge->output_mode != OUTPUT_MODE_STDOUT &&
        challenge->output_mode != OUTPUT_MODE_STDOUT_FILES) {
        set_err(err_buf, err_buf_size, "Invalid output_mode");
        return -1;
    }
    if (challenge->source_status < SOURCE_PROFESSOR_SUPPLIED ||
        challenge->source_status > SOURCE_GENERATED) {
        set_err(err_buf, err_buf_size, "Invalid source_status");
        return -1;
    }
    if (challenge->limits.timeout_ms <= 0 || challenge->limits.memory_limit_mb <= 0 ||
        challenge->limits.output_limit_bytes <= 0 || challenge->limits.max_open_fds <= 0) {
        set_err(err_buf, err_buf_size, "Resource limits must all be positive");
        return -1;
    }
    if (challenge->test_count < 1 || challenge->test_count > LABCHECK_MAX_TESTS) {
        set_err(err_buf, err_buf_size, "Invalid test_count %d", challenge->test_count);
        return -1;
    }
    if (challenge->sample_count < 0 || challenge->sample_count > LABCHECK_MAX_SAMPLES) {
        set_err(err_buf, err_buf_size, "Invalid sample_count %d", challenge->sample_count);
        return -1;
    }
    if (challenge->output_mode == OUTPUT_MODE_STDOUT && challenge->file_check_count != 0) {
        set_err(err_buf, err_buf_size, "stdout mode requires file_check_count == 0");
        return -1;
    }
    if (challenge->output_mode == OUTPUT_MODE_STDOUT_FILES &&
        (challenge->file_check_count < 1 || challenge->file_check_count > LABCHECK_MAX_FILE_CHECKS)) {
        set_err(err_buf, err_buf_size, "Invalid file_check_count %d for stdout_files",
                challenge->file_check_count);
        return -1;
    }

    if (verify_bundle_subpath(challenge->bundle_dir, "meta.cfg", false, NULL, 0,
                              err_buf, err_buf_size) != 0 ||
        verify_bundle_subpath(challenge->bundle_dir, "problem.txt", false, NULL, 0,
                              err_buf, err_buf_size) != 0 ||
        verify_bundle_subpath(challenge->bundle_dir, "source_note.txt", false, NULL, 0,
                              err_buf, err_buf_size) != 0 ||
        verify_bundle_subpath(challenge->bundle_dir, challenge->reference_rel_path, false,
                              NULL, 0, err_buf, err_buf_size) != 0) {
        return -1;
    }

    if (challenge->sample_count > 0) {
        if (verify_bundle_subpath(challenge->bundle_dir, "samples", true, NULL, 0,
                                  err_buf, err_buf_size) != 0) {
            return -1;
        }
        for (int i = 0; i < challenge->sample_count; i++) {
            char rel_in[LABCHECK_REL_PATH_MAX];
            char rel_out[LABCHECK_REL_PATH_MAX];
            snprintf(rel_in, sizeof(rel_in), "samples/%02d.in", i + 1);
            snprintf(rel_out, sizeof(rel_out), "samples/%02d.out", i + 1);
            if (verify_bundle_subpath(challenge->bundle_dir, rel_in, false, NULL, 0,
                                      err_buf, err_buf_size) != 0 ||
                verify_bundle_subpath(challenge->bundle_dir, rel_out, false, NULL, 0,
                                      err_buf, err_buf_size) != 0) {
                return -1;
            }
        }
    }

    if (verify_bundle_subpath(challenge->bundle_dir, "tests", true, NULL, 0,
                              err_buf, err_buf_size) != 0) {
        return -1;
    }
    for (int i = 0; i < challenge->test_count; i++) {
        char rel_in[LABCHECK_REL_PATH_MAX];
        char rel_out[LABCHECK_REL_PATH_MAX];
        snprintf(rel_in, sizeof(rel_in), "tests/%02d.in", i + 1);
        snprintf(rel_out, sizeof(rel_out), "tests/%02d.out", i + 1);
        if (verify_bundle_subpath(challenge->bundle_dir, rel_in, false, NULL, 0,
                                  err_buf, err_buf_size) != 0 ||
            verify_bundle_subpath(challenge->bundle_dir, rel_out, false, NULL, 0,
                                  err_buf, err_buf_size) != 0) {
            return -1;
        }

        if (challenge->output_mode == OUTPUT_MODE_STDOUT_FILES) {
            char rel_files_dir[LABCHECK_REL_PATH_MAX];
            snprintf(rel_files_dir, sizeof(rel_files_dir), "tests/%02d.files", i + 1);
            if (verify_bundle_subpath(challenge->bundle_dir, rel_files_dir, true, NULL, 0,
                                      err_buf, err_buf_size) != 0) {
                return -1;
            }
            for (int f = 0; f < challenge->file_check_count; f++) {
                char rel_file_path[LABCHECK_REL_PATH_MAX];
                int written;
                if (!challenge_is_safe_rel_path(challenge->file_checks[f])) {
                    set_err(err_buf, err_buf_size, "Unsafe file check path '%s'",
                            challenge->file_checks[f]);
                    return -1;
                }
                written = snprintf(rel_file_path, sizeof(rel_file_path), "%s/%s",
                                   rel_files_dir, challenge->file_checks[f]);
                if (written < 0 || (size_t)written >= sizeof(rel_file_path)) {
                    set_err(err_buf, err_buf_size, "Expected file path exceeds LABCHECK_REL_PATH_MAX");
                    return -1;
                }
                if (verify_bundle_subpath(challenge->bundle_dir, rel_file_path, false, NULL, 0,
                                          err_buf, err_buf_size) != 0) {
                    return -1;
                }
            }
        }
    }

    return 0;
}

int challenge_load_all(const char *challenges_root,
                       ChallengeList *out_list,
                       char *err_buf,
                       size_t err_buf_size)
{
    DIR *root_dir;
    struct dirent *exp_ent;
    DiscoveredBundle found[LABCHECK_MAX_CHALLENGES];
    size_t found_count = 0;

    if (challenges_root == NULL || challenges_root[0] == '\0' || out_list == NULL) {
        set_err(err_buf, err_buf_size, "Invalid arguments to challenge_load_all");
        return -1;
    }

    out_list->items = NULL;
    out_list->count = 0;

    root_dir = opendir(challenges_root);
    if (root_dir == NULL) {
        set_err(err_buf, err_buf_size, "Cannot open challenges root '%s': %s",
                challenges_root, strerror(errno));
        return -1;
    }

    while ((exp_ent = readdir(root_dir)) != NULL) {
        int exp_num = 0;
        char exp_path[LABCHECK_PATH_MAX];
        struct stat exp_st;
        DIR *exp_dir;
        struct dirent *q_ent;

        if (strcmp(exp_ent->d_name, ".") == 0 || strcmp(exp_ent->d_name, "..") == 0) {
            continue;
        }
        if (parse_experiment_dirname(exp_ent->d_name, &exp_num) != 0) {
            continue;
        }
        if (join_path(exp_path, sizeof(exp_path), challenges_root, exp_ent->d_name) != 0) {
            set_err(err_buf, err_buf_size, "Experiment path exceeds LABCHECK_PATH_MAX");
            closedir(root_dir);
            return -1;
        }
        if (lstat(exp_path, &exp_st) != 0 || S_ISLNK(exp_st.st_mode) || !S_ISDIR(exp_st.st_mode)) {
            set_err(err_buf, err_buf_size, "Experiment entry '%s' is not a valid directory",
                    exp_path);
            closedir(root_dir);
            return -1;
        }

        exp_dir = opendir(exp_path);
        if (exp_dir == NULL) {
            set_err(err_buf, err_buf_size, "Cannot open '%s': %s", exp_path, strerror(errno));
            closedir(root_dir);
            return -1;
        }

        while ((q_ent = readdir(exp_dir)) != NULL) {
            int q_num = 0;
            char q_path[LABCHECK_PATH_MAX];
            struct stat q_st;
            DiscoveredBundle *entry;

            if (strcmp(q_ent->d_name, ".") == 0 || strcmp(q_ent->d_name, "..") == 0) {
                continue;
            }
            if (parse_question_dirname(q_ent->d_name, &q_num) != 0) {
                continue;
            }
            if (join_path(q_path, sizeof(q_path), exp_path, q_ent->d_name) != 0) {
                set_err(err_buf, err_buf_size, "Question path exceeds LABCHECK_PATH_MAX");
                closedir(exp_dir);
                closedir(root_dir);
                return -1;
            }
            if (lstat(q_path, &q_st) != 0 || S_ISLNK(q_st.st_mode) || !S_ISDIR(q_st.st_mode)) {
                set_err(err_buf, err_buf_size, "Question entry '%s' is not a valid directory",
                        q_path);
                closedir(exp_dir);
                closedir(root_dir);
                return -1;
            }
            if (found_count >= LABCHECK_MAX_CHALLENGES) {
                set_err(err_buf, err_buf_size, "Challenge count exceeds LABCHECK_MAX_CHALLENGES (%d)",
                        LABCHECK_MAX_CHALLENGES);
                closedir(exp_dir);
                closedir(root_dir);
                return -1;
            }

            entry = &found[found_count];
            entry->exp_num = exp_num;
            entry->q_num = q_num;
            memcpy(entry->bundle_dir, q_path, strlen(q_path) + 1);
            if (snprintf(entry->rel_dir, sizeof(entry->rel_dir), "%s/%s",
                         exp_ent->d_name, q_ent->d_name) >= (int)sizeof(entry->rel_dir)) {
                set_err(err_buf, err_buf_size, "Relative challenge path exceeds LABCHECK_REL_PATH_MAX");
                closedir(exp_dir);
                closedir(root_dir);
                return -1;
            }
            found_count++;
        }
        closedir(exp_dir);
    }
    closedir(root_dir);

    if (found_count == 0) {
        return 0;
    }

    qsort(found, found_count, sizeof(found[0]), compare_discovered_bundles);

    out_list->items = calloc(found_count, sizeof(Challenge));
    if (out_list->items == NULL) {
        set_err(err_buf, err_buf_size, "Out of memory allocating ChallengeList");
        return -1;
    }
    out_list->count = found_count;

    for (size_t i = 0; i < found_count; i++) {
        if (challenge_load_bundle(found[i].bundle_dir, found[i].rel_dir,
                                  &out_list->items[i], err_buf, err_buf_size) != 0) {
            challenge_list_free(out_list);
            return -1;
        }
    }

    return 0;
}

void challenge_free(Challenge *challenge)
{
    if (challenge == NULL) {
        return;
    }
    free(challenge->problem_text);
    free(challenge->source_note);
    for (int i = 0; i < LABCHECK_MAX_SAMPLES; i++) {
        free(challenge->samples[i].input_text);
        free(challenge->samples[i].expected_text);
    }
    memset(challenge, 0, sizeof(*challenge));
}

void challenge_list_free(ChallengeList *list)
{
    if (list == NULL) {
        return;
    }
    if (list->items != NULL) {
        for (size_t i = 0; i < list->count; i++) {
            challenge_free(&list->items[i]);
        }
        free(list->items);
    }
    list->items = NULL;
    list->count = 0;
}
