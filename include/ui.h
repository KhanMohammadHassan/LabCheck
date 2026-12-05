#ifndef LABCHECK_UI_H
#define LABCHECK_UI_H

#include "challenge.h"
#include "common.h"
#include "evaluator.h"
#include "storage.h"

#include <stdbool.h>
#include <stddef.h>

/* Opaque UI context; terminal/curses handles remain private to src/ui.c. */
typedef struct UiContext UiContext;

/* High-level user navigation actions returned by UI screens to app.c. */
typedef enum {
    UI_ACTION_NONE = 0,
    UI_ACTION_SELECT_CHALLENGE,
    UI_ACTION_EDIT_VIM,
    UI_ACTION_RUN_EVALUATION,
    UI_ACTION_BACK,
    UI_ACTION_QUIT
} UiAction;

/* Initialize terminal UI context. Returns NULL on initialization failure. */
UiContext *ui_create(void);

/* Shut down terminal UI and free UiContext. Safe to pass NULL. */
void ui_destroy(UiContext *ui);

/* Suspend TUI mode before handing the controlling terminal to Vim. Returns 0 on success, -1 on error. */
int ui_suspend_for_child(UiContext *ui);

/* Restore TUI mode, refresh terminal dimensions, and force a full redraw. Returns 0 on success, -1 on error. */
int ui_resume_after_child(UiContext *ui);

/*
 * Display the experiment/question browser ordered by syllabus.
 * Updates *in_out_selected_index when the user moves or selects a challenge.
 */
UiAction ui_show_challenge_list(UiContext *ui,
                                const ChallengeList *challenges,
                                const ProgressSummary *progress,
                                size_t *in_out_selected_index);

/*
 * Display one challenge's problem statement, I/O contract, sample, marks,
 * progress summary, and action controls.
 */
UiAction ui_show_challenge_detail(UiContext *ui,
                                  const Challenge *challenge,
                                  const ChallengeProgress *progress,
                                  bool has_saved_source);

/* Display attempt roll-up, marks earned, per-test statuses, and compiler diagnostics. */
UiAction ui_show_attempt_result(UiContext *ui,
                                const Challenge *challenge,
                                const AttemptResult *result);

/* Display a modal notice or warning message and wait for user acknowledgement. */
void ui_show_message(UiContext *ui,
                     const char *title,
                     const char *message,
                     bool is_error);

#endif /* LABCHECK_UI_H */
