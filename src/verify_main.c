#include "challenge.h"
#include "common.h"
#include "evaluator.h"

#include <dirent.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define VERIFY_DIAG_EXCERPT_MAX 1024U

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

static int resolve_abs_path(const char *cwd,
                            const char *path,
                            char *out_abs,
                            size_t out_size)
{
    if (path == NULL || path[0] == '\0' || out_abs == NULL || out_size == 0) {
        return -1;
    }
    if (path[0] == '/') {
        size_t len = strlen(path);
        if (len >= out_size) {
            return -1;
        }
        memcpy(out_abs, path, len + 1U);
        return 0;
    }
    if (cwd == NULL || cwd[0] != '/') {
        return -1;
    }
    return join_two_paths(out_abs, out_size, cwd, path);
}

static int cleanup_temp_tree(const char *path, int depth, int *first_errno)
{
    struct stat st;

    if (depth > LABCHECK_CLEANUP_MAX_DEPTH) {
        if (*first_errno == 0) {
            *first_errno = ELOOP;
        }
        return -1;
    }
    if (lstat(path, &st) != 0) {
        if (errno == ENOENT) {
            return 0;
        }
        if (*first_errno == 0) {
            *first_errno = errno;
        }
        return -1;
    }
    if (!S_ISDIR(st.st_mode)) {
        if (unlink(path) != 0 && errno != ENOENT) {
            if (*first_errno == 0) {
                *first_errno = errno;
            }
            return -1;
        }
        return 0;
    }

    {
        DIR *dir = opendir(path);
        struct dirent *ent;
        int rc = 0;

        if (dir == NULL) {
            if (errno == ENOENT) {
                return 0;
            }
            if (*first_errno == 0) {
                *first_errno = errno;
            }
            return -1;
        }

        for (;;) {
            char child[LABCHECK_PATH_MAX + 512];
            errno = 0;
            ent = readdir(dir);
            if (ent == NULL) {
                if (errno != 0) {
                    if (*first_errno == 0) {
                        *first_errno = errno;
                    }
                    rc = -1;
                }
                break;
            }
            if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
                continue;
            }
            if (join_two_paths(child, sizeof(child), path, ent->d_name) != 0) {
                if (*first_errno == 0) {
                    *first_errno = ENAMETOOLONG;
                }
                rc = -1;
                continue;
            }
            if (cleanup_temp_tree(child, depth + 1, first_errno) != 0) {
                rc = -1;
            }
        }

        if (closedir(dir) != 0) {
            if (*first_errno == 0) {
                *first_errno = errno;
            }
            rc = -1;
        }
        if (rmdir(path) != 0 && errno != ENOENT) {
            if (*first_errno == 0) {
                *first_errno = errno;
            }
            rc = -1;
        }
        return rc;
    }
}

static void print_bounded_diagnostics(const char *challenge_id, const char *diag)
{
    size_t len;
    size_t show_len;

    if (diag == NULL || diag[0] == '\0') {
        return;
    }
    len = strnlen(diag, LABCHECK_DIAG_MAX);
    show_len = (len > VERIFY_DIAG_EXCERPT_MAX) ? VERIFY_DIAG_EXCERPT_MAX : len;

    printf("  [%s] compile diagnostics:\n", challenge_id);
    if (show_len > 0) {
        (void)fwrite(diag, 1U, show_len, stdout);
        if (diag[show_len - 1U] != '\n') {
            putchar('\n');
        }
    }
    if (len > VERIFY_DIAG_EXCERPT_MAX) {
        printf("  [%s] ... (diagnostics excerpt truncated)\n", challenge_id);
    }
}

static void print_failure_details(const Challenge *ch, const AttemptResult *res)
{
    if (res->compile_diagnostics != NULL && res->compile_diagnostics[0] != '\0') {
        print_bounded_diagnostics(ch->id, res->compile_diagnostics);
    }
    if (res->status == ATTEMPT_INFRA_ERROR && res->summary[0] != '\0') {
        printf("  [%s] detail: %s\n", ch->id, res->summary);
    }
    if (res->status != ATTEMPT_COMPILE_ERROR) {
        int limit = res->total_tests;
        if (limit > LABCHECK_MAX_TESTS) {
            limit = LABCHECK_MAX_TESTS;
        }
        for (int t = 0; t < limit; t++) {
            const TestResult *tr = &res->tests[t];
            if (tr->status != TEST_PASS) {
                printf("  [%s] test %d: %s",
                       ch->id,
                       (tr->test_index > 0) ? tr->test_index : (t + 1),
                       evaluator_test_status_str(tr->status));
                if (tr->detail[0] != '\0') {
                    printf(" (%s)", tr->detail);
                }
                putchar('\n');
            }
        }
    }
}

int main(int argc, char **argv)
{
    const char *challenges_root = "data/challenges";
    char cwd[LABCHECK_PATH_MAX];
    char err_buf[LABCHECK_TEST_DETAIL_MAX];
    ChallengeList list;
    char temp_template[] = "/tmp/labcheck-verify-XXXXXX";
    char *temp_root = NULL;
    bool temp_created = false;
    size_t accepted_count = 0;
    size_t failed_count = 0;
    bool cleanup_ok = true;
    int cleanup_errno = 0;
    int exit_code = 1;

    memset(&list, 0, sizeof(list));
    memset(err_buf, 0, sizeof(err_buf));

    if (argc == 2) {
        if (argv[1][0] == '\0') {
            fprintf(stderr, "Usage: %s [challenges_root]\n", argv[0]);
            return 1;
        }
        challenges_root = argv[1];
    } else if (argc > 2) {
        fprintf(stderr, "Usage: %s [challenges_root]\n", argv[0]);
        return 1;
    }

    if (getcwd(cwd, sizeof(cwd)) == NULL) {
        fprintf(stderr, "Verification failed: getcwd() failed: %s\n", strerror(errno));
        return 1;
    }

    if (challenge_load_all(challenges_root, &list, err_buf, sizeof(err_buf)) != 0) {
        fprintf(stderr, "Verification failed: %s\n",
                (err_buf[0] != '\0') ? err_buf : "failed to load challenge bundles");
        challenge_list_free(&list);
        return 1;
    }

    if (list.count == 0) {
        fprintf(stderr, "Verification failed: no challenge bundles found in '%s'\n",
                challenges_root);
        challenge_list_free(&list);
        return 1;
    }

    temp_root = mkdtemp(temp_template);
    if (temp_root == NULL) {
        fprintf(stderr, "Verification failed: mkdtemp() failed: %s\n", strerror(errno));
        challenge_list_free(&list);
        return 1;
    }
    temp_created = true;

    for (size_t i = 0; i < list.count; i++) {
        const Challenge *ch = &list.items[i];
        char abs_src[LABCHECK_PATH_MAX];
        char bin_path[LABCHECK_PATH_MAX];
        char bin_name[48];
        AttemptResult res;
        int eval_rc;
        const char *compile_state;

        if (resolve_abs_path(cwd, ch->reference_path, abs_src, sizeof(abs_src)) != 0) {
            printf("%s  compile=INFRA_ERROR  tests=0/%d  status=%s\n",
                   ch->id, ch->test_count,
                   evaluator_attempt_status_str(ATTEMPT_INFRA_ERROR));
            printf("  [%s] detail: reference source path exceeds LABCHECK_PATH_MAX\n", ch->id);
            failed_count++;
            continue;
        }

        if (snprintf(bin_name, sizeof(bin_name), "ref_%zu", i) < 0 ||
            join_two_paths(bin_path, sizeof(bin_path), temp_root, bin_name) != 0) {
            printf("%s  compile=INFRA_ERROR  tests=0/%d  status=%s\n",
                   ch->id, ch->test_count,
                   evaluator_attempt_status_str(ATTEMPT_INFRA_ERROR));
            printf("  [%s] detail: output binary path overflow\n", ch->id);
            failed_count++;
            continue;
        }

        eval_rc = evaluator_evaluate_submission(ch, abs_src, bin_path, temp_root, &res);

        if (unlink(bin_path) != 0 && errno != ENOENT) {
            cleanup_ok = false;
            if (cleanup_errno == 0) {
                cleanup_errno = errno;
            }
        }

        if (eval_rc != 0 || res.status == ATTEMPT_INFRA_ERROR) {
            compile_state = "INFRA_ERROR";
        } else if (res.status == ATTEMPT_COMPILE_ERROR) {
            compile_state = "FAIL";
        } else {
            compile_state = "PASS";
        }

        printf("%s  compile=%s  tests=%d/%d  status=%s\n",
               ch->id,
               compile_state,
               res.passed_tests,
               res.total_tests,
               evaluator_attempt_status_str(res.status));

        if (eval_rc == 0 && res.status == ATTEMPT_ACCEPTED) {
            accepted_count++;
        } else {
            failed_count++;
            print_failure_details(ch, &res);
        }

        attempt_result_free(&res);
    }

    if (temp_created) {
        if (cleanup_temp_tree(temp_root, 0, &cleanup_errno) != 0) {
            cleanup_ok = false;
            fprintf(stderr, "Verification cleanup failed for '%s': %s\n",
                    temp_root, strerror(cleanup_errno));
        }
    }

    challenge_list_free(&list);

    printf("Overall: %zu bundles, %zu accepted, %zu failed — %s\n",
           accepted_count + failed_count,
           accepted_count,
           failed_count,
           (failed_count == 0 && cleanup_ok) ? "PASS" : "FAIL");

    exit_code = (failed_count == 0 && cleanup_ok) ? 0 : 1;
    return exit_code;
}
