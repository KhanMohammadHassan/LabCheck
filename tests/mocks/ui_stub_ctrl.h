#ifndef LABCHECK_UI_STUB_CTRL_H
#define LABCHECK_UI_STUB_CTRL_H

#include "ui.h"

#include <stdbool.h>
#include <stddef.h>

typedef struct {
    int create_calls;
    int destroy_calls;
    int suspend_calls;
    int resume_calls;
    int list_calls;
    int detail_calls;
    int result_calls;
    int message_calls;

    size_t list_count_seen;
    bool last_has_saved_source;

    bool saw_progress;
    double last_best_marks;
    AttemptStatus last_latest_status;
    double last_latest_marks;
    bool last_ever_accepted;

    AttemptStatus last_result_status;
    int last_result_passed;
    int last_result_total;
    double last_result_earned;

    char last_msg_title[128];
    char last_msg_body[512];
    bool last_msg_is_error;
    bool saw_suspend_before_open;
    bool saw_resume_after_open;
} UiStubStats;

void ui_stub_reset(void);
void ui_stub_set_fail_create(bool fail_create);
void ui_stub_push_action(UiAction action, size_t select_index);
const UiStubStats *ui_stub_stats(void);

#endif /* LABCHECK_UI_STUB_CTRL_H */
