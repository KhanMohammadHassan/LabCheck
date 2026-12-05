#ifndef LABCHECK_APP_H
#define LABCHECK_APP_H

#include "common.h"

/* Top-level states managed by the LabCheck application controller. */
typedef enum {
    APP_STATE_CHALLENGE_LIST = 0,
    APP_STATE_CHALLENGE_DETAIL,
    APP_STATE_ATTEMPT_RESULT,
    APP_STATE_EXIT
} AppState;

/* Runtime directory configuration passed from main() to app_run(). */
typedef struct {
    const char *challenges_dir; /* Borrowed pointer: root challenge bank path (e.g. "data/challenges"). */
    const char *user_data_dir;  /* Borrowed pointer: persistent user data root (e.g. "user_data"). */
} AppConfig;

/*
 * Run the interactive LabCheck application loop using config.
 * Returns 0 on clean exit, non-zero on startup or fatal runtime failure.
 */
int app_run(const AppConfig *config);

#endif /* LABCHECK_APP_H */
