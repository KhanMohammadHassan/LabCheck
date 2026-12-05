#include "ui_stub_ctrl.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define UI_STUB_MAX_ACTIONS 64

typedef struct {
    UiAction action;
    size_t select_index;
} ScriptedAction;

struct UiContext {
    bool active;
    bool suspended;
};

static UiStubStats g_stats;
static ScriptedAction g_queue[UI_STUB_MAX_ACTIONS];
static size_t g_q_head = 0;
static size_t g_q_tail = 0;
static bool g_fail_create = false;

static void copy_bounded(char *dst, size_t dst_size, const char *src)
{
    size_t len;

    if (dst == NULL || dst_size == 0) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    len = strlen(src);
    if (len >= dst_size) {
        len = dst_size - 1U;
    }
    memcpy(dst, src, len);
    dst[len] = '\0';
}

static ScriptedAction pop_action(void)
{
    ScriptedAction act;
    if (g_q_head < g_q_tail) {
        act = g_queue[g_q_head++];
        return act;
    }
    act.action = UI_ACTION_QUIT;
    act.select_index = 0;
    return act;
}

void ui_stub_reset(void)
{
    memset(&g_stats, 0, sizeof(g_stats));
    memset(g_queue, 0, sizeof(g_queue));
    g_q_head = 0;
    g_q_tail = 0;
    g_fail_create = false;
}

void ui_stub_set_fail_create(bool fail_create)
{
    g_fail_create = fail_create;
}

void ui_stub_push_action(UiAction action, size_t select_index)
{
    if (g_q_tail < UI_STUB_MAX_ACTIONS) {
        g_queue[g_q_tail].action = action;
        g_queue[g_q_tail].select_index = select_index;
        g_q_tail++;
    }
}

const UiStubStats *ui_stub_stats(void)
{
    return &g_stats;
}

UiContext *ui_create(void)
{
    UiContext *ctx;

    g_stats.create_calls++;
    if (g_fail_create) {
        return NULL;
    }
    ctx = calloc(1, sizeof(*ctx));
    if (ctx != NULL) {
        ctx->active = true;
    }
    return ctx;
}

void ui_destroy(UiContext *ui)
{
    if (ui == NULL) {
        return;
    }
    g_stats.destroy_calls++;
    ui->active = false;
    free(ui);
}

int ui_suspend_for_child(UiContext *ui)
{
    if (ui == NULL || !ui->active) {
        return -1;
    }
    ui->suspended = true;
    g_stats.suspend_calls++;
    return 0;
}

int ui_resume_after_child(UiContext *ui)
{
    if (ui == NULL || !ui->active || !ui->suspended) {
        return -1;
    }
    ui->suspended = false;
    g_stats.resume_calls++;
    return 0;
}

UiAction ui_show_challenge_list(UiContext *ui,
                                const ChallengeList *challenges,
                                const ProgressSummary *progress,
                                size_t *in_out_selected_index)
{
    ScriptedAction act;

    (void)progress;
    if (ui == NULL || !ui->active) {
        return UI_ACTION_QUIT;
    }
    g_stats.list_calls++;
    g_stats.list_count_seen = (challenges != NULL) ? challenges->count : 0;

    act = pop_action();
    if (in_out_selected_index != NULL && challenges != NULL &&
        act.select_index < challenges->count) {
        *in_out_selected_index = act.select_index;
    }
    return act.action;
}

UiAction ui_show_challenge_detail(UiContext *ui,
                                  const Challenge *challenge,
                                  const ChallengeProgress *progress,
                                  bool has_saved_source)
{
    ScriptedAction act;

    (void)challenge;
    if (ui == NULL || !ui->active) {
        return UI_ACTION_QUIT;
    }
    g_stats.detail_calls++;
    g_stats.last_has_saved_source = has_saved_source;
    if (progress != NULL && progress->has_latest) {
        g_stats.saw_progress = true;
        g_stats.last_best_marks = progress->best_marks;
        g_stats.last_latest_status = progress->latest_status;
        g_stats.last_latest_marks = progress->latest_marks;
        g_stats.last_ever_accepted = progress->ever_accepted;
    } else {
        g_stats.saw_progress = false;
    }

    act = pop_action();
    return act.action;
}

UiAction ui_show_attempt_result(UiContext *ui,
                                const Challenge *challenge,
                                const AttemptResult *result)
{
    ScriptedAction act;

    (void)challenge;
    if (ui == NULL || !ui->active) {
        return UI_ACTION_QUIT;
    }
    g_stats.result_calls++;
    if (result != NULL) {
        g_stats.last_result_status = result->status;
        g_stats.last_result_passed = result->passed_tests;
        g_stats.last_result_total = result->total_tests;
        g_stats.last_result_earned = result->earned_marks;
    }

    act = pop_action();
    return act.action;
}

void ui_show_message(UiContext *ui,
                     const char *title,
                     const char *message,
                     bool is_error)
{
    (void)ui;
    g_stats.message_calls++;
    g_stats.last_msg_is_error = is_error;
    copy_bounded(g_stats.last_msg_title, sizeof(g_stats.last_msg_title), title);
    copy_bounded(g_stats.last_msg_body, sizeof(g_stats.last_msg_body), message);
}
