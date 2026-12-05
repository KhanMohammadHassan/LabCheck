#ifndef LABCHECK_STORAGE_H
#define LABCHECK_STORAGE_H

#include "challenge.h"
#include "common.h"

#include <stdbool.h>
#include <stddef.h>
#include <time.h>

/* Persistent attempt record written as one row in user_data/attempts.tsv. */
typedef struct {
    char challenge_id[LABCHECK_ID_MAX];
    int attempt_no;                               /* 1-based attempt ordinal for this challenge. */
    time_t timestamp;                             /* Unix epoch timestamp of attempt. */
    AttemptStatus status;                         /* ATTEMPT_COMPILE_ERROR, ATTEMPT_ACCEPTED, ATTEMPT_PARTIAL, ATTEMPT_FAILED. */
    int passed_tests;
    int total_tests;
    int max_marks;
    double earned_marks;
    char challenge_rel_dir[LABCHECK_REL_PATH_MAX];/* Relative challenge dir (e.g. "experiment_01/Q01"). */
    char source_rel_path[LABCHECK_REL_PATH_MAX];  /* Relative submission path (e.g. "submissions/EXP01-Q01.c"). */
} AttemptRecord;

/* Aggregated progress summary for one challenge across recorded attempts. */
typedef struct {
    char challenge_id[LABCHECK_ID_MAX];
    int attempt_count;
    bool ever_accepted;                           /* True iff at least one recorded attempt was ATTEMPT_ACCEPTED. */
    double best_marks;                            /* Highest earned_marks across attempts. */
    bool has_latest;
    AttemptStatus latest_status;
    double latest_marks;
    int latest_passed_tests;
    int latest_total_tests;
    time_t latest_timestamp;
} ChallengeProgress;

/* Progress summary across all known challenges plus corrupt-line warning count. */
typedef struct {
    ChallengeProgress items[LABCHECK_MAX_CHALLENGES];
    size_t count;
    int skipped_corrupt_lines;                    /* Number of malformed lines skipped while reading attempts.tsv. */
} ProgressSummary;

/*
 * Ensure user_data_dir, <user_data_dir>/submissions, and <user_data_dir>/build exist.
 * Returns 0 on success, -1 on error.
 */
int storage_init_dirs(const char *user_data_dir,
                      char *err_buf,
                      size_t err_buf_size);

/*
 * Construct persistent submission paths for challenge_id:
 *   out_abs_path -> "<user_data_dir>/submissions/<challenge_id>.c"
 *   out_rel_path -> "submissions/<challenge_id>.c" (optional, may be NULL)
 * Returns 0 on success, -1 if buffers are too small or inputs invalid.
 */
int storage_build_submission_path(const char *user_data_dir,
                                  const char *challenge_id,
                                  char *out_abs_path,
                                  size_t abs_path_size,
                                  char *out_rel_path,
                                  size_t rel_path_size);

/*
 * Construct compiled binary path "<user_data_dir>/build/<challenge_id>".
 * Returns 0 on success, -1 if buffer is too small or inputs invalid.
 */
int storage_build_binary_path(const char *user_data_dir,
                              const char *challenge_id,
                              char *out_abs_path,
                              size_t abs_path_size);

/*
 * Append one attempt record to attempts_tsv_path (creating the file if absent).
 * Infrastructure errors should not be logged as student attempts.
 * Returns 0 on success, -1 on I/O error.
 */
int storage_append_attempt(const char *attempts_tsv_path,
                           const AttemptRecord *record,
                           char *err_buf,
                           size_t err_buf_size);

/*
 * Load attempts_tsv_path and compute best/latest progress for challenges.
 * Missing attempts_tsv_path yields zeroed progress with 0 return.
 * Corrupt lines are skipped without crashing; skipped count is recorded in out_summary
 * and an optional warning is written to warn_buf.
 * Returns 0 on success (including missing file), -1 on fatal I/O/argument error.
 */
int storage_load_progress(const char *attempts_tsv_path,
                          const ChallengeList *challenges,
                          ProgressSummary *out_summary,
                          char *warn_buf,
                          size_t warn_buf_size);

/*
 * Look up challenge_id inside summary.
 * Returns a borrowed pointer into summary->items, or NULL if not present.
 */
const ChallengeProgress *storage_find_progress(const ProgressSummary *summary,
                                               const char *challenge_id);

/* Return the next 1-based attempt number for challenge_id (1 if no prior attempts). */
int storage_next_attempt_no(const ProgressSummary *summary,
                            const char *challenge_id);

#endif /* LABCHECK_STORAGE_H */
