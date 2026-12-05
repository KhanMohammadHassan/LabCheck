#include "app.h"
#include "challenge.h"
#include "evaluator.h"
#include "editor.h"
#include "storage.h"
#include "ui.h"

#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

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

static int resolve_abs_dir(const char *dir_arg, char *out_abs, size_t out_size)
{
    char cwd[LABCHECK_DIR_MAX];

    if (dir_arg == NULL || dir_arg[0] == '\0' || out_abs == NULL || out_size == 0) {
        return -1;
    }
    if (dir_arg[0] == '/') {
        size_t len = strlen(dir_arg);
        if (len >= out_size) {
            return -1;
        }
        memcpy(out_abs, dir_arg, len + 1U);
        return 0;
    }
    if (getcwd(cwd, sizeof(cwd)) == NULL || cwd[0] != '/') {
        return -1;
    }
    return join_two_paths(out_abs, out_size, cwd, dir_arg);
}

static bool is_nonempty_regular_file(const char *path)
{
    struct stat st;

    if (path == NULL || path[0] == '\0') {
        return false;
    }
    if (lstat(path, &st) != 0) {
        return false;
    }
    return S_ISREG(st.st_mode) && st.st_size > 0;
}

static void handle_edit_action(UiContext *ui,
                               const Challenge *ch,
                               const char *abs_user_data_dir)
{
    char abs_src_path[LABCHECK_PATH_MAX];
    char rel_src_path[LABCHECK_REL_PATH_MAX];
    char err_buf[LABCHECK_TEST_DETAIL_MAX];
    bool had_nonempty_before;
    EditorResult ed_res;
    int ed_rc;
    int res_rc;

    if (storage_build_submission_path(abs_user_data_dir, ch->id,
                                      abs_src_path, sizeof(abs_src_path),
                                      rel_src_path, sizeof(rel_src_path)) != 0) {
        ui_show_message(ui, "Path Error",
                        "Submission path exceeds maximum allowed length.", true);
        return;
    }

    if (editor_ensure_source_file(abs_src_path, err_buf, sizeof(err_buf)) != 0) {
        ui_show_message(ui, "Source File Error",
                        (err_buf[0] != '\0') ? err_buf : "Cannot prepare source file.",
                        true);
        return;
    }

    had_nonempty_before = is_nonempty_regular_file(abs_src_path);

    if (ui_suspend_for_child(ui) != 0) {
        ui_show_message(ui, "Terminal Error",
                        "Failed to suspend terminal UI before launching Vim.", true);
        return;
    }

    ed_rc = editor_open_vim(abs_src_path, &ed_res);
    res_rc = ui_resume_after_child(ui);
    if (res_rc != 0) {
        ui_show_message(ui, "Terminal Error",
                        "Failed to restore terminal UI after Vim exited.", true);
        return;
    }

    if (ed_rc != 0 || ed_res.kind == EDITOR_EXIT_EXEC_FAILED ||
        ed_res.kind == EDITOR_EXIT_INFRA_ERROR) {
        ui_show_message(ui, "Editor Error",
                        (ed_res.message[0] != '\0') ? ed_res.message : "Failed to run Vim.",
                        true);
        return;
    }

    if (ed_res.kind == EDITOR_EXIT_SIGNALED) {
        ui_show_message(ui, "Vim Terminated",
                        (ed_res.message[0] != '\0') ? ed_res.message : "Vim terminated by signal.",
                        true);
        return;
    }

    if (ed_res.exit_code != 0) {
        if (!ed_res.file_exists_after || !ed_res.file_non_empty) {
            ui_show_message(ui, "No Source Saved",
                            "Vim exited with a non-zero status and the source file is empty. "
                            "Save your code with :wq before running tests.",
                            false);
        } else {
            ui_show_message(ui, "Vim Exited Non-Zero",
                            "Vim returned a non-zero exit code; the saved source on disk remains intact.",
                            false);
        }
        return;
    }

    if (!ed_res.file_exists_after || !ed_res.file_non_empty) {
        ui_show_message(ui, "Empty Source File",
                        "No non-empty source was saved. Open Vim and save with :w or :wq before evaluating.",
                        false);
    } else if (!ed_res.file_modified && had_nonempty_before) {
        ui_show_message(ui, "Source Unchanged",
                        "No new edits were saved; your existing saved source file remains available.",
                        false);
    }
}

static bool handle_evaluate_action(UiContext *ui,
                                   const Challenge *ch,
                                   const ChallengeList *challenges,
                                   const char *abs_user_data_dir,
                                   const char *abs_work_root,
                                   const char *attempts_tsv_path,
                                   ProgressSummary *progress,
                                   AttemptResult *out_attempt)
{
    char abs_src_path[LABCHECK_PATH_MAX];
    char rel_src_path[LABCHECK_REL_PATH_MAX];
    char abs_bin_path[LABCHECK_PATH_MAX];
    char err_buf[LABCHECK_TEST_DETAIL_MAX];
    char warn_buf[LABCHECK_TEST_DETAIL_MAX];
    AttemptRecord rec;
    time_t now_ts;
    int eval_rc;

    if (storage_build_submission_path(abs_user_data_dir, ch->id,
                                      abs_src_path, sizeof(abs_src_path),
                                      rel_src_path, sizeof(rel_src_path)) != 0 ||
        storage_build_binary_path(abs_user_data_dir, ch->id,
                                  abs_bin_path, sizeof(abs_bin_path)) != 0) {
        ui_show_message(ui, "Path Error",
                        "Submission or binary path exceeds maximum allowed length.", true);
        return false;
    }

    if (!is_nonempty_regular_file(abs_src_path)) {
        ui_show_message(ui, "No Saved Source",
                        "Source file is missing or empty. Use Edit (Vim) and save with :wq first.",
                        false);
        return false;
    }

    attempt_result_free(out_attempt);
    eval_rc = evaluator_evaluate_submission(ch, abs_src_path, abs_bin_path,
                                            abs_work_root, out_attempt);

    if (eval_rc != 0 || out_attempt->status == ATTEMPT_INFRA_ERROR) {
        return true;
    }

    now_ts = time(NULL);
    if (now_ts == (time_t)-1) {
        ui_show_message(ui, "Clock Error",
                        "Failed to read current time; attempt was not persisted.", true);
        return true;
    }

    memset(&rec, 0, sizeof(rec));
    memcpy(rec.challenge_id, ch->id, strlen(ch->id) + 1U);
    rec.attempt_no = storage_next_attempt_no(progress, ch->id);
    rec.timestamp = now_ts;
    rec.status = out_attempt->status;
    rec.passed_tests = out_attempt->passed_tests;
    rec.total_tests = out_attempt->total_tests;
    rec.max_marks = out_attempt->max_marks;
    rec.earned_marks = out_attempt->earned_marks;
    memcpy(rec.challenge_rel_dir, ch->rel_dir, strlen(ch->rel_dir) + 1U);
    memcpy(rec.source_rel_path, rel_src_path, strlen(rel_src_path) + 1U);

    if (storage_append_attempt(attempts_tsv_path, &rec, err_buf, sizeof(err_buf)) != 0) {
        ui_show_message(ui, "Storage Error",
                        (err_buf[0] != '\0') ? err_buf : "Failed to save attempt to attempts.tsv.",
                        true);
        return true;
    }

    if (storage_load_progress(attempts_tsv_path, challenges, progress,
                              warn_buf, sizeof(warn_buf)) != 0) {
        ui_show_message(ui, "Storage Warning",
                        (warn_buf[0] != '\0') ? warn_buf : "Attempt saved, but progress reload failed.",
                        true);
    } else if (warn_buf[0] != '\0') {
        ui_show_message(ui, "History Warning", warn_buf, false);
    }

    return true;
}

int app_run(const AppConfig *config)
{
    UiContext *ui = NULL;
    ChallengeList challenges;
    ProgressSummary progress;
    AttemptResult last_attempt;
    char abs_user_data_dir[LABCHECK_DIR_MAX];
    char abs_work_root[LABCHECK_DIR_MAX + 16];
    char attempts_tsv_path[LABCHECK_PATH_MAX];
    char err_buf[LABCHECK_TEST_DETAIL_MAX];
    char warn_buf[LABCHECK_TEST_DETAIL_MAX];
    AppState state = APP_STATE_CHALLENGE_LIST;
    size_t selected_idx = 0;
    int exit_code = 0;

    memset(&challenges, 0, sizeof(challenges));
    memset(&progress, 0, sizeof(progress));
    memset(&last_attempt, 0, sizeof(last_attempt));
    memset(err_buf, 0, sizeof(err_buf));
    memset(warn_buf, 0, sizeof(warn_buf));

    if (config == NULL || config->challenges_dir == NULL || config->challenges_dir[0] == '\0' ||
        config->user_data_dir == NULL || config->user_data_dir[0] == '\0') {
        fprintf(stderr, "Error: invalid AppConfig.\n");
        return 1;
    }

    if (resolve_abs_dir(config->user_data_dir, abs_user_data_dir, sizeof(abs_user_data_dir)) != 0 ||
        join_two_paths(abs_work_root, sizeof(abs_work_root), abs_user_data_dir, "build") != 0 ||
        join_two_paths(attempts_tsv_path, sizeof(attempts_tsv_path), abs_user_data_dir, "attempts.tsv") != 0) {
        fprintf(stderr, "Error: user_data_dir path exceeds maximum supported bounds.\n");
        return 1;
    }

    if (storage_init_dirs(abs_user_data_dir, err_buf, sizeof(err_buf)) != 0) {
        fprintf(stderr, "Error: failed to initialize user data directories: %s\n",
                (err_buf[0] != '\0') ? err_buf : "storage init failed");
        return 1;
    }

    ui = ui_create();
    if (ui == NULL) {
        fprintf(stderr, "Error: failed to initialize terminal UI.\n");
        return 1;
    }

    if (challenge_load_all(config->challenges_dir, &challenges, err_buf, sizeof(err_buf)) != 0) {
        ui_show_message(ui, "Challenge Bank Error",
                        (err_buf[0] != '\0') ? err_buf : "Failed to load challenge bundles.",
                        true);
        exit_code = 1;
        goto cleanup;
    }

    if (challenges.count == 0) {
        ui_show_message(ui, "Empty Challenge Bank",
                        "No challenge bundles were found under the configured challenges directory.",
                        false);
        exit_code = 0;
        goto cleanup;
    }

    if (storage_load_progress(attempts_tsv_path, &challenges, &progress,
                              warn_buf, sizeof(warn_buf)) != 0) {
        ui_show_message(ui, "Storage Error",
                        (warn_buf[0] != '\0') ? warn_buf : "Failed to read attempt history.",
                        true);
        memset(&progress, 0, sizeof(progress));
    } else if (warn_buf[0] != '\0') {
        ui_show_message(ui, "History Warning", warn_buf, false);
    }

    while (state != APP_STATE_EXIT) {
        if (selected_idx >= challenges.count) {
            selected_idx = 0;
        }

        if (state == APP_STATE_CHALLENGE_LIST) {
            UiAction act = ui_show_challenge_list(ui, &challenges, &progress, &selected_idx);
            if (act == UI_ACTION_SELECT_CHALLENGE) {
                state = APP_STATE_CHALLENGE_DETAIL;
            } else if (act == UI_ACTION_QUIT || act == UI_ACTION_BACK) {
                state = APP_STATE_EXIT;
            }
        } else if (state == APP_STATE_CHALLENGE_DETAIL) {
            const Challenge *ch = &challenges.items[selected_idx];
            const ChallengeProgress *cp = storage_find_progress(&progress, ch->id);
            char abs_src_path[LABCHECK_PATH_MAX];
            bool has_saved = false;
            UiAction act;

            if (storage_build_submission_path(abs_user_data_dir, ch->id,
                                              abs_src_path, sizeof(abs_src_path),
                                              NULL, 0) == 0) {
                has_saved = is_nonempty_regular_file(abs_src_path);
            }

            act = ui_show_challenge_detail(ui, ch, cp, has_saved);
            if (act == UI_ACTION_BACK) {
                state = APP_STATE_CHALLENGE_LIST;
            } else if (act == UI_ACTION_QUIT) {
                state = APP_STATE_EXIT;
            } else if (act == UI_ACTION_EDIT_VIM) {
                handle_edit_action(ui, ch, abs_user_data_dir);
            } else if (act == UI_ACTION_RUN_EVALUATION) {
                if (handle_evaluate_action(ui, ch, &challenges,
                                           abs_user_data_dir, abs_work_root,
                                           attempts_tsv_path, &progress,
                                           &last_attempt)) {
                    state = APP_STATE_ATTEMPT_RESULT;
                }
            }
        } else if (state == APP_STATE_ATTEMPT_RESULT) {
            const Challenge *ch = &challenges.items[selected_idx];
            UiAction act = ui_show_attempt_result(ui, ch, &last_attempt);
            if (act == UI_ACTION_BACK) {
                state = APP_STATE_CHALLENGE_DETAIL;
            } else if (act == UI_ACTION_SELECT_CHALLENGE) {
                state = APP_STATE_CHALLENGE_LIST;
            } else if (act == UI_ACTION_QUIT) {
                state = APP_STATE_EXIT;
            }
        }
    }

cleanup:
    attempt_result_free(&last_attempt);
    challenge_list_free(&challenges);
    ui_destroy(ui);
    return exit_code;
}
