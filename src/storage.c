#include "storage.h"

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

static void set_msg(char *buf, size_t buf_size, const char *fmt, ...)
{
    va_list ap;

    if (buf == NULL || buf_size == 0) {
        return;
    }
    va_start(ap, fmt);
    (void)vsnprintf(buf, buf_size, fmt, ap);
    va_end(ap);
}

static bool is_valid_challenge_id(const char *id)
{
    size_t len;

    if (id == NULL || id[0] == '\0') {
        return false;
    }
    len = strlen(id);
    if (len >= LABCHECK_ID_MAX) {
        return false;
    }
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)id[i];
        if (!isalnum(c) && c != '-' && c != '_') {
            return false;
        }
    }
    return true;
}

static bool is_safe_rel_path(const char *rel_path)
{
    size_t len;
    size_t seg_start = 0;

    if (rel_path == NULL || rel_path[0] == '\0') {
        return false;
    }
    len = strlen(rel_path);
    if (len >= LABCHECK_REL_PATH_MAX) {
        return false;
    }
    if (rel_path[0] == '/' || rel_path[len - 1U] == '/') {
        return false;
    }

    for (size_t i = 0; i <= len; i++) {
        unsigned char c = (unsigned char)rel_path[i];
        if (c != '\0' && (c < 0x20U || c == 0x7fU)) {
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
            if (seg_len == 2 && rel_path[seg_start] == '.' &&
                rel_path[seg_start + 1U] == '.') {
                return false;
            }
            seg_start = i + 1U;
        }
    }
    return true;
}

static bool has_control_chars(const char *s)
{
    if (s == NULL) {
        return true;
    }
    for (size_t i = 0; s[i] != '\0'; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x20U || c == 0x7fU) {
            return true;
        }
    }
    return false;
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
    has_slash = (blen > 0 && base[blen - 1U] == '/');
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

static int ensure_dir_no_symlink(const char *path,
                                 char *err_buf,
                                 size_t err_buf_size)
{
    struct stat st;

    if (lstat(path, &st) == 0) {
        if (S_ISLNK(st.st_mode)) {
            set_msg(err_buf, err_buf_size,
                    "Refusing symlink storage directory: %s", path);
            return -1;
        }
        if (!S_ISDIR(st.st_mode)) {
            set_msg(err_buf, err_buf_size,
                    "Storage path exists but is not a directory: %s", path);
            return -1;
        }
        return 0;
    }

    if (errno != ENOENT) {
        set_msg(err_buf, err_buf_size,
                "Failed to inspect storage directory '%s': %s",
                path, strerror(errno));
        return -1;
    }

    if (mkdir(path, 0700) != 0) {
        if (errno == EEXIST) {
            if (lstat(path, &st) == 0 && !S_ISLNK(st.st_mode) && S_ISDIR(st.st_mode)) {
                return 0;
            }
        }
        set_msg(err_buf, err_buf_size,
                "Failed to create storage directory '%s': %s",
                path, strerror(errno));
        return -1;
    }
    return 0;
}

static const char *attempt_status_to_tsv_str(AttemptStatus status)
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
        default:
            return NULL;
    }
}

static int parse_attempt_status_str(const char *s, AttemptStatus *out_status)
{
    if (s == NULL || out_status == NULL) {
        return -1;
    }
    if (strcmp(s, "COMPILE_ERROR") == 0) {
        *out_status = ATTEMPT_COMPILE_ERROR;
        return 0;
    }
    if (strcmp(s, "ACCEPTED") == 0) {
        *out_status = ATTEMPT_ACCEPTED;
        return 0;
    }
    if (strcmp(s, "PARTIAL") == 0) {
        *out_status = ATTEMPT_PARTIAL;
        return 0;
    }
    if (strcmp(s, "FAILED") == 0) {
        *out_status = ATTEMPT_FAILED;
        return 0;
    }
    return -1;
}

static int parse_fixed_digits(const char *s, int count, int *out_val)
{
    int v = 0;

    for (int i = 0; i < count; i++) {
        if (!isdigit((unsigned char)s[i])) {
            return -1;
        }
        v = v * 10 + (s[i] - '0');
    }
    *out_val = v;
    return 0;
}

static bool is_leap_year(int year)
{
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

static int days_in_month(int year, int month)
{
    static const int days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (month < 1 || month > 12) {
        return 0;
    }
    if (month == 2 && is_leap_year(year)) {
        return 29;
    }
    return days[month - 1];
}

static int parse_utc_iso8601(const char *s, time_t *out_ts)
{
    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int min = 0;
    int sec = 0;
    int64_t y;
    int64_t era;
    int64_t yoe;
    int64_t doy;
    int64_t doe;
    int64_t days;
    int64_t total_sec;

    if (s == NULL || strlen(s) != 20U) {
        return -1;
    }
    if (s[4] != '-' || s[7] != '-' || s[10] != 'T' ||
        s[13] != ':' || s[16] != ':' || s[19] != 'Z') {
        return -1;
    }
    if (parse_fixed_digits(s + 0, 4, &year) != 0 ||
        parse_fixed_digits(s + 5, 2, &month) != 0 ||
        parse_fixed_digits(s + 8, 2, &day) != 0 ||
        parse_fixed_digits(s + 11, 2, &hour) != 0 ||
        parse_fixed_digits(s + 14, 2, &min) != 0 ||
        parse_fixed_digits(s + 17, 2, &sec) != 0) {
        return -1;
    }
    if (year < 1970 || month < 1 || month > 12 ||
        day < 1 || day > days_in_month(year, month) ||
        hour < 0 || hour > 23 || min < 0 || min > 59 || sec < 0 || sec > 59) {
        return -1;
    }

    y = (int64_t)year - ((month <= 2) ? 1 : 0);
    era = (y >= 0 ? y : y - 399) / 400;
    yoe = y - era * 400;
    doy = (153 * ((int64_t)month + (month > 2 ? -3 : 9)) + 2) / 5 + (int64_t)day - 1;
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    days = era * 146097 + doe - 719468;
    total_sec = days * 86400 + (int64_t)hour * 3600 + (int64_t)min * 60 + (int64_t)sec;
    if (total_sec < 0) {
        return -1;
    }
    *out_ts = (time_t)total_sec;
    return 0;
}

static int parse_strict_int(const char *s, int min_val, int max_val, int *out_val)
{
    char *end = NULL;
    long v;

    if (s == NULL || s[0] == '\0' || isspace((unsigned char)s[0])) {
        return -1;
    }
    errno = 0;
    v = strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0') {
        return -1;
    }
    if (v < (long)min_val || v > (long)max_val) {
        return -1;
    }
    *out_val = (int)v;
    return 0;
}

static int parse_strict_nonneg_double(const char *s, double max_val, double *out_val)
{
    char *end = NULL;
    const char *p = s;
    double v;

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
    v = strtod(s, &end);
    if (errno != 0 || end == s || *end != '\0') {
        return -1;
    }
    if (!isfinite(v) || v < 0.0 || v > max_val) {
        return -1;
    }
    *out_val = v;
    return 0;
}

static int write_all_fd(int fd, const void *buf, size_t len)
{
    const unsigned char *p = (const unsigned char *)buf;
    size_t remaining = len;

    while (remaining > 0) {
        ssize_t n = write(fd, p, remaining);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        p += (size_t)n;
        remaining -= (size_t)n;
    }
    return 0;
}

int storage_init_dirs(const char *user_data_dir,
                      char *err_buf,
                      size_t err_buf_size)
{
    char root_buf[LABCHECK_DIR_MAX];
    char sub_dir[LABCHECK_DIR_MAX + 32];
    char build_dir[LABCHECK_DIR_MAX + 32];

    if (err_buf != NULL && err_buf_size > 0) {
        err_buf[0] = '\0';
    }
    if (user_data_dir == NULL || user_data_dir[0] == '\0' ||
        has_control_chars(user_data_dir) ||
        strlen(user_data_dir) >= sizeof(root_buf)) {
        set_msg(err_buf, err_buf_size, "Invalid user_data_dir");
        return -1;
    }
    memcpy(root_buf, user_data_dir, strlen(user_data_dir) + 1U);

    if (ensure_dir_no_symlink(root_buf, err_buf, err_buf_size) != 0) {
        return -1;
    }
    if (join_two_paths(sub_dir, sizeof(sub_dir), root_buf, "submissions") != 0 ||
        join_two_paths(build_dir, sizeof(build_dir), root_buf, "build") != 0) {
        set_msg(err_buf, err_buf_size, "Storage directory path overflow");
        return -1;
    }
    if (ensure_dir_no_symlink(sub_dir, err_buf, err_buf_size) != 0 ||
        ensure_dir_no_symlink(build_dir, err_buf, err_buf_size) != 0) {
        return -1;
    }
    return 0;
}

int storage_build_submission_path(const char *user_data_dir,
                                  const char *challenge_id,
                                  char *out_abs_path,
                                  size_t abs_path_size,
                                  char *out_rel_path,
                                  size_t rel_path_size)
{
    char root_buf[LABCHECK_DIR_MAX];
    char id_buf[LABCHECK_ID_MAX];
    char abs_tmp[LABCHECK_DIR_MAX + LABCHECK_ID_MAX + 32];
    char rel_tmp[LABCHECK_ID_MAX + 32];
    int n_abs;
    int n_rel;
    size_t root_len;

    if (user_data_dir == NULL || user_data_dir[0] == '\0' ||
        has_control_chars(user_data_dir) ||
        strlen(user_data_dir) >= sizeof(root_buf)) {
        return -1;
    }
    if (!is_valid_challenge_id(challenge_id) || out_abs_path == NULL || abs_path_size == 0) {
        return -1;
    }
    if (out_rel_path != NULL && rel_path_size == 0) {
        return -1;
    }

    memcpy(root_buf, user_data_dir, strlen(user_data_dir) + 1U);
    memcpy(id_buf, challenge_id, strlen(challenge_id) + 1U);

    root_len = strlen(root_buf);
    if (root_len > 0 && root_buf[root_len - 1U] == '/') {
        n_abs = snprintf(abs_tmp, sizeof(abs_tmp), "%ssubmissions/%s.c", root_buf, id_buf);
    } else {
        n_abs = snprintf(abs_tmp, sizeof(abs_tmp), "%s/submissions/%s.c", root_buf, id_buf);
    }
    if (n_abs < 0 || (size_t)n_abs >= sizeof(abs_tmp) ||
        (size_t)n_abs >= LABCHECK_PATH_MAX || (size_t)n_abs >= abs_path_size) {
        return -1;
    }

    n_rel = snprintf(rel_tmp, sizeof(rel_tmp), "submissions/%s.c", id_buf);
    if (n_rel < 0 || (size_t)n_rel >= sizeof(rel_tmp) ||
        (size_t)n_rel >= LABCHECK_REL_PATH_MAX) {
        return -1;
    }
    if (out_rel_path != NULL) {
        if ((size_t)n_rel >= rel_path_size) {
            return -1;
        }
        memcpy(out_rel_path, rel_tmp, (size_t)n_rel + 1U);
    }

    memcpy(out_abs_path, abs_tmp, (size_t)n_abs + 1U);
    return 0;
}

int storage_build_binary_path(const char *user_data_dir,
                              const char *challenge_id,
                              char *out_abs_path,
                              size_t abs_path_size)
{
    char root_buf[LABCHECK_DIR_MAX];
    char id_buf[LABCHECK_ID_MAX];
    char abs_tmp[LABCHECK_DIR_MAX + LABCHECK_ID_MAX + 32];
    int n_abs;
    size_t root_len;

    if (user_data_dir == NULL || user_data_dir[0] == '\0' ||
        has_control_chars(user_data_dir) ||
        strlen(user_data_dir) >= sizeof(root_buf)) {
        return -1;
    }
    if (!is_valid_challenge_id(challenge_id) || out_abs_path == NULL || abs_path_size == 0) {
        return -1;
    }

    memcpy(root_buf, user_data_dir, strlen(user_data_dir) + 1U);
    memcpy(id_buf, challenge_id, strlen(challenge_id) + 1U);

    root_len = strlen(root_buf);
    if (root_len > 0 && root_buf[root_len - 1U] == '/') {
        n_abs = snprintf(abs_tmp, sizeof(abs_tmp), "%sbuild/%s", root_buf, id_buf);
    } else {
        n_abs = snprintf(abs_tmp, sizeof(abs_tmp), "%s/build/%s", root_buf, id_buf);
    }
    if (n_abs < 0 || (size_t)n_abs >= sizeof(abs_tmp) ||
        (size_t)n_abs >= LABCHECK_PATH_MAX || (size_t)n_abs >= abs_path_size) {
        return -1;
    }

    memcpy(out_abs_path, abs_tmp, (size_t)n_abs + 1U);
    return 0;
}

int storage_append_attempt(const char *attempts_tsv_path,
                           const AttemptRecord *record,
                           char *err_buf,
                           size_t err_buf_size)
{
    const char *status_str;
    struct tm tm_utc;
    char ts_buf[32];
    char line[LABCHECK_TSV_LINE_MAX];
    double marks;
    int written;
    struct stat lst;
    struct stat fst;
    int fd;

    if (err_buf != NULL && err_buf_size > 0) {
        err_buf[0] = '\0';
    }
    if (attempts_tsv_path == NULL || attempts_tsv_path[0] == '\0' ||
        has_control_chars(attempts_tsv_path) ||
        strlen(attempts_tsv_path) >= LABCHECK_PATH_MAX || record == NULL) {
        set_msg(err_buf, err_buf_size, "Invalid storage append arguments");
        return -1;
    }

    if (!is_valid_challenge_id(record->challenge_id)) {
        set_msg(err_buf, err_buf_size, "Invalid challenge_id in attempt record");
        return -1;
    }
    if (record->attempt_no < 1 || record->timestamp < 0) {
        set_msg(err_buf, err_buf_size, "Invalid attempt_no or timestamp");
        return -1;
    }

    status_str = attempt_status_to_tsv_str(record->status);
    if (status_str == NULL) {
        set_msg(err_buf, err_buf_size,
                "Refusing to persist non-student or invalid attempt status");
        return -1;
    }

    if (record->total_tests < 1 || record->passed_tests < 0 ||
        record->passed_tests > record->total_tests || record->max_marks < 1 ||
        !isfinite(record->earned_marks) || record->earned_marks < 0.0 ||
        record->earned_marks > (double)record->max_marks) {
        set_msg(err_buf, err_buf_size, "Invalid test counts or marks in attempt record");
        return -1;
    }
    if (record->status == ATTEMPT_COMPILE_ERROR &&
        (record->passed_tests != 0 || record->earned_marks != 0.0)) {
        set_msg(err_buf, err_buf_size,
                "Compile error attempt must have zero passed tests and zero marks");
        return -1;
    }
    if (!is_safe_rel_path(record->source_rel_path)) {
        set_msg(err_buf, err_buf_size, "Invalid relative source_rel_path");
        return -1;
    }

    if (gmtime_r(&record->timestamp, &tm_utc) == NULL) {
        set_msg(err_buf, err_buf_size, "Failed to convert timestamp to UTC");
        return -1;
    }
    if (tm_utc.tm_year + 1900 < 1970) {
        set_msg(err_buf, err_buf_size, "Timestamp year before 1970 unsupported");
        return -1;
    }
    written = snprintf(ts_buf, sizeof(ts_buf), "%04d-%02d-%02dT%02d:%02d:%02dZ",
                       tm_utc.tm_year + 1900, tm_utc.tm_mon + 1, tm_utc.tm_mday,
                       tm_utc.tm_hour, tm_utc.tm_min, tm_utc.tm_sec);
    if (written != 20) {
        set_msg(err_buf, err_buf_size, "Failed to format UTC timestamp");
        return -1;
    }

    marks = (record->earned_marks == 0.0) ? 0.0 : record->earned_marks;
    written = snprintf(line, sizeof(line),
                       "%s\t%s\t%d\t%s\t%d\t%d\t%.2f\t%d\t%s\n",
                       ts_buf,
                       record->challenge_id,
                       record->attempt_no,
                       status_str,
                       record->passed_tests,
                       record->total_tests,
                       marks,
                       record->max_marks,
                       record->source_rel_path);
    if (written <= 0 || (size_t)written >= sizeof(line)) {
        set_msg(err_buf, err_buf_size, "Attempt TSV record exceeds maximum line length");
        return -1;
    }

    if (lstat(attempts_tsv_path, &lst) == 0) {
        if (!S_ISREG(lst.st_mode)) {
            set_msg(err_buf, err_buf_size,
                    "Refusing non-regular or symlink attempts.tsv");
            return -1;
        }
    } else if (errno != ENOENT) {
        set_msg(err_buf, err_buf_size,
                "Failed to inspect attempts.tsv: %s", strerror(errno));
        return -1;
    }

    fd = open(attempts_tsv_path, O_WRONLY | O_CREAT | O_APPEND | O_NOFOLLOW, 0600);
    if (fd < 0) {
        set_msg(err_buf, err_buf_size,
                "Failed to open attempts.tsv for append: %s", strerror(errno));
        return -1;
    }
    if (fstat(fd, &fst) != 0 || !S_ISREG(fst.st_mode)) {
        (void)close(fd);
        set_msg(err_buf, err_buf_size, "Opened attempts.tsv is not a regular file");
        return -1;
    }
    if (write_all_fd(fd, line, (size_t)written) != 0) {
        int saved = errno;
        (void)close(fd);
        set_msg(err_buf, err_buf_size,
                "Failed to write to attempts.tsv: %s", strerror(saved));
        return -1;
    }
    if (close(fd) != 0) {
        set_msg(err_buf, err_buf_size,
                "Failed to close attempts.tsv: %s", strerror(errno));
        return -1;
    }
    return 0;
}

static int parse_tsv_record(char *line, AttemptRecord *out_rec)
{
    char *fields[9];
    size_t len = strlen(line);
    size_t field_idx = 0;
    char *cur = line;

    if (len > 0 && line[len - 1U] == '\n') {
        line[--len] = '\0';
    }
    if (len == 0) {
        return -1;
    }

    for (size_t i = 0; i <= len; i++) {
        if (i == len || line[i] == '\t') {
            if (field_idx >= 9U) {
                return -1;
            }
            line[i] = '\0';
            fields[field_idx++] = cur;
            cur = line + i + 1U;
        } else if ((unsigned char)line[i] < 0x20U || (unsigned char)line[i] == 0x7fU) {
            return -1;
        }
    }
    if (field_idx != 9U) {
        return -1;
    }
    for (int f = 0; f < 9; f++) {
        if (fields[f][0] == '\0') {
            return -1;
        }
    }

    memset(out_rec, 0, sizeof(*out_rec));

    if (parse_utc_iso8601(fields[0], &out_rec->timestamp) != 0) {
        return -1;
    }
    if (!is_valid_challenge_id(fields[1])) {
        return -1;
    }
    memcpy(out_rec->challenge_id, fields[1], strlen(fields[1]) + 1U);

    if (parse_strict_int(fields[2], 1, 1000000000, &out_rec->attempt_no) != 0) {
        return -1;
    }
    if (parse_attempt_status_str(fields[3], &out_rec->status) != 0) {
        return -1;
    }
    if (parse_strict_int(fields[5], 1, 1000000, &out_rec->total_tests) != 0) {
        return -1;
    }
    if (parse_strict_int(fields[4], 0, out_rec->total_tests, &out_rec->passed_tests) != 0) {
        return -1;
    }
    if (parse_strict_int(fields[7], 1, 1000000, &out_rec->max_marks) != 0) {
        return -1;
    }
    if (parse_strict_nonneg_double(fields[6], (double)out_rec->max_marks,
                                   &out_rec->earned_marks) != 0) {
        return -1;
    }
    if (out_rec->status == ATTEMPT_COMPILE_ERROR &&
        (out_rec->passed_tests != 0 || out_rec->earned_marks != 0.0)) {
        return -1;
    }
    if (!is_safe_rel_path(fields[8])) {
        return -1;
    }
    memcpy(out_rec->source_rel_path, fields[8], strlen(fields[8]) + 1U);
    return 0;
}

static int find_or_add_progress_slot(ProgressSummary *summary,
                                     const char *challenge_id,
                                     size_t *out_idx)
{
    for (size_t i = 0; i < summary->count; i++) {
        if (strcmp(summary->items[i].challenge_id, challenge_id) == 0) {
            *out_idx = i;
            return 0;
        }
    }
    if (summary->count >= LABCHECK_MAX_CHALLENGES) {
        return -1;
    }
    *out_idx = summary->count;
    summary->count++;
    memset(&summary->items[*out_idx], 0, sizeof(summary->items[*out_idx]));
    memcpy(summary->items[*out_idx].challenge_id, challenge_id, strlen(challenge_id) + 1U);
    return 0;
}

int storage_load_progress(const char *attempts_tsv_path,
                          const ChallengeList *challenges,
                          ProgressSummary *out_summary,
                          char *warn_buf,
                          size_t warn_buf_size)
{
    struct stat lst;
    struct stat fst;
    int fd;
    FILE *fp;
    int max_attempt_nos[LABCHECK_MAX_CHALLENGES];
    char line[LABCHECK_TSV_LINE_MAX];

    (void)challenges;

    if (warn_buf != NULL && warn_buf_size > 0) {
        warn_buf[0] = '\0';
    }
    if (out_summary == NULL) {
        return -1;
    }
    memset(out_summary, 0, sizeof(*out_summary));
    for (int i = 0; i < LABCHECK_MAX_CHALLENGES; i++) {
        max_attempt_nos[i] = 0;
    }

    if (attempts_tsv_path == NULL || attempts_tsv_path[0] == '\0' ||
        has_control_chars(attempts_tsv_path) ||
        strlen(attempts_tsv_path) >= LABCHECK_PATH_MAX) {
        set_msg(warn_buf, warn_buf_size, "Invalid attempts_tsv_path");
        return -1;
    }

    if (lstat(attempts_tsv_path, &lst) != 0) {
        if (errno == ENOENT) {
            return 0;
        }
        set_msg(warn_buf, warn_buf_size,
                "Failed to inspect attempts.tsv: %s", strerror(errno));
        return -1;
    }
    if (!S_ISREG(lst.st_mode)) {
        set_msg(warn_buf, warn_buf_size,
                "Refusing symlink or non-regular attempts.tsv");
        return -1;
    }

    fd = open(attempts_tsv_path, O_RDONLY | O_NOFOLLOW);
    if (fd < 0) {
        set_msg(warn_buf, warn_buf_size,
                "Failed to open attempts.tsv: %s", strerror(errno));
        return -1;
    }
    if (fstat(fd, &fst) != 0 || !S_ISREG(fst.st_mode) ||
        fst.st_dev != lst.st_dev || fst.st_ino != lst.st_ino) {
        (void)close(fd);
        set_msg(warn_buf, warn_buf_size,
                "attempts.tsv changed or is not a regular file");
        return -1;
    }

    fp = fdopen(fd, "r");
    if (fp == NULL) {
        (void)close(fd);
        set_msg(warn_buf, warn_buf_size, "fdopen failed for attempts.tsv");
        return -1;
    }

    while (fgets(line, sizeof(line), fp) != NULL) {
        size_t len = strlen(line);
        AttemptRecord rec;
        size_t slot = 0;
        ChallengeProgress *cp;

        if (len == sizeof(line) - 1U && line[len - 1U] != '\n') {
            int ch;
            while ((ch = fgetc(fp)) != EOF && ch != '\n') {
            }
            out_summary->skipped_corrupt_lines++;
            continue;
        }

        if (parse_tsv_record(line, &rec) != 0) {
            out_summary->skipped_corrupt_lines++;
            continue;
        }

        if (find_or_add_progress_slot(out_summary, rec.challenge_id, &slot) != 0) {
            (void)fclose(fp);
            set_msg(warn_buf, warn_buf_size,
                    "Too many distinct challenges in attempts.tsv (max %d)",
                    LABCHECK_MAX_CHALLENGES);
            return -1;
        }

        cp = &out_summary->items[slot];
        cp->attempt_count++;
        if (rec.status == ATTEMPT_ACCEPTED) {
            cp->ever_accepted = true;
        }
        if (cp->attempt_count == 1 || rec.earned_marks > cp->best_marks) {
            cp->best_marks = rec.earned_marks;
        }
        if (!cp->has_latest || rec.attempt_no >= max_attempt_nos[slot]) {
            max_attempt_nos[slot] = rec.attempt_no;
            cp->has_latest = true;
            cp->latest_status = rec.status;
            cp->latest_marks = rec.earned_marks;
            cp->latest_passed_tests = rec.passed_tests;
            cp->latest_total_tests = rec.total_tests;
            cp->latest_timestamp = rec.timestamp;
        }
    }

    if (ferror(fp)) {
        (void)fclose(fp);
        set_msg(warn_buf, warn_buf_size, "Read error while parsing attempts.tsv");
        return -1;
    }
    if (fclose(fp) != 0) {
        set_msg(warn_buf, warn_buf_size, "Failed to close attempts.tsv");
        return -1;
    }

    if (out_summary->skipped_corrupt_lines > 0) {
        if (warn_buf != NULL && warn_buf_size > 0) {
            set_msg(warn_buf, warn_buf_size,
                    "Skipped %d malformed line(s) in attempts.tsv",
                    out_summary->skipped_corrupt_lines);
        } else {
            fprintf(stderr,
                    "LabCheck warning: skipped %d malformed line(s) in %s\n",
                    out_summary->skipped_corrupt_lines, attempts_tsv_path);
        }
    }
    return 0;
}

const ChallengeProgress *storage_find_progress(const ProgressSummary *summary,
                                               const char *challenge_id)
{
    if (summary == NULL || challenge_id == NULL || challenge_id[0] == '\0') {
        return NULL;
    }
    for (size_t i = 0; i < summary->count && i < LABCHECK_MAX_CHALLENGES; i++) {
        if (strcmp(summary->items[i].challenge_id, challenge_id) == 0) {
            return &summary->items[i];
        }
    }
    return NULL;
}

int storage_next_attempt_no(const ProgressSummary *summary,
                            const char *challenge_id)
{
    const ChallengeProgress *cp = storage_find_progress(summary, challenge_id);
    if (cp == NULL || cp->attempt_count <= 0) {
        return 1;
    }
    return cp->attempt_count + 1;
}
