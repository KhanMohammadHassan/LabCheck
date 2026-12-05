#ifndef LABCHECK_CHALLENGE_H
#define LABCHECK_CHALLENGE_H

#include "common.h"

#include <stdbool.h>
#include <stddef.h>

/* Single deterministic test case entry inside a challenge bundle. */
typedef struct {
    int index;                                   /* 1-based ordinal (matches tests/NN.*). */
    char input_path[LABCHECK_PATH_MAX];          /* Resolved path to tests/NN.in. */
    char expected_stdout_path[LABCHECK_PATH_MAX];/* Resolved path to tests/NN.out. */
    char expected_files_dir[LABCHECK_PATH_MAX];  /* Resolved path to tests/NN.files (empty if stdout-only). */
} ChallengeTestCase;

/* Public sample pair shown in the challenge detail view. */
typedef struct {
    int index;                                   /* 1-based ordinal (matches samples/NN.*). */
    char input_path[LABCHECK_PATH_MAX];          /* Resolved path to samples/NN.in. */
    char expected_path[LABCHECK_PATH_MAX];       /* Resolved path to samples/NN.out. */
    char *input_text;                            /* Owned heap string (NULL if unloaded); freed by challenge_free(). */
    char *expected_text;                         /* Owned heap string (NULL if unloaded); freed by challenge_free(). */
} ChallengeSample;

/* Loaded metadata, text sections, samples, and test descriptors for one question. */
typedef struct {
    char id[LABCHECK_ID_MAX];                    /* Stable ID, e.g. "EXP01-Q01". */
    int experiment;                              /* Official experiment number (1..12). */
    char question[LABCHECK_QUESTION_MAX];        /* Official question label, e.g. "1.1". */
    char title[LABCHECK_TITLE_MAX];              /* Short display title. */
    int marks;                                   /* Positive maximum marks from meta.cfg. */

    ComparatorType comparator;
    double float_tolerance;                      /* Positive tolerance when comparator == COMP_FLOAT_TOL. */
    InputMode input_mode;
    OutputMode output_mode;
    SourceStatus source_status;
    ResourceLimits limits;

    char bundle_dir[LABCHECK_PATH_MAX];          /* Path to QNN bundle directory. */
    char rel_dir[LABCHECK_REL_PATH_MAX];         /* Relative directory, e.g. "experiment_01/Q01". */
    char reference_rel_path[LABCHECK_REL_PATH_MAX]; /* Relative path from meta.cfg (normally "reference.c"). */
    char reference_path[LABCHECK_PATH_MAX];      /* Resolved path to reference C source. */

    int file_check_count;                        /* 0..LABCHECK_MAX_FILE_CHECKS. */
    char file_checks[LABCHECK_MAX_FILE_CHECKS][LABCHECK_REL_PATH_MAX];

    int sample_count;                            /* 0..LABCHECK_MAX_SAMPLES. */
    ChallengeSample samples[LABCHECK_MAX_SAMPLES];

    int test_count;                              /* 1..LABCHECK_MAX_TESTS. */
    ChallengeTestCase tests[LABCHECK_MAX_TESTS];

    char *problem_text;                          /* Owned heap string from problem.txt; freed by challenge_free(). */
    char *source_note;                           /* Owned heap string from source_note.txt; freed by challenge_free(). */
} Challenge;

/* Collection of loaded challenges ordered numerically by experiment and question. */
typedef struct {
    Challenge *items;                            /* Owned heap array of count elements; freed by challenge_list_free(). */
    size_t count;
} ChallengeList;

/*
 * Check that rel_path is a safe relative subpath (non-empty, not starting with '/',
 * and containing no ".." path segments).
 */
bool challenge_is_safe_rel_path(const char *rel_path);

/*
 * Load one challenge bundle from bundle_dir (with relative path rel_dir).
 * Returns 0 on success, -1 on error (writing an optional message to err_buf).
 * On success, caller owns dynamic fields in *out_challenge and must call challenge_free().
 */
int challenge_load_bundle(const char *bundle_dir,
                          const char *rel_dir,
                          Challenge *out_challenge,
                          char *err_buf,
                          size_t err_buf_size);

/*
 * Enumerate and load all challenge bundles under challenges_root in numeric syllabus order.
 * Returns 0 on success, -1 on error.
 * On success, caller must call challenge_list_free(out_list).
 */
int challenge_load_all(const char *challenges_root,
                       ChallengeList *out_list,
                       char *err_buf,
                       size_t err_buf_size);

/*
 * Validate an already-loaded Challenge struct and verify required files exist on disk.
 * Returns 0 if valid, -1 otherwise.
 */
int challenge_validate_bundle(const Challenge *challenge,
                              char *err_buf,
                              size_t err_buf_size);

/*
 * Free heap-allocated fields inside challenge and reset pointers to NULL.
 * Safe to call on a zero-initialized or already-freed Challenge.
 */
void challenge_free(Challenge *challenge);

/*
 * Free all challenges in list and release list->items.
 * Safe to call on a zero-initialized or already-freed ChallengeList.
 */
void challenge_list_free(ChallengeList *list);

#endif /* LABCHECK_CHALLENGE_H */
