#include "challenge.h"
#include "common.h"
#include "compiler.h"
#include "evaluator.h"
#include "process_runner.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define WORKER_MAX_JSON_INPUT (8U * 1024U * 1024U)
#define WORKER_MAX_EXPECTED_BYTES (1024U * 1024U)

/* ---------------- Base64 encode / decode ---------------- */

static const char B64_TABLE[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static char *b64_encode(const unsigned char *data, size_t len)
{
    size_t out_len;
    char *out;
    size_t i = 0;
    size_t j = 0;

    if (len == 0) {
        out = malloc(1U);
        if (out != NULL) {
            out[0] = '\0';
        }
        return out;
    }
    if (data == NULL) {
        return NULL;
    }
    if (len > (SIZE_MAX - 3U) / 4U * 3U) {
        return NULL;
    }
    out_len = ((len + 2U) / 3U) * 4U;
    out = malloc(out_len + 1U);
    if (out == NULL) {
        return NULL;
    }

    while (i < len) {
        uint32_t a = data[i++];
        uint32_t b = (i < len) ? data[i++] : 0U;
        uint32_t c = (i < len) ? data[i++] : 0U;
        uint32_t triple = (a << 16) | (b << 8) | c;
        size_t rem = len - (i - ((i <= len) ? 0U : 0U));
        (void)rem;

        out[j++] = B64_TABLE[(triple >> 18) & 0x3FU];
        out[j++] = B64_TABLE[(triple >> 12) & 0x3FU];
        out[j++] = B64_TABLE[(triple >> 6) & 0x3FU];
        out[j++] = B64_TABLE[triple & 0x3FU];
    }

    if ((len % 3U) == 1U) {
        out[out_len - 1U] = '=';
        out[out_len - 2U] = '=';
    } else if ((len % 3U) == 2U) {
        out[out_len - 1U] = '=';
    }
    out[out_len] = '\0';
    return out;
}

static int b64_val(unsigned char c)
{
    if (c >= 'A' && c <= 'Z') {
        return (int)(c - 'A');
    }
    if (c >= 'a' && c <= 'z') {
        return (int)(c - 'a' + 26);
    }
    if (c >= '0' && c <= '9') {
        return (int)(c - '0' + 52);
    }
    if (c == '+') {
        return 62;
    }
    if (c == '/') {
        return 63;
    }
    return -1;
}

static int b64_decode(const char *str, char **out_buf, size_t *out_len)
{
    size_t len;
    size_t pad = 0;
    size_t decoded_len;
    unsigned char *buf;
    size_t i = 0;
    size_t j = 0;

    if (str == NULL || out_buf == NULL || out_len == NULL) {
        return -1;
    }
    len = strlen(str);
    if (len == 0) {
        buf = malloc(1U);
        if (buf == NULL) {
            return -1;
        }
        buf[0] = '\0';
        *out_buf = (char *)buf;
        *out_len = 0;
        return 0;
    }
    if ((len % 4U) != 0U) {
        return -1;
    }
    if (str[len - 1U] == '=') {
        pad++;
    }
    if (str[len - 2U] == '=') {
        pad++;
    }
    decoded_len = (len / 4U) * 3U - pad;
    buf = malloc(decoded_len + 1U);
    if (buf == NULL) {
        return -1;
    }

    while (i < len) {
        int v0 = b64_val((unsigned char)str[i]);
        int v1 = b64_val((unsigned char)str[i + 1U]);
        int v2 = (str[i + 2U] == '=') ? 0 : b64_val((unsigned char)str[i + 2U]);
        int v3 = (str[i + 3U] == '=') ? 0 : b64_val((unsigned char)str[i + 3U]);

        if (v0 < 0 || v1 < 0 || v2 < 0 || v3 < 0) {
            free(buf);
            return -1;
        }
        if (str[i + 2U] == '=' && str[i + 3U] != '=') {
            free(buf);
            return -1;
        }
        if ((str[i + 2U] == '=' || str[i + 3U] == '=') && (i + 4U) != len) {
            free(buf);
            return -1;
        }

        {
            uint32_t triple = ((uint32_t)v0 << 18) | ((uint32_t)v1 << 12) |
                              ((uint32_t)v2 << 6) | (uint32_t)v3;
            if (j < decoded_len) {
                buf[j++] = (unsigned char)((triple >> 16) & 0xFFU);
            }
            if (j < decoded_len) {
                buf[j++] = (unsigned char)((triple >> 8) & 0xFFU);
            }
            if (j < decoded_len) {
                buf[j++] = (unsigned char)(triple & 0xFFU);
            }
        }
        i += 4U;
    }

    buf[decoded_len] = '\0';
    *out_buf = (char *)buf;
    *out_len = decoded_len;
    return 0;
}

/* ---------------- JSON output helpers ---------------- */

static void print_json_str(FILE *fp, const char *s)
{
    fputc('"', fp);
    if (s != NULL) {
        for (const unsigned char *p = (const unsigned char *)s; *p != '\0'; p++) {
            unsigned char ch = *p;
            switch (ch) {
                case '"':
                    fputs("\\\"", fp);
                    break;
                case '\\':
                    fputs("\\\\", fp);
                    break;
                case '\b':
                    fputs("\\b", fp);
                    break;
                case '\f':
                    fputs("\\f", fp);
                    break;
                case '\n':
                    fputs("\\n", fp);
                    break;
                case '\r':
                    fputs("\\r", fp);
                    break;
                case '\t':
                    fputs("\\t", fp);
                    break;
                default:
                    if (ch < 0x20U || ch == 0x7FU) {
                        fprintf(fp, "\\u%04x", (unsigned int)ch);
                    } else {
                        fputc((int)ch, fp);
                    }
                    break;
            }
        }
    }
    fputc('"', fp);
}

static void print_json_b64_field(FILE *fp, const char *key, const char *data, size_t len)
{
    char *enc = b64_encode((const unsigned char *)data, len);
    fprintf(fp, "\"%s\":", key);
    if (enc == NULL) {
        fputs("\"\"", fp);
    } else {
        print_json_str(fp, enc);
        free(enc);
    }
}

static void emit_compile_json(FILE *fp, const CompileResult *cres)
{
    const char *diag = (cres->diagnostics != NULL) ? cres->diagnostics : "";
    size_t diag_len = (cres->diagnostics != NULL) ? cres->diagnostics_len : 0U;

    fputs("{\"compiled_ok\":", fp);
    fputs(cres->compiled_ok ? "true" : "false", fp);
    fputs(",\"timed_out\":", fp);
    fputs(cres->timed_out ? "true" : "false", fp);
    fputs(",\"infra_error\":", fp);
    fputs(cres->infra_error ? "true" : "false", fp);
    fprintf(fp, ",\"exit_code\":%d", cres->exit_code);
    fprintf(fp, ",\"term_signal\":%d", cres->term_signal);
    fprintf(fp, ",\"elapsed_ms\":%ld", cres->elapsed_ms);
    fputs(",\"diagnostics_truncated\":", fp);
    fputs(cres->diagnostics_truncated ? "true" : "false", fp);
    fputc(',', fp);
    print_json_b64_field(fp, "diagnostics_b64", diag, diag_len);
    fputc('}', fp);
}

static void emit_run_json(FILE *fp, int test_index, const ProcessRunResult *rres)
{
    fputs("{", fp);
    if (test_index > 0) {
        fprintf(fp, "\"test_index\":%d,", test_index);
    }
    fputs("\"infra_error\":", fp);
    fputs(rres->infra_error ? "true" : "false", fp);
    fputs(",\"timed_out\":", fp);
    fputs(rres->timed_out ? "true" : "false", fp);
    fputs(",\"output_limit_exceeded\":", fp);
    fputs(rres->output_limit_exceeded ? "true" : "false", fp);
    fputs(",\"exited_normally\":", fp);
    fputs(rres->exited_normally ? "true" : "false", fp);
    fprintf(fp, ",\"exit_code\":%d", rres->exit_code);
    fprintf(fp, ",\"term_signal\":%d", rres->term_signal);
    fprintf(fp, ",\"elapsed_ms\":%ld", rres->elapsed_ms);
    fputs(",\"stdout_truncated\":", fp);
    fputs(rres->stdout_truncated ? "true" : "false", fp);
    fputc(',', fp);
    print_json_b64_field(fp, "stdout_b64",
                         rres->stdout_data ? rres->stdout_data : "",
                         rres->stdout_len);
    fputs(",\"stderr_truncated\":", fp);
    fputs(rres->stderr_truncated ? "true" : "false", fp);
    fputc(',', fp);
    print_json_b64_field(fp, "stderr_b64",
                         rres->stderr_data ? rres->stderr_data : "",
                         rres->stderr_len);
    fputs(",\"artifacts\":[", fp);
    for (int i = 0; i < rres->artifact_count; i++) {
        const CapturedArtifact *art = &rres->artifacts[i];
        if (i > 0) {
            fputc(',', fp);
        }
        fputs("{\"rel_path\":", fp);
        print_json_str(fp, art->rel_path);
        fputs(",\"exists\":", fp);
        fputs(art->exists ? "true" : "false", fp);
        fputs(",\"is_regular_file\":", fp);
        fputs(art->is_regular_file ? "true" : "false", fp);
        fputs(",\"size_exceeded\":", fp);
        fputs(art->size_exceeded ? "true" : "false", fp);
        fprintf(fp, ",\"size_bytes\":%zu,", art->size_bytes);
        print_json_b64_field(fp, "data_b64",
                             art->data ? art->data : "",
                             art->data_len);
        fputc('}', fp);
    }
    fputs("]}", fp);
}

/* ---------------- File & integer parsing helpers ---------------- */

static int parse_int_arg(const char *s, int min_v, int max_v, int *out_v)
{
    char *end = NULL;
    long v;

    if (s == NULL || s[0] == '\0' || out_v == NULL) {
        return -1;
    }
    errno = 0;
    v = strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0' || v < min_v || v > max_v) {
        return -1;
    }
    *out_v = (int)v;
    return 0;
}

static int read_file_bounded(const char *path,
                             size_t max_bytes,
                             char **out_buf,
                             size_t *out_len)
{
    struct stat lst;
    struct stat fst;
    int fd;
    size_t cap;
    size_t total = 0;
    char *buf;

    if (path == NULL || path[0] == '\0' || out_buf == NULL || out_len == NULL) {
        return -1;
    }
    if (lstat(path, &lst) != 0 || !S_ISREG(lst.st_mode)) {
        return -1;
    }
    if ((uint64_t)lst.st_size > (uint64_t)max_bytes) {
        return -1;
    }
    fd = open(path, O_RDONLY | O_NOFOLLOW);
    if (fd < 0) {
        return -1;
    }
    if (fstat(fd, &fst) != 0 || !S_ISREG(fst.st_mode) ||
        fst.st_dev != lst.st_dev || fst.st_ino != lst.st_ino ||
        (uint64_t)fst.st_size > (uint64_t)max_bytes) {
        (void)close(fd);
        return -1;
    }
    cap = (size_t)fst.st_size;
    buf = malloc(cap + 1U);
    if (buf == NULL) {
        (void)close(fd);
        return -1;
    }
    while (total < cap) {
        ssize_t n = read(fd, buf + total, cap - total);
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
        total += (size_t)n;
    }
    (void)close(fd);
    buf[total] = '\0';
    *out_buf = buf;
    *out_len = total;
    return 0;
}

static int join_two_paths(char *dst, size_t dst_size, const char *base, const char *leaf)
{
    size_t blen;
    size_t llen;
    bool has_slash;

    if (dst == NULL || dst_size == 0 || base == NULL || leaf == NULL) {
        return -1;
    }
    blen = strlen(base);
    llen = strlen(leaf);
    has_slash = (blen > 0 && base[blen - 1U] == '/');
    if (blen + (has_slash ? 0U : 1U) + llen + 1U > dst_size) {
        return -1;
    }
    memcpy(dst, base, blen);
    if (!has_slash) {
        dst[blen++] = '/';
    }
    memcpy(dst + blen, leaf, llen + 1U);
    return 0;
}

/* ---------------- Gate D2 compile staging (compiler isolation) ----------------
 * When --compiler-uid is given, GCC (which parses attacker source) must
 * never run as the privileged worker: the source is copied into a
 * compiler-owned directory the compiler can traverse, GCC drops to the
 * compiler UID, and the verified binary is moved into a root-owned
 * directory (0755, file 0555 root) for the student runs. The compiler
 * therefore has no path visibility into /job (the student source is
 * copied, hidden inputs stay root-only), closing the #include/incbin
 * hidden-input exfiltration found in Gate D review (B1). */

typedef struct {
    bool active;
    char compile_dir[LABCHECK_PATH_MAX];
    char staged_source[LABCHECK_PATH_MAX];
    char compile_binary[LABCHECK_PATH_MAX];
    char bin_dir[LABCHECK_PATH_MAX];
    char final_binary[LABCHECK_PATH_MAX];
} CompileStaging;

static int staging_remove_tree(const char *path)
{
    struct stat st;
    DIR *dir;
    struct dirent *de;
    int rc = 0;

    if (lstat(path, &st) != 0) {
        return (errno == ENOENT) ? 0 : -1;
    }
    if (!S_ISDIR(st.st_mode)) {
        return unlink(path);
    }
    dir = opendir(path);
    if (dir == NULL) {
        return -1;
    }
    while ((de = readdir(dir)) != NULL) {
        char child[LABCHECK_PATH_MAX];

        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) {
            continue;
        }
        if (join_two_paths(child, sizeof(child), path, de->d_name) != 0 ||
            staging_remove_tree(child) != 0) {
            rc = -1;
        }
    }
    (void)closedir(dir);
    if (rmdir(path) != 0) {
        rc = -1;
    }
    return rc;
}

static int staging_copy_source(const char *src_path, const char *dst_path,
                               uid_t owner_uid, gid_t owner_gid)
{
    int in_fd = open(src_path, O_RDONLY | O_NOFOLLOW);
    int out_fd;
    char buf[8192];
    size_t total = 0;
    ssize_t n;

    if (in_fd < 0) {
        return -1;
    }
    out_fd = open(dst_path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (out_fd < 0) {
        (void)close(in_fd);
        return -1;
    }
    while ((n = read(in_fd, buf, sizeof(buf))) > 0) {
        ssize_t off = 0;

        total += (size_t)n;
        if (total > 1024U * 1024U) {
            (void)close(in_fd);
            (void)close(out_fd);
            (void)unlink(dst_path);
            return -1;
        }
        while (off < n) {
            ssize_t w = write(out_fd, buf + off, (size_t)(n - off));
            if (w < 0) {
                if (errno == EINTR) {
                    continue;
                }
                (void)close(in_fd);
                (void)close(out_fd);
                (void)unlink(dst_path);
                return -1;
            }
            off += w;
        }
    }
    (void)close(in_fd);
    /* chmod before chown: after fchown to the compiler UID the worker is
     * a non-owner and lacks CAP_FOWNER, so fchmod would fail EPERM
     * (verified live under gVisor). Chown preserves the 0400 mode. */
    if (n != 0 || fchmod(out_fd, 0400) != 0 ||
        fchown(out_fd, owner_uid, owner_gid) != 0 || close(out_fd) != 0) {
        (void)unlink(dst_path);
        return -1;
    }
    return 0;
    return 0;
}

static int staging_prepare(CompileStaging *st, const char *work_root,
                           const char *source_path, int compiler_uid, int compiler_gid)
{
    memset(st, 0, sizeof(*st));
    if (compiler_uid == 0) {
        return (compiler_gid == 0) ? 0 : -1;
    }
    if (compiler_gid == 0 || geteuid() != 0) {
        return -1;
    }
    if (join_two_paths(st->compile_dir, sizeof(st->compile_dir), work_root, "compile") != 0 ||
        join_two_paths(st->bin_dir, sizeof(st->bin_dir), work_root, "bin") != 0) {
        return -1;
    }
    if (mkdir(st->compile_dir, 0700) != 0 ||
        chown(st->compile_dir, (uid_t)compiler_uid, (gid_t)compiler_gid) != 0) {
        (void)rmdir(st->compile_dir);
        return -1;
    }
    if (join_two_paths(st->staged_source, sizeof(st->staged_source), st->compile_dir, "solution.c") != 0 ||
        join_two_paths(st->compile_binary, sizeof(st->compile_binary), st->compile_dir, "solution.bin") != 0 ||
        join_two_paths(st->final_binary, sizeof(st->final_binary), st->bin_dir, "solution.bin") != 0) {
        (void)staging_remove_tree(st->compile_dir);
        return -1;
    }
    if (staging_copy_source(source_path, st->staged_source,
                            (uid_t)compiler_uid, (gid_t)compiler_gid) != 0) {
        (void)staging_remove_tree(st->compile_dir);
        return -1;
    }
    st->active = true;
    return 0;
}

static int staging_finalize(CompileStaging *st)
{
    struct stat lst;

    if (!st->active) {
        return 0;
    }
    if (lstat(st->compile_binary, &lst) != 0 || !S_ISREG(lst.st_mode)) {
        return -1;
    }
    if (mkdir(st->bin_dir, 0755) != 0 && errno != EEXIST) {
        return -1;
    }
    if (chmod(st->bin_dir, 0755) != 0 ||
        rename(st->compile_binary, st->final_binary) != 0 ||
        chown(st->final_binary, 0, 0) != 0 ||
        chmod(st->final_binary, 0555) != 0) {
        return -1;
    }
    (void)staging_remove_tree(st->compile_dir);
    return 0;
}

static void staging_cleanup(CompileStaging *st)
{
    if (st->active) {
        (void)staging_remove_tree(st->compile_dir);
    }
}

/* ---------------- Mode 1: sandbox-run ---------------- */

static int run_mode_sandbox_run(int argc, char **argv)
{
    const char *source_path = NULL;
    const char *binary_path = NULL;
    const char *work_root = NULL;
    const char *stdin_path = NULL;
    const char *artifacts[LABCHECK_MAX_FILE_CHECKS];
    int artifact_count = 0;
    ResourceLimits limits;
    CompileRequest creq;
    CompileResult cres;
    ProcessRunRequest rreq;
    ProcessRunResult rres;
    int rc;
    int run_uid = 0;
    int run_gid = 0;
    int compiler_uid = 0;
    int compiler_gid = 0;
    CompileStaging staging;
    const char *effective_binary = binary_path;

    limits.timeout_ms = LABCHECK_DEFAULT_TIMEOUT_MS;
    limits.memory_limit_mb = LABCHECK_DEFAULT_MEM_LIMIT_MB;
    limits.output_limit_bytes = LABCHECK_DEFAULT_OUTPUT_LIMIT_BYTES;
    limits.max_open_fds = LABCHECK_DEFAULT_MAX_OPEN_FDS;

    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--source") == 0 && i + 1 < argc) {
            source_path = argv[++i];
        } else if (strcmp(argv[i], "--binary") == 0 && i + 1 < argc) {
            binary_path = argv[++i];
        } else if (strcmp(argv[i], "--work-root") == 0 && i + 1 < argc) {
            work_root = argv[++i];
        } else if (strcmp(argv[i], "--stdin") == 0 && i + 1 < argc) {
            stdin_path = argv[++i];
        } else if (strcmp(argv[i], "--timeout-ms") == 0 && i + 1 < argc) {
            if (parse_int_arg(argv[++i], 100, 30000, &limits.timeout_ms) != 0) {
                return 2;
            }
        } else if (strcmp(argv[i], "--mem-mb") == 0 && i + 1 < argc) {
            if (parse_int_arg(argv[++i], 32, 2048, &limits.memory_limit_mb) != 0) {
                return 2;
            }
        } else if (strcmp(argv[i], "--output-limit") == 0 && i + 1 < argc) {
            if (parse_int_arg(argv[++i], 1024, 1048576, &limits.output_limit_bytes) != 0) {
                return 2;
            }
        } else if (strcmp(argv[i], "--max-fds") == 0 && i + 1 < argc) {
            if (parse_int_arg(argv[++i], 16, 1024, &limits.max_open_fds) != 0) {
                return 2;
            }
        } else if (strcmp(argv[i], "--artifact") == 0 && i + 1 < argc) {
            if (artifact_count >= LABCHECK_MAX_FILE_CHECKS) {
                return 2;
            }
            artifacts[artifact_count++] = argv[++i];
        } else if (strcmp(argv[i], "--run-as-uid") == 0 && i + 1 < argc) {
            if (parse_int_arg(argv[++i], 1, 65534, &run_uid) != 0) {
                return 2;
            }
        } else if (strcmp(argv[i], "--run-as-gid") == 0 && i + 1 < argc) {
            if (parse_int_arg(argv[++i], 1, 65534, &run_gid) != 0) {
                return 2;
            }
        } else if (strcmp(argv[i], "--compiler-uid") == 0 && i + 1 < argc) {
            if (parse_int_arg(argv[++i], 1, 65534, &compiler_uid) != 0) {
                return 2;
            }
        } else if (strcmp(argv[i], "--compiler-gid") == 0 && i + 1 < argc) {
            if (parse_int_arg(argv[++i], 1, 65534, &compiler_gid) != 0) {
                return 2;
            }
        } else {
            return 2;
        }
    }

    if (!source_path || !binary_path || !work_root || !stdin_path) {
        fprintf(stderr, "sandbox-run requires --source, --binary, --work-root, --stdin\n");
        return 2;
    }

    effective_binary = binary_path;
    if (staging_prepare(&staging, work_root, source_path, compiler_uid, compiler_gid) != 0) {
        fprintf(stderr, "compile staging preparation failed\n");
        return 1;
    }
    memset(&creq, 0, sizeof(creq));
    if (staging.active) {
        creq.source_path = staging.staged_source;
        creq.output_path = staging.compile_binary;
        creq.diag_dir = staging.compile_dir;
        creq.run_uid = (uid_t)compiler_uid;
        creq.run_gid = (gid_t)compiler_gid;
    } else {
        creq.source_path = source_path;
        creq.output_path = binary_path;
        creq.diag_dir = work_root;
    }
    creq.timeout_ms = LABCHECK_COMPILE_TIMEOUT_MS;

    rc = compiler_compile(&creq, &cres);
    if (rc != 0 || cres.infra_error || !cres.compiled_ok) {
        staging_cleanup(&staging);
        fputs("{\"compile\":", stdout);
        emit_compile_json(stdout, &cres);
        fputs(",\"run\":null}\n", stdout);
        compiler_result_free(&cres);
        return 0;
    }
    if (staging.active) {
        if (staging_finalize(&staging) != 0) {
            cres.infra_error = true;
            staging_cleanup(&staging);
            fputs("{\"compile\":", stdout);
            emit_compile_json(stdout, &cres);
            fputs(",\"run\":null}\n", stdout);
            compiler_result_free(&cres);
            return 0;
        }
        effective_binary = staging.final_binary;
    }

    (void)chmod(effective_binary, 0555);

    memset(&rreq, 0, sizeof(rreq));
    rreq.binary_path = effective_binary;
    rreq.stdin_path = stdin_path;
    rreq.temp_parent_dir = work_root;
    rreq.limits = limits;
    rreq.artifact_count = artifact_count;
    for (int i = 0; i < artifact_count; i++) {
        rreq.artifact_rel_paths[i] = artifacts[i];
    }
    rreq.run_uid = (uid_t)run_uid;
    rreq.run_gid = (gid_t)run_gid;

    (void)process_runner_run(&rreq, &rres);

    fputs("{\"compile\":", stdout);
    emit_compile_json(stdout, &cres);
    fputs(",\"run\":", stdout);
    emit_run_json(stdout, 0, &rres);
    fputs("}\n", stdout);

    process_run_result_free(&rres);
    compiler_result_free(&cres);
    return 0;
}

/* ---------------- Mode 2: sandbox-batch ---------------- */

static int run_mode_sandbox_batch(int argc, char **argv)
{
    const char *source_path = NULL;
    const char *binary_path = NULL;
    const char *work_root = NULL;
    const char *manifest_path = NULL;
    char *manifest_buf = NULL;
    size_t manifest_len = 0;
    ResourceLimits limits;
    int artifact_count = 0;
    char artifacts[LABCHECK_MAX_FILE_CHECKS][LABCHECK_REL_PATH_MAX];
    char stdin_paths[LABCHECK_MAX_TESTS][LABCHECK_PATH_MAX];
    int test_count = 0;
    CompileRequest creq;
    CompileResult cres;
    int run_uid = 0;
    int run_gid = 0;
    int compiler_uid = 0;
    int compiler_gid = 0;
    CompileStaging staging;
    const char *effective_binary = NULL;

    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--source") == 0 && i + 1 < argc) {
            source_path = argv[++i];
        } else if (strcmp(argv[i], "--binary") == 0 && i + 1 < argc) {
            binary_path = argv[++i];
        } else if (strcmp(argv[i], "--work-root") == 0 && i + 1 < argc) {
            work_root = argv[++i];
        } else if (strcmp(argv[i], "--manifest") == 0 && i + 1 < argc) {
            manifest_path = argv[++i];
        } else if (strcmp(argv[i], "--run-as-uid") == 0 && i + 1 < argc) {
            if (parse_int_arg(argv[++i], 1, 65534, &run_uid) != 0) {
                return 2;
            }
        } else if (strcmp(argv[i], "--run-as-gid") == 0 && i + 1 < argc) {
            if (parse_int_arg(argv[++i], 1, 65534, &run_gid) != 0) {
                return 2;
            }
        } else if (strcmp(argv[i], "--compiler-uid") == 0 && i + 1 < argc) {
            if (parse_int_arg(argv[++i], 1, 65534, &compiler_uid) != 0) {
                return 2;
            }
        } else if (strcmp(argv[i], "--compiler-gid") == 0 && i + 1 < argc) {
            if (parse_int_arg(argv[++i], 1, 65534, &compiler_gid) != 0) {
                return 2;
            }
        } else {
            return 2;
        }
    }

    if (!source_path || !binary_path || !work_root || !manifest_path) {
        fprintf(stderr, "sandbox-batch requires --source, --binary, --work-root, --manifest\n");
        return 2;
    }

    if (read_file_bounded(manifest_path, 65536U, &manifest_buf, &manifest_len) != 0) {
        fprintf(stderr, "Failed to read manifest\n");
        return 1;
    }

    {
        char *cur = manifest_buf;
        char *end = manifest_buf + manifest_len;
        int line_no = 0;

        while (cur < end) {
            char *nl = memchr(cur, '\n', (size_t)(end - cur));
            size_t llen = (nl != NULL) ? (size_t)(nl - cur) : (size_t)(end - cur);
            if (llen > 0 && cur[llen - 1U] == '\r') {
                cur[llen - 1U] = '\0';
            }
            cur[llen] = '\0';

            if (line_no == 0) {
                if (sscanf(cur, "%d %d %d %d %d",
                           &limits.timeout_ms,
                           &limits.memory_limit_mb,
                           &limits.output_limit_bytes,
                           &limits.max_open_fds,
                           &artifact_count) != 5 ||
                    artifact_count < 0 || artifact_count > LABCHECK_MAX_FILE_CHECKS) {
                    free(manifest_buf);
                    fprintf(stderr, "Invalid manifest header\n");
                    return 2;
                }
            } else if (line_no <= artifact_count) {
                if (!challenge_is_safe_rel_path(cur) ||
                    strlen(cur) >= LABCHECK_REL_PATH_MAX) {
                    free(manifest_buf);
                    fprintf(stderr, "Invalid artifact path in manifest\n");
                    return 2;
                }
                memcpy(artifacts[line_no - 1], cur, strlen(cur) + 1U);
            } else if (cur[0] != '\0') {
                if (test_count >= LABCHECK_MAX_TESTS ||
                    strlen(cur) >= LABCHECK_PATH_MAX) {
                    free(manifest_buf);
                    fprintf(stderr, "Too many or overlong stdin paths in manifest\n");
                    return 2;
                }
                memcpy(stdin_paths[test_count++], cur, strlen(cur) + 1U);
            }

            line_no++;
            cur = (nl != NULL) ? (nl + 1) : end;
        }
    }
    free(manifest_buf);

    if (test_count <= 0) {
        fprintf(stderr, "Manifest contains zero test inputs\n");
        return 2;
    }

    effective_binary = binary_path;
    if (staging_prepare(&staging, work_root, source_path, compiler_uid, compiler_gid) != 0) {
        fprintf(stderr, "compile staging preparation failed\n");
        return 1;
    }
    memset(&creq, 0, sizeof(creq));
    if (staging.active) {
        creq.source_path = staging.staged_source;
        creq.output_path = staging.compile_binary;
        creq.diag_dir = staging.compile_dir;
        creq.run_uid = (uid_t)compiler_uid;
        creq.run_gid = (gid_t)compiler_gid;
    } else {
        creq.source_path = source_path;
        creq.output_path = binary_path;
        creq.diag_dir = work_root;
    }
    creq.timeout_ms = LABCHECK_COMPILE_TIMEOUT_MS;

    if (compiler_compile(&creq, &cres) != 0 || cres.infra_error || !cres.compiled_ok) {
        staging_cleanup(&staging);
        fputs("{\"compile\":", stdout);
        emit_compile_json(stdout, &cres);
        fputs(",\"runs\":[]}\n", stdout);
        compiler_result_free(&cres);
        return 0;
    }
    if (staging.active) {
        if (staging_finalize(&staging) != 0) {
            cres.infra_error = true;
            staging_cleanup(&staging);
            fputs("{\"compile\":", stdout);
            emit_compile_json(stdout, &cres);
            fputs(",\"runs\":[]}\n", stdout);
            compiler_result_free(&cres);
            return 0;
        }
        effective_binary = staging.final_binary;
    }

    (void)chmod(effective_binary, 0555);

    fputs("{\"compile\":", stdout);
    emit_compile_json(stdout, &cres);
    fputs(",\"runs\":[", stdout);

    for (int t = 0; t < test_count; t++) {
        ProcessRunRequest rreq;
        ProcessRunResult rres;

        memset(&rreq, 0, sizeof(rreq));
        rreq.binary_path = effective_binary;
        rreq.stdin_path = stdin_paths[t];
        rreq.temp_parent_dir = work_root;
        rreq.limits = limits;
        rreq.artifact_count = artifact_count;
        for (int a = 0; a < artifact_count; a++) {
            rreq.artifact_rel_paths[a] = artifacts[a];
        }
        rreq.run_uid = (uid_t)run_uid;
        rreq.run_gid = (gid_t)run_gid;

        (void)process_runner_run(&rreq, &rres);
        if (t > 0) {
            fputc(',', stdout);
        }
        emit_run_json(stdout, t + 1, &rres);
        process_run_result_free(&rres);
    }

    fputs("]}\n", stdout);
    compiler_result_free(&cres);
    return 0;
}

/* ---------------- Minimal trusted JSON parser for grade-batch ---------------- */

typedef struct {
    const char *p;
    const char *end;
    int depth; /* recursive-skip nesting guard (Gate D2/B4) */
} JsonCur;

static void j_skip_ws(JsonCur *c)
{
    while (c->p < c->end &&
           (*c->p == ' ' || *c->p == '\t' || *c->p == '\r' || *c->p == '\n')) {
        c->p++;
    }
}

static int j_expect(JsonCur *c, char ch)
{
    j_skip_ws(c);
    if (c->p >= c->end || *c->p != ch) {
        return -1;
    }
    c->p++;
    return 0;
}

static int j_parse_bool(JsonCur *c, bool *out_b)
{
    j_skip_ws(c);
    if ((size_t)(c->end - c->p) >= 4U && memcmp(c->p, "true", 4U) == 0) {
        c->p += 4U;
        *out_b = true;
        return 0;
    }
    if ((size_t)(c->end - c->p) >= 5U && memcmp(c->p, "false", 5U) == 0) {
        c->p += 5U;
        *out_b = false;
        return 0;
    }
    return -1;
}

static int j_parse_long(JsonCur *c, long *out_v)
{
    char buf[64];
    size_t n = 0;
    char *endptr = NULL;

    j_skip_ws(c);
    if (c->p < c->end && *c->p == '-') {
        buf[n++] = *c->p++;
    }
    while (c->p < c->end && isdigit((unsigned char)*c->p)) {
        if (n + 1U >= sizeof(buf)) {
            return -1;
        }
        buf[n++] = *c->p++;
    }
    if (n == 0 || (n == 1U && buf[0] == '-')) {
        return -1;
    }
    buf[n] = '\0';
    errno = 0;
    *out_v = strtol(buf, &endptr, 10);
    return (errno == 0 && endptr != buf && *endptr == '\0') ? 0 : -1;
}

static int j_parse_string(JsonCur *c, char **out_s)
{
    size_t cap = 64U;
    size_t len = 0;
    char *buf;

    if (j_expect(c, '"') != 0) {
        return -1;
    }
    buf = malloc(cap);
    if (buf == NULL) {
        return -1;
    }
    while (c->p < c->end && *c->p != '"') {
        unsigned char ch = (unsigned char)*c->p++;
        if (ch == '\\') {
            if (c->p >= c->end) {
                free(buf);
                return -1;
            }
            unsigned char esc = (unsigned char)*c->p++;
            switch (esc) {
                case '"': ch = '"'; break;
                case '\\': ch = '\\'; break;
                case '/': ch = '/'; break;
                case 'b': ch = '\b'; break;
                case 'f': ch = '\f'; break;
                case 'n': ch = '\n'; break;
                case 'r': ch = '\r'; break;
                case 't': ch = '\t'; break;
                case 'u': {
                    unsigned int code = 0;
                    if ((size_t)(c->end - c->p) < 4U) {
                        free(buf);
                        return -1;
                    }
                    for (int k = 0; k < 4; k++) {
                        unsigned char hx = (unsigned char)c->p[k];
                        code <<= 4;
                        if (hx >= '0' && hx <= '9') code |= (unsigned int)(hx - '0');
                        else if (hx >= 'a' && hx <= 'f') code |= (unsigned int)(hx - 'a' + 10);
                        else if (hx >= 'A' && hx <= 'F') code |= (unsigned int)(hx - 'A' + 10);
                        else { free(buf); return -1; }
                    }
                    c->p += 4U;
                    ch = (unsigned char)(code & 0xFFU);
                    break;
                }
                default:
                    free(buf);
                    return -1;
            }
        }
        if (len + 2U > cap) {
            char *nb = realloc(buf, cap * 2U);
            if (nb == NULL) {
                free(buf);
                return -1;
            }
            buf = nb;
            cap *= 2U;
        }
        buf[len++] = (char)ch;
    }
    if (c->p >= c->end || *c->p != '"') {
        free(buf);
        return -1;
    }
    c->p++;
    buf[len] = '\0';
    *out_s = buf;
    return 0;
}

static int j_skip_value(JsonCur *c);

static int j_skip_array(JsonCur *c)
{
    if (j_expect(c, '[') != 0) return -1;
    if (++c->depth > 8) return -1;
    j_skip_ws(c);
    if (c->p < c->end && *c->p == ']') {
        c->p++;
        c->depth--;
        return 0;
    }
    for (;;) {
        if (j_skip_value(c) != 0) return -1;
        j_skip_ws(c);
        if (c->p < c->end && *c->p == ',') {
            c->p++;
            continue;
        }
        if (c->p < c->end && *c->p == ']') {
            c->p++;
            c->depth--;
            return 0;
        }
        return -1;
    }
}

static int j_skip_object(JsonCur *c)
{
    if (j_expect(c, '{') != 0) return -1;
    if (++c->depth > 8) return -1;
    j_skip_ws(c);
    if (c->p < c->end && *c->p == '}') {
        c->p++;
        c->depth--;
        return 0;
    }
    for (;;) {
        char *k = NULL;
        if (j_parse_string(c, &k) != 0) return -1;
        free(k);
        if (j_expect(c, ':') != 0) return -1;
        if (j_skip_value(c) != 0) return -1;
        j_skip_ws(c);
        if (c->p < c->end && *c->p == ',') {
            c->p++;
            continue;
        }
        if (c->p < c->end && *c->p == '}') {
            c->p++;
            c->depth--;
            return 0;
        }
        return -1;
    }
}

static int j_skip_value(JsonCur *c)
{
    j_skip_ws(c);
    if (c->p >= c->end) return -1;
    if (*c->p == '"') {
        char *s = NULL;
        if (j_parse_string(c, &s) != 0) return -1;
        free(s);
        return 0;
    }
    if (*c->p == '{') return j_skip_object(c);
    if (*c->p == '[') return j_skip_array(c);
    if (*c->p == 't' || *c->p == 'f') {
        bool b;
        return j_parse_bool(c, &b);
    }
    if ((size_t)(c->end - c->p) >= 4U && memcmp(c->p, "null", 4U) == 0) {
        c->p += 4U;
        return 0;
    }
    if (*c->p == '-' || isdigit((unsigned char)*c->p)) {
        long v;
        return j_parse_long(c, &v);
    }
    return -1;
}

typedef struct {
    bool compiled_ok;
    bool timed_out;
    bool infra_error;
    char *diagnostics_b64;
} Stage1Compile;

typedef struct {
    int test_index;
    bool infra_error;
    bool timed_out;
    bool output_limit_exceeded;
    bool exited_normally;
    int exit_code;
    int term_signal;
    long elapsed_ms;
    char *stdout_data;
    size_t stdout_len;
    CapturedArtifact artifacts[LABCHECK_MAX_FILE_CHECKS];
    int artifact_count;
} Stage1Run;

static void free_stage1_data(Stage1Compile *comp, Stage1Run *runs, int run_count)
{
    free(comp->diagnostics_b64);
    comp->diagnostics_b64 = NULL;
    for (int i = 0; i < run_count; i++) {
        free(runs[i].stdout_data);
        for (int a = 0; a < runs[i].artifact_count; a++) {
            free(runs[i].artifacts[a].data);
        }
    }
}

static int parse_stage1_compile(JsonCur *c, Stage1Compile *out)
{
    if (j_expect(c, '{') != 0) return -1;
    j_skip_ws(c);
    if (c->p < c->end && *c->p == '}') { c->p++; return 0; }
    for (;;) {
        char *key = NULL;
        if (j_parse_string(c, &key) != 0 || j_expect(c, ':') != 0) {
            free(key);
            return -1;
        }
        if (strcmp(key, "compiled_ok") == 0) {
            if (j_parse_bool(c, &out->compiled_ok) != 0) { free(key); return -1; }
        } else if (strcmp(key, "timed_out") == 0) {
            if (j_parse_bool(c, &out->timed_out) != 0) { free(key); return -1; }
        } else if (strcmp(key, "infra_error") == 0) {
            if (j_parse_bool(c, &out->infra_error) != 0) { free(key); return -1; }
        } else if (strcmp(key, "diagnostics_b64") == 0) {
            free(out->diagnostics_b64);
            if (j_parse_string(c, &out->diagnostics_b64) != 0) { free(key); return -1; }
        } else {
            if (j_skip_value(c) != 0) { free(key); return -1; }
        }
        free(key);
        j_skip_ws(c);
        if (c->p < c->end && *c->p == ',') { c->p++; continue; }
        if (c->p < c->end && *c->p == '}') { c->p++; return 0; }
        return -1;
    }
}

static int parse_stage1_artifact(JsonCur *c, CapturedArtifact *art)
{
    memset(art, 0, sizeof(*art));
    if (j_expect(c, '{') != 0) return -1;
    j_skip_ws(c);
    if (c->p < c->end && *c->p == '}') { c->p++; return 0; }
    for (;;) {
        char *key = NULL;
        if (j_parse_string(c, &key) != 0 || j_expect(c, ':') != 0) {
            free(key);
            return -1;
        }
        if (strcmp(key, "rel_path") == 0) {
            char *s = NULL;
            if (j_parse_string(c, &s) != 0) { free(key); return -1; }
            if (strlen(s) >= sizeof(art->rel_path)) { free(s); free(key); return -1; }
            memcpy(art->rel_path, s, strlen(s) + 1U);
            free(s);
        } else if (strcmp(key, "exists") == 0) {
            if (j_parse_bool(c, &art->exists) != 0) { free(key); return -1; }
        } else if (strcmp(key, "is_regular_file") == 0) {
            if (j_parse_bool(c, &art->is_regular_file) != 0) { free(key); return -1; }
        } else if (strcmp(key, "size_exceeded") == 0) {
            if (j_parse_bool(c, &art->size_exceeded) != 0) { free(key); return -1; }
        } else if (strcmp(key, "size_bytes") == 0) {
            long v = 0;
            if (j_parse_long(c, &v) != 0 || v < 0) { free(key); return -1; }
            art->size_bytes = (size_t)v;
        } else if (strcmp(key, "data_b64") == 0) {
            char *b64 = NULL;
            if (j_parse_string(c, &b64) != 0) { free(key); return -1; }
            free(art->data);
            art->data = NULL;
            art->data_len = 0;
            if (b64[0] != '\0') {
                if (b64_decode(b64, &art->data, &art->data_len) != 0) {
                    free(b64);
                    free(key);
                    return -1;
                }
            }
            free(b64);
        } else {
            if (j_skip_value(c) != 0) { free(key); return -1; }
        }
        free(key);
        j_skip_ws(c);
        if (c->p < c->end && *c->p == ',') { c->p++; continue; }
        if (c->p < c->end && *c->p == '}') { c->p++; return 0; }
        return -1;
    }
}

static int parse_stage1_run(JsonCur *c, Stage1Run *run)
{
    memset(run, 0, sizeof(*run));
    run->exit_code = -1;
    if (j_expect(c, '{') != 0) return -1;
    j_skip_ws(c);
    if (c->p < c->end && *c->p == '}') { c->p++; return 0; }
    for (;;) {
        char *key = NULL;
        if (j_parse_string(c, &key) != 0 || j_expect(c, ':') != 0) {
            free(key);
            return -1;
        }
        if (strcmp(key, "test_index") == 0) {
            long v = 0;
            if (j_parse_long(c, &v) != 0) { free(key); return -1; }
            run->test_index = (int)v;
        } else if (strcmp(key, "infra_error") == 0) {
            if (j_parse_bool(c, &run->infra_error) != 0) { free(key); return -1; }
        } else if (strcmp(key, "timed_out") == 0) {
            if (j_parse_bool(c, &run->timed_out) != 0) { free(key); return -1; }
        } else if (strcmp(key, "output_limit_exceeded") == 0) {
            if (j_parse_bool(c, &run->output_limit_exceeded) != 0) { free(key); return -1; }
        } else if (strcmp(key, "exited_normally") == 0) {
            if (j_parse_bool(c, &run->exited_normally) != 0) { free(key); return -1; }
        } else if (strcmp(key, "exit_code") == 0) {
            long v = 0;
            if (j_parse_long(c, &v) != 0) { free(key); return -1; }
            run->exit_code = (int)v;
        } else if (strcmp(key, "term_signal") == 0) {
            long v = 0;
            if (j_parse_long(c, &v) != 0) { free(key); return -1; }
            run->term_signal = (int)v;
        } else if (strcmp(key, "elapsed_ms") == 0) {
            if (j_parse_long(c, &run->elapsed_ms) != 0) { free(key); return -1; }
        } else if (strcmp(key, "stdout_b64") == 0) {
            char *b64 = NULL;
            if (j_parse_string(c, &b64) != 0) { free(key); return -1; }
            free(run->stdout_data);
            if (b64_decode(b64, &run->stdout_data, &run->stdout_len) != 0) {
                free(b64);
                free(key);
                return -1;
            }
            free(b64);
        } else if (strcmp(key, "artifacts") == 0) {
            if (j_expect(c, '[') != 0) { free(key); return -1; }
            j_skip_ws(c);
            if (c->p < c->end && *c->p == ']') {
                c->p++;
            } else {
                for (;;) {
                    if (run->artifact_count >= LABCHECK_MAX_FILE_CHECKS) {
                        free(key);
                        return -1;
                    }
                    if (parse_stage1_artifact(c, &run->artifacts[run->artifact_count]) != 0) {
                        free(key);
                        return -1;
                    }
                    run->artifact_count++;
                    j_skip_ws(c);
                    if (c->p < c->end && *c->p == ',') { c->p++; continue; }
                    if (c->p < c->end && *c->p == ']') { c->p++; break; }
                    free(key);
                    return -1;
                }
            }
        } else {
            if (j_skip_value(c) != 0) { free(key); return -1; }
        }
        free(key);
        j_skip_ws(c);
        if (c->p < c->end && *c->p == ',') { c->p++; continue; }
        if (c->p < c->end && *c->p == '}') { c->p++; return 0; }
        return -1;
    }
}

static int parse_stage1_json(const char *json_buf,
                             size_t json_len,
                             Stage1Compile *comp,
                             Stage1Run *runs,
                             int *out_run_count)
{
    JsonCur c;
    c.p = json_buf;
    c.end = json_buf + json_len;
    c.depth = 0;
    *out_run_count = 0;

    if (j_expect(&c, '{') != 0) return -1;
    j_skip_ws(&c);
    if (c.p < c.end && *c.p == '}') {
        c.p++;
        j_skip_ws(&c);
        return (c.p == c.end) ? 0 : -1;
    }
    for (;;) {
        char *key = NULL;
        if (j_parse_string(&c, &key) != 0 || j_expect(&c, ':') != 0) {
            free(key);
            return -1;
        }
        if (strcmp(key, "compile") == 0) {
            if (parse_stage1_compile(&c, comp) != 0) { free(key); return -1; }
        } else if (strcmp(key, "runs") == 0) {
            if (j_expect(&c, '[') != 0) { free(key); return -1; }
            j_skip_ws(&c);
            if (c.p < c.end && *c.p == ']') {
                c.p++;
            } else {
                for (;;) {
                    if (*out_run_count >= LABCHECK_MAX_TESTS) { free(key); return -1; }
                    if (parse_stage1_run(&c, &runs[*out_run_count]) != 0) {
                        free(key);
                        return -1;
                    }
                    (*out_run_count)++;
                    j_skip_ws(&c);
                    if (c.p < c.end && *c.p == ',') { c.p++; continue; }
                    if (c.p < c.end && *c.p == ']') { c.p++; break; }
                    free(key);
                    return -1;
                }
            }
        } else {
            if (j_skip_value(&c) != 0) { free(key); return -1; }
        }
        free(key);
        j_skip_ws(&c);
        if (c.p < c.end && *c.p == ',') { c.p++; continue; }
        if (c.p < c.end && *c.p == '}') {
            c.p++;
            j_skip_ws(&c);
            return (c.p == c.end) ? 0 : -1;
        }
        return -1;
    }
}

/* ---------------- Mode 3: grade-batch (Stage 2 Trusted) ---------------- */

static int run_mode_grade_batch(int argc, char **argv)
{
    const char *challenges_root = "data/challenges";
    const char *challenge_id = NULL;
    const char *stage1_json_path = NULL;
    ChallengeList list;
    const Challenge *ch = NULL;
    char err_buf[LABCHECK_TEST_DETAIL_MAX];
    char *json_buf = NULL;
    size_t json_len = 0;
    Stage1Compile comp;
    Stage1Run runs[LABCHECK_MAX_TESTS];
    int run_count = 0;
    TestResult results[LABCHECK_MAX_TESTS];
    int passed_tests = 0;
    bool any_infra_error = false;
    AttemptStatus status;
    double earned_marks = 0.0;
    char summary[LABCHECK_TITLE_MAX];

    memset(&list, 0, sizeof(list));
    memset(&comp, 0, sizeof(comp));
    memset(runs, 0, sizeof(runs));
    memset(results, 0, sizeof(results));
    memset(err_buf, 0, sizeof(err_buf));

    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--challenges-root") == 0 && i + 1 < argc) {
            challenges_root = argv[++i];
        } else if (strcmp(argv[i], "--challenge-id") == 0 && i + 1 < argc) {
            challenge_id = argv[++i];
        } else if (strcmp(argv[i], "--stage1-json") == 0 && i + 1 < argc) {
            stage1_json_path = argv[++i];
        } else {
            return 2;
        }
    }

    if (!challenge_id || !stage1_json_path) {
        fprintf(stderr, "grade-batch requires --challenge-id and --stage1-json\n");
        return 2;
    }

    if (challenge_load_all(challenges_root, &list, err_buf, sizeof(err_buf)) != 0) {
        fprintf(stderr, "Failed to load challenges: %s\n", err_buf);
        challenge_list_free(&list);
        return 1;
    }
    for (size_t i = 0; i < list.count; i++) {
        if (strcmp(list.items[i].id, challenge_id) == 0) {
            ch = &list.items[i];
            break;
        }
    }
    if (ch == NULL) {
        fprintf(stderr, "Unknown challenge_id: %s\n", challenge_id);
        challenge_list_free(&list);
        return 2;
    }

    if (read_file_bounded(stage1_json_path, WORKER_MAX_JSON_INPUT, &json_buf, &json_len) != 0) {
        fprintf(stderr, "Failed to read stage1-json\n");
        challenge_list_free(&list);
        return 1;
    }
    if (parse_stage1_json(json_buf, json_len, &comp, runs, &run_count) != 0) {
        free(json_buf);
        free_stage1_data(&comp, runs, run_count);
        challenge_list_free(&list);
        fprintf(stderr, "Malformed stage1-json\n");
        return 2;
    }
    free(json_buf);

    if (comp.infra_error) {
        status = ATTEMPT_INFRA_ERROR;
        snprintf(summary, sizeof(summary), "Infrastructure error during compilation");
    } else if (!comp.compiled_ok) {
        status = ATTEMPT_COMPILE_ERROR;
        snprintf(summary, sizeof(summary),
                 comp.timed_out ? "Compilation timed out (0/%d tests run)"
                                : "Compilation failed (0/%d tests run)",
                 ch->test_count);
    } else {
        if (run_count != ch->test_count) {
            any_infra_error = true;
        }
        int limit = ch->test_count;
        for (int i = 0; i < limit; i++) {
            const ChallengeTestCase *tc = &ch->tests[i];
            TestResult *tr = &results[i];
            tr->test_index = (tc->index > 0) ? tc->index : (i + 1);
            tr->exit_code = -1;

            if (i >= run_count) {
                tr->status = TEST_INFRA_ERROR;
                any_infra_error = true;
                snprintf(tr->detail, sizeof(tr->detail), "Missing Stage 1 run result");
                continue;
            }

            {
                const Stage1Run *r = &runs[i];
                char *exp_stdout = NULL;
                size_t exp_stdout_len = 0;
                char diff_buf[LABCHECK_TEST_DETAIL_MAX];

                tr->exit_code = r->exited_normally ? r->exit_code : -1;
                tr->term_signal = r->term_signal;
                tr->elapsed_ms = r->elapsed_ms;

                if (read_file_bounded(tc->expected_stdout_path,
                                      WORKER_MAX_EXPECTED_BYTES,
                                      &exp_stdout,
                                      &exp_stdout_len) != 0) {
                    tr->status = TEST_INFRA_ERROR;
                    any_infra_error = true;
                    snprintf(tr->detail, sizeof(tr->detail), "Failed to read expected stdout");
                    continue;
                }

                /* Exact same precedence as evaluator.c: infra -> TLE -> OLE -> RE -> WA -> file -> PASS */
                if (r->infra_error) {
                    tr->status = TEST_INFRA_ERROR;
                    any_infra_error = true;
                    snprintf(tr->detail, sizeof(tr->detail), "Process runner infrastructure failure");
                } else if (r->timed_out) {
                    tr->status = TEST_TIME_LIMIT_EXCEEDED;
                    snprintf(tr->detail, sizeof(tr->detail), "Time limit exceeded (%ld ms)", tr->elapsed_ms);
                } else if (r->output_limit_exceeded) {
                    tr->status = TEST_OUTPUT_LIMIT_EXCEEDED;
                    snprintf(tr->detail, sizeof(tr->detail), "Output limit exceeded");
                } else if (!r->exited_normally || r->term_signal != 0 || r->exit_code != 0) {
                    tr->status = TEST_RUNTIME_ERROR;
                    if (r->term_signal != 0) {
                        snprintf(tr->detail, sizeof(tr->detail), "Terminated by signal %d", r->term_signal);
                    } else {
                        snprintf(tr->detail, sizeof(tr->detail), "Exited with non-zero status %d", r->exit_code);
                    }
                } else if (!evaluator_compare_outputs(ch->comparator,
                                                      ch->float_tolerance,
                                                      exp_stdout,
                                                      exp_stdout_len,
                                                      r->stdout_data ? r->stdout_data : "",
                                                      r->stdout_len,
                                                      diff_buf,
                                                      sizeof(diff_buf))) {
                    tr->status = TEST_WRONG_ANSWER;
                    snprintf(tr->detail, sizeof(tr->detail), "%s", diff_buf);
                } else if (ch->output_mode == OUTPUT_MODE_STDOUT_FILES) {
                    if (r->artifact_count != ch->file_check_count) {
                        tr->status = TEST_INFRA_ERROR;
                        any_infra_error = true;
                        snprintf(tr->detail, sizeof(tr->detail), "Artifact count mismatch");
                    } else {
                        bool art_ok = true;
                        for (int f = 0; f < ch->file_check_count; f++) {
                            const CapturedArtifact *art = &r->artifacts[f];
                            char exp_art_path[LABCHECK_PATH_MAX];
                            char *exp_art_buf = NULL;
                            size_t exp_art_len = 0;

                            if (!art->exists) {
                                tr->status = TEST_FILE_OUTPUT_MISMATCH;
                                snprintf(tr->detail, sizeof(tr->detail), "Missing output file '%s'", ch->file_checks[f]);
                                art_ok = false;
                                break;
                            }
                            if (!art->is_regular_file) {
                                tr->status = TEST_FILE_OUTPUT_MISMATCH;
                                snprintf(tr->detail, sizeof(tr->detail), "Output file '%s' is not a regular file", ch->file_checks[f]);
                                art_ok = false;
                                break;
                            }
                            if (art->size_exceeded || art->data == NULL) {
                                tr->status = TEST_FILE_OUTPUT_MISMATCH;
                                snprintf(tr->detail, sizeof(tr->detail), "Output file '%s' could not be captured", ch->file_checks[f]);
                                art_ok = false;
                                break;
                            }
                            if (join_two_paths(exp_art_path, sizeof(exp_art_path),
                                               tc->expected_files_dir, ch->file_checks[f]) != 0 ||
                                read_file_bounded(exp_art_path, WORKER_MAX_EXPECTED_BYTES,
                                                  &exp_art_buf, &exp_art_len) != 0) {
                                tr->status = TEST_INFRA_ERROR;
                                any_infra_error = true;
                                snprintf(tr->detail, sizeof(tr->detail), "Failed to read expected file '%s'", ch->file_checks[f]);
                                art_ok = false;
                                break;
                            }
                            if (art->data_len != exp_art_len ||
                                (exp_art_len > 0 && memcmp(art->data, exp_art_buf, exp_art_len) != 0)) {
                                tr->status = TEST_FILE_OUTPUT_MISMATCH;
                                snprintf(tr->detail, sizeof(tr->detail),
                                         "File '%s' content mismatch (expected %zu bytes, got %zu bytes)",
                                         ch->file_checks[f], exp_art_len, art->data_len);
                                free(exp_art_buf);
                                art_ok = false;
                                break;
                            }
                            free(exp_art_buf);
                        }
                        if (art_ok) {
                            tr->status = TEST_PASS;
                            snprintf(tr->detail, sizeof(tr->detail), "Passed (%ld ms)", tr->elapsed_ms);
                        }
                    }
                } else {
                    tr->status = TEST_PASS;
                    snprintf(tr->detail, sizeof(tr->detail), "Passed (%ld ms)", tr->elapsed_ms);
                }

                free(exp_stdout);
                if (tr->status == TEST_PASS) {
                    passed_tests++;
                }
            }
        }

        status = evaluator_rollup_status(true, any_infra_error, passed_tests, ch->test_count);
        if (status == ATTEMPT_INFRA_ERROR) {
            earned_marks = 0.0;
            snprintf(summary, sizeof(summary), "Infrastructure error during test execution");
        } else {
            earned_marks = evaluator_compute_marks(ch->marks, passed_tests, ch->test_count);
            snprintf(summary, sizeof(summary), "%s (%d/%d tests passed, %.2f/%d marks)",
                     evaluator_attempt_status_str(status),
                     passed_tests, ch->test_count, earned_marks, ch->marks);
        }
    }

    fputs("{\"challenge_id\":", stdout);
    print_json_str(stdout, ch->id);
    fputs(",\"status\":", stdout);
    print_json_str(stdout, evaluator_attempt_status_str(status));
    fprintf(stdout, ",\"passed_tests\":%d", passed_tests);
    fprintf(stdout, ",\"total_tests\":%d", ch->test_count);
    fprintf(stdout, ",\"earned_marks\":%.2f", earned_marks);
    fprintf(stdout, ",\"max_marks\":%d", ch->marks);
    fputs(",\"has_warnings\":", stdout);
    fputs((comp.compiled_ok && comp.diagnostics_b64 != NULL && comp.diagnostics_b64[0] != '\0') ? "true" : "false", stdout);
    fputs(",\"compile_diagnostics_b64\":", stdout);
    print_json_str(stdout, comp.diagnostics_b64 ? comp.diagnostics_b64 : "");
    fputs(",\"summary\":", stdout);
    print_json_str(stdout, summary);
    fputs(",\"tests\":[", stdout);
    if (comp.compiled_ok && !comp.infra_error) {
        for (int i = 0; i < ch->test_count; i++) {
            const TestResult *tr = &results[i];
            if (i > 0) {
                fputc(',', stdout);
            }
            fprintf(stdout, "{\"test_index\":%d,\"status\":", tr->test_index);
            print_json_str(stdout, evaluator_test_status_str(tr->status));
            fprintf(stdout, ",\"exit_code\":%d,\"term_signal\":%d,\"elapsed_ms\":%ld,\"detail\":",
                    tr->exit_code, tr->term_signal, tr->elapsed_ms);
            print_json_str(stdout, tr->detail);
            fputc('}', stdout);
        }
    }
    fputs("]}\n", stdout);

    free_stage1_data(&comp, runs, run_count);
    challenge_list_free(&list);
    return 0;
}

int main(int argc, char **argv)
{
    const char *mode = NULL;
    int arg_start = 1;

    if (argc < 3 || strcmp(argv[1], "--mode") != 0) {
        fprintf(stderr, "Usage: %s --mode <sandbox-run|sandbox-batch|grade-batch> [options]\n", argv[0]);
        return 2;
    }
    mode = argv[2];
    arg_start = 3;

    if (strcmp(mode, "sandbox-run") == 0) {
        return run_mode_sandbox_run(argc - arg_start, argv + arg_start);
    }
    if (strcmp(mode, "sandbox-batch") == 0) {
        return run_mode_sandbox_batch(argc - arg_start, argv + arg_start);
    }
    if (strcmp(mode, "grade-batch") == 0) {
        return run_mode_grade_batch(argc - arg_start, argv + arg_start);
    }

    fprintf(stderr, "Unknown mode: %s\n", mode);
    return 2;
}
