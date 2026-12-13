/* Differential baseline harness (M14-A/F5): evaluate one submission with
 * the ORIGINAL evaluator_evaluate_submission() entry point (the path the
 * ncurses CLI uses) and print a machine-readable summary. The pytest
 * differential suite compares this baseline against the web pipeline
 * (portal API -> worker two-stage) for identical outcomes.
 *
 * Usage: differential_main <challenges_root> <challenge_id> <source_path>
 * Prints STATUS=/PASSED=/TOTAL=/EARNED=/WARNINGS= and per-test TEST lines.
 * Exit 0 whenever an evaluation completed (including COMPILE_ERROR /
 * INFRA_ERROR statuses); non-zero only for usage/load failures.
 */
#include "challenge.h"
#include "evaluator.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    Challenge ch;
    AttemptResult res;
    char err_buf[512];
    char bundle_dir[1024];
    char rel_dir[64];
    char work_dir[] = "/tmp/lc-diff-XXXXXX";
    char binary_path[1024];
    int rc;
    int i;

    if (argc != 4) {
        fprintf(stderr, "usage: %s <challenges_root> <challenge_id> <source_path>\n", argv[0]);
        return 64;
    }
    if (strlen(argv[2]) != 9 || strncmp(argv[2], "EXP", 3) != 0 ||
        argv[2][5] != '-' || argv[2][6] != 'Q') {
        fprintf(stderr, "bad challenge id: %s\n", argv[2]);
        return 64;
    }
    if (snprintf(bundle_dir, sizeof(bundle_dir), "%s/experiment_%.2s/Q%.2s",
                 argv[1], argv[2] + 3, argv[2] + 7) >= (int)sizeof(bundle_dir) ||
        snprintf(rel_dir, sizeof(rel_dir), "experiment_%.2s/Q%.2s",
                 argv[2] + 3, argv[2] + 7) >= (int)sizeof(rel_dir)) {
        fprintf(stderr, "bundle path too long\n");
        return 64;
    }
    err_buf[0] = '\0';
    if (challenge_load_bundle(bundle_dir, rel_dir, &ch, err_buf, sizeof(err_buf)) != 0) {
        fprintf(stderr, "challenge load failed: %s\n", err_buf);
        return 66;
    }
    if (mkdtemp(work_dir) == NULL) {
        fprintf(stderr, "mkdtemp failed\n");
        challenge_free(&ch);
        return 70;
    }
    if (snprintf(binary_path, sizeof(binary_path), "%s/sol.bin", work_dir) >= (int)sizeof(binary_path)) {
        challenge_free(&ch);
        return 70;
    }
    rc = evaluator_evaluate_submission(&ch, argv[3], binary_path, work_dir, &res);
    if (rc != 0) {
        printf("STATUS=INFRA_ERROR\nPASSED=0\nTOTAL=%d\nEARNED=0.00\nWARNINGS=0\n", ch.test_count);
        challenge_free(&ch);
        return 0;
    }
    printf("STATUS=%s\n", evaluator_attempt_status_str(res.status));
    printf("PASSED=%d\nTOTAL=%d\nEARNED=%.2f\nWARNINGS=%d\n",
           res.passed_tests, res.total_tests, res.earned_marks, res.has_warnings ? 1 : 0);
    for (i = 0; i < res.total_tests; i++) {
        printf("TEST %d %s\n", res.tests[i].test_index,
               evaluator_test_status_str(res.tests[i].status));
    }
    attempt_result_free(&res);
    challenge_free(&ch);
    return 0;
}
