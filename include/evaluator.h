#ifndef LABCHECK_EVALUATOR_H
#define LABCHECK_EVALUATOR_H

#include "challenge.h"
#include "common.h"
#include "compiler.h"
#include "process_runner.h"

#include <stdbool.h>
#include <stddef.h>

/* Outcome of one test case within an evaluation attempt. */
typedef struct {
    int test_index;                         /* 1-based test ordinal. */
    TestStatus status;
    int exit_code;                          /* Child exit code if normal exit, else -1. */
    int term_signal;                        /* Terminating signal if signaled, else 0. */
    long elapsed_ms;                        /* Test wall-clock runtime in ms. */
    char detail[LABCHECK_TEST_DETAIL_MAX];  /* Concise diagnostic note for UI/verifier output. */
} TestResult;

/* Full compile + test roll-up result for one submission evaluation. */
typedef struct {
    char challenge_id[LABCHECK_ID_MAX];
    AttemptStatus status;
    int total_tests;
    int passed_tests;
    int max_marks;                          /* Copied from challenge->marks (never hardcoded). */
    double earned_marks;                    /* max_marks * passed_tests / total_tests (0.0 on compile/infra error). */
    bool has_warnings;                      /* True if compiler succeeded with non-empty diagnostics. */
    char *compile_diagnostics;              /* Owned heap string (NULL if none); freed by attempt_result_free(). */
    TestResult tests[LABCHECK_MAX_TESTS];
    char summary[LABCHECK_TITLE_MAX];       /* Concise one-line attempt summary. */
} AttemptResult;

/*
 * Compare expected vs actual stdout buffers using the configured comparator contract.
 * Returns true if equivalent, false otherwise. Writes an optional explanation to diff_buf.
 */
bool evaluator_compare_outputs(ComparatorType comparator,
                               double float_tolerance,
                               const char *expected,
                               size_t expected_len,
                               const char *actual,
                               size_t actual_len,
                               char *diff_buf,
                               size_t diff_buf_size);

/* Compute AttemptStatus from compile success, infra error flag, and test pass counts. */
AttemptStatus evaluator_rollup_status(bool compile_ok,
                                      bool infra_error,
                                      int passed_tests,
                                      int total_tests);

/* Compute proportional marks: (double)max_marks * passed_tests / total_tests. */
double evaluator_compute_marks(int max_marks, int passed_tests, int total_tests);

/*
 * Compile source_path to binary_path once, run all challenge tests using work_root_dir
 * as the temporary parent directory, compare outputs/declared files, and populate out_result.
 * Returns 0 on completed evaluation (inspect out_result->status), or -1 on invalid arguments
 * or unrecoverable infrastructure error. Caller must call attempt_result_free(out_result).
 */
int evaluator_evaluate_submission(const Challenge *challenge,
                                  const char *source_path,
                                  const char *binary_path,
                                  const char *work_root_dir,
                                  AttemptResult *out_result);

/* Free owned compile_diagnostics inside result and reset fields. */
void attempt_result_free(AttemptResult *result);

/* Return a stable display string for a TestStatus value. */
const char *evaluator_test_status_str(TestStatus status);

/* Return a stable display string for an AttemptStatus value. */
const char *evaluator_attempt_status_str(AttemptStatus status);

#endif /* LABCHECK_EVALUATOR_H */
