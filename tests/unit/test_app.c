#include "app.h"
#include "storage.h"
#include "../mocks/editor_stub_ctrl.h"
#include "../mocks/ui_stub_ctrl.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define ASSERT_TRUE(cond)                                                     \
    do {                                                                      \
        if (!(cond)) {                                                        \
            fprintf(stderr, "ASSERT_TRUE failed at %s:%d: %s\n",              \
                    __FILE__, __LINE__, #cond);                               \
            return 1;                                                         \
        }                                                                     \
    } while (0)

#define ASSERT_EQ_INT(expected, actual)                                       \
    do {                                                                      \
        int _exp = (expected);                                                \
        int _act = (actual);                                                  \
        if (_exp != _act) {                                                   \
            fprintf(stderr, "ASSERT_EQ_INT failed at %s:%d: expected %d, "    \
                            "got %d\n", __FILE__, __LINE__, _exp, _act);      \
            return 1;                                                         \
        }                                                                     \
    } while (0)

static int join_path(char *dst, size_t dst_size, const char *base, const char *leaf)
{
    size_t blen = strlen(base);
    size_t llen = strlen(leaf);
    bool has_slash = (blen > 0 && base[blen - 1U] == '/');
    size_t need = blen + (has_slash ? 0U : 1U) + llen + 1U;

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

static int remove_tree(const char *path)
{
    struct stat st;
    if (lstat(path, &st) != 0) {
        return (errno == ENOENT) ? 0 : -1;
    }
    if (!S_ISDIR(st.st_mode)) {
        return unlink(path);
    }
    {
        DIR *dir = opendir(path);
        struct dirent *ent;
        int rc = 0;
        if (dir == NULL) {
            return -1;
        }
        while ((ent = readdir(dir)) != NULL) {
            char child[LABCHECK_PATH_MAX + 512];
            if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
                continue;
            }
            if (join_path(child, sizeof(child), path, ent->d_name) != 0) {
                rc = -1;
                continue;
            }
            if (remove_tree(child) != 0) {
                rc = -1;
            }
        }
        closedir(dir);
        if (rmdir(path) != 0) {
            rc = -1;
        }
        return rc;
    }
}

static int write_text_file(const char *path, const char *text)
{
    FILE *fp = fopen(path, "wb");
    size_t len = strlen(text);

    if (fp == NULL) {
        return -1;
    }
    if (len > 0 && fwrite(text, 1, len, fp) != len) {
        fclose(fp);
        return -1;
    }
    return (fclose(fp) == 0) ? 0 : -1;
}

static int count_open_fds(void)
{
    int count = 0;
    for (int fd = 0; fd < LABCHECK_MAX_FD_CLOSE; fd++) {
        if (fcntl(fd, F_GETFD) != -1 || errno != EBADF) {
            count++;
        }
    }
    return count;
}

static int count_file_lines(const char *path)
{
    FILE *fp = fopen(path, "r");
    char buf[LABCHECK_TSV_LINE_MAX];
    int count = 0;

    if (fp == NULL) {
        return -1;
    }
    while (fgets(buf, sizeof(buf), fp) != NULL) {
        count++;
    }
    fclose(fp);
    return count;
}

static int create_test_bundle(const char *root, int exp_num, int q_num, int marks, bool malformed)
{
    char exp_name[32];
    char q_name[16];
    char exp_dir[LABCHECK_PATH_MAX];
    char q_dir[LABCHECK_PATH_MAX];
    char sub[LABCHECK_PATH_MAX + 64];
    char meta[1024];

    snprintf(exp_name, sizeof(exp_name), "experiment_%02d", exp_num);
    snprintf(q_name, sizeof(q_name), "Q%02d", q_num);
    if (join_path(exp_dir, sizeof(exp_dir), root, exp_name) != 0) {
        return -1;
    }
    if (mkdir(exp_dir, 0700) != 0 && errno != EEXIST) {
        return -1;
    }
    if (join_path(q_dir, sizeof(q_dir), exp_dir, q_name) != 0 ||
        mkdir(q_dir, 0700) != 0) {
        return -1;
    }

    snprintf(meta, sizeof(meta),
             "id=EXP%02d-Q%02d\n"
             "experiment=%d\n"
             "question=%d.%d\n"
             "title=App Test %d.%d\n"
             "marks=%d\n"
             "comparator=exact\n"
             "test_count=1\n"
             "sample_count=1\n"
             "timeout_ms=1000\n"
             "memory_limit_mb=256\n"
             "output_limit_bytes=65536\n"
             "max_open_fds=64\n"
             "reference_solution=reference.c\n"
             "input_mode=stdin\n"
             "output_mode=stdout\n"
             "file_check_count=0\n"
             "source_status=generated\n",
             exp_num, q_num, exp_num, exp_num, q_num, exp_num, q_num, marks);

    if (join_path(sub, sizeof(sub), q_dir, "meta.cfg") != 0 ||
        write_text_file(sub, meta) != 0) {
        return -1;
    }
    if (!malformed) {
        if (join_path(sub, sizeof(sub), q_dir, "problem.txt") != 0 ||
            write_text_file(sub, "Read two ints and print their sum.\n") != 0) {
            return -1;
        }
    }
    if (join_path(sub, sizeof(sub), q_dir, "source_note.txt") != 0 ||
        write_text_file(sub, "M6 test fixture.\n") != 0 ||
        join_path(sub, sizeof(sub), q_dir, "reference.c") != 0 ||
        write_text_file(sub, "#include <stdio.h>\nint main(void){int a,b;if(scanf(\"%d %d\",&a,&b)!=2)return 1;printf(\"%d\\n\",a+b);return 0;}\n") != 0 ||
        join_path(sub, sizeof(sub), q_dir, "samples") != 0 ||
        mkdir(sub, 0700) != 0 ||
        join_path(sub, sizeof(sub), q_dir, "samples/01.in") != 0 ||
        write_text_file(sub, "1 2\n") != 0 ||
        join_path(sub, sizeof(sub), q_dir, "samples/01.out") != 0 ||
        write_text_file(sub, "3\n") != 0 ||
        join_path(sub, sizeof(sub), q_dir, "tests") != 0 ||
        mkdir(sub, 0700) != 0 ||
        join_path(sub, sizeof(sub), q_dir, "tests/01.in") != 0 ||
        write_text_file(sub, "4 6\n") != 0 ||
        join_path(sub, sizeof(sub), q_dir, "tests/01.out") != 0 ||
        write_text_file(sub, "10\n") != 0) {
        return -1;
    }
    return 0;
}

static int test_empty_malformed_and_ui_create_fail(const char *tmp_root)
{
    char empty_bank[LABCHECK_DIR_MAX];
    char bad_bank[LABCHECK_DIR_MAX];
    char udata[LABCHECK_DIR_MAX];
    AppConfig cfg;
    const UiStubStats *st;

    ASSERT_EQ_INT(0, join_path(empty_bank, sizeof(empty_bank), tmp_root, "empty_bank"));
    ASSERT_EQ_INT(0, join_path(bad_bank, sizeof(bad_bank), tmp_root, "bad_bank"));
    ASSERT_EQ_INT(0, join_path(udata, sizeof(udata), tmp_root, "udata_1"));
    ASSERT_EQ_INT(0, mkdir(empty_bank, 0700));
    ASSERT_EQ_INT(0, mkdir(bad_bank, 0700));
    ASSERT_EQ_INT(0, create_test_bundle(bad_bank, 1, 1, 10, true));

    /* ui_create() returning NULL fails safely without crash. */
    ui_stub_reset();
    editor_stub_reset();
    ui_stub_set_fail_create(true);
    cfg.challenges_dir = empty_bank;
    cfg.user_data_dir = udata;
    ASSERT_EQ_INT(1, app_run(&cfg));
    st = ui_stub_stats();
    ASSERT_EQ_INT(1, st->create_calls);
    ASSERT_EQ_INT(0, st->destroy_calls);

    /* Empty challenge bank -> clean exit 0 with informational message. */
    ui_stub_reset();
    ASSERT_EQ_INT(0, app_run(&cfg));
    st = ui_stub_stats();
    ASSERT_EQ_INT(1, st->create_calls);
    ASSERT_EQ_INT(1, st->destroy_calls);
    ASSERT_EQ_INT(1, st->message_calls);
    ASSERT_TRUE(!st->last_msg_is_error);

    /* Malformed bundle -> non-zero exit with error message. */
    ui_stub_reset();
    cfg.challenges_dir = bad_bank;
    ASSERT_EQ_INT(1, app_run(&cfg));
    st = ui_stub_stats();
    ASSERT_EQ_INT(1, st->create_calls);
    ASSERT_EQ_INT(1, st->destroy_calls);
    ASSERT_EQ_INT(1, st->message_calls);
    ASSERT_TRUE(st->last_msg_is_error);
    return 0;
}

static int test_navigation_edit_handoff_and_empty_guard(const char *tmp_root)
{
    char bank[LABCHECK_DIR_MAX];
    char udata[LABCHECK_DIR_MAX];
    char tsv[LABCHECK_PATH_MAX];
    AppConfig cfg;
    const UiStubStats *st;

    ASSERT_EQ_INT(0, join_path(bank, sizeof(bank), tmp_root, "nav_bank"));
    ASSERT_EQ_INT(0, join_path(udata, sizeof(udata), tmp_root, "udata_nav"));
    ASSERT_EQ_INT(0, join_path(tsv, sizeof(tsv), udata, "attempts.tsv"));
    ASSERT_EQ_INT(0, mkdir(bank, 0700));
    ASSERT_EQ_INT(0, create_test_bundle(bank, 1, 1, 20, false));
    ASSERT_EQ_INT(0, create_test_bundle(bank, 1, 2, 10, false));

    /* List -> Select(0) -> Detail -> Back -> List -> Select(1) -> Detail -> Edit(empty) -> Eval(blocked) -> Quit */
    ui_stub_reset();
    editor_stub_reset();
    editor_stub_set_mode(EDITOR_STUB_NO_CHANGE, NULL);

    ui_stub_push_action(UI_ACTION_SELECT_CHALLENGE, 0);
    ui_stub_push_action(UI_ACTION_BACK, 0);
    ui_stub_push_action(UI_ACTION_SELECT_CHALLENGE, 1);
    ui_stub_push_action(UI_ACTION_EDIT_VIM, 1);
    ui_stub_push_action(UI_ACTION_RUN_EVALUATION, 1);
    ui_stub_push_action(UI_ACTION_QUIT, 1);

    cfg.challenges_dir = bank;
    cfg.user_data_dir = udata;
    ASSERT_EQ_INT(0, app_run(&cfg));

    st = ui_stub_stats();
    ASSERT_EQ_INT(2, (int)st->list_count_seen);
    ASSERT_EQ_INT(2, st->list_calls);
    ASSERT_EQ_INT(4, st->detail_calls);
    ASSERT_EQ_INT(0, st->result_calls);
    ASSERT_EQ_INT(1, editor_stub_open_calls());
    ASSERT_EQ_INT(1, st->suspend_calls);
    ASSERT_EQ_INT(1, st->resume_calls);
    ASSERT_EQ_INT(1, editor_stub_suspend_balance_at_open());
    ASSERT_EQ_INT(2, st->message_calls);
    ASSERT_TRUE(access(tsv, F_OK) != 0);

    /* Editor exec fail and signal termination still resume UI unconditionally. */
    ui_stub_reset();
    editor_stub_reset();
    editor_stub_set_mode(EDITOR_STUB_EXEC_FAIL, NULL);
    ui_stub_push_action(UI_ACTION_SELECT_CHALLENGE, 0);
    ui_stub_push_action(UI_ACTION_EDIT_VIM, 0);
    ui_stub_push_action(UI_ACTION_QUIT, 0);
    ASSERT_EQ_INT(0, app_run(&cfg));
    st = ui_stub_stats();
    ASSERT_EQ_INT(1, st->suspend_calls);
    ASSERT_EQ_INT(1, st->resume_calls);
    ASSERT_TRUE(st->last_msg_is_error);

    ui_stub_reset();
    editor_stub_reset();
    editor_stub_set_mode(EDITOR_STUB_SIGNAL, NULL);
    ui_stub_push_action(UI_ACTION_SELECT_CHALLENGE, 0);
    ui_stub_push_action(UI_ACTION_EDIT_VIM, 0);
    ui_stub_push_action(UI_ACTION_QUIT, 0);
    ASSERT_EQ_INT(0, app_run(&cfg));
    st = ui_stub_stats();
    ASSERT_EQ_INT(1, st->suspend_calls);
    ASSERT_EQ_INT(1, st->resume_calls);
    ASSERT_TRUE(st->last_msg_is_error);
    return 0;
}

static int test_eval_persist_best_latest_and_infra_exclusion(const char *tmp_root)
{
    char bank[LABCHECK_DIR_MAX];
    char udata[LABCHECK_DIR_MAX];
    char tsv[LABCHECK_PATH_MAX];
    char empty_path_dir[LABCHECK_DIR_MAX];
    const char *orig_path = getenv("PATH");
    char saved_path[4096];
    AppConfig cfg;
    const UiStubStats *st;
    ProgressSummary sum;
    const ChallengeProgress *cp;
    char warn[256];

    ASSERT_TRUE(orig_path != NULL);
    ASSERT_TRUE(strlen(orig_path) < sizeof(saved_path));
    memcpy(saved_path, orig_path, strlen(orig_path) + 1U);

    ASSERT_EQ_INT(0, join_path(bank, sizeof(bank), tmp_root, "eval_bank"));
    ASSERT_EQ_INT(0, join_path(udata, sizeof(udata), tmp_root, "udata_eval"));
    ASSERT_EQ_INT(0, join_path(tsv, sizeof(tsv), udata, "attempts.tsv"));
    ASSERT_EQ_INT(0, mkdir(bank, 0700));
    ASSERT_EQ_INT(0, create_test_bundle(bank, 1, 1, 20, false));

    cfg.challenges_dir = bank;
    cfg.user_data_dir = udata;

    /* 1. Valid submission -> ATTEMPT_ACCEPTED (20.0/20). */
    ui_stub_reset();
    editor_stub_reset();
    editor_stub_set_mode(EDITOR_STUB_WRITE_CODE,
        "#include <stdio.h>\n"
        "int main(void){int a,b;if(scanf(\"%d %d\",&a,&b)!=2)return 1;printf(\"%d\\n\",a+b);return 0;}\n");
    ui_stub_push_action(UI_ACTION_SELECT_CHALLENGE, 0);
    ui_stub_push_action(UI_ACTION_EDIT_VIM, 0);
    ui_stub_push_action(UI_ACTION_RUN_EVALUATION, 0);
    ui_stub_push_action(UI_ACTION_BACK, 0);
    ui_stub_push_action(UI_ACTION_QUIT, 0);
    ASSERT_EQ_INT(0, app_run(&cfg));
    st = ui_stub_stats();
    ASSERT_EQ_INT(ATTEMPT_ACCEPTED, st->last_result_status);
    ASSERT_TRUE(fabs(st->last_result_earned - 20.0) < 1e-9);
    ASSERT_EQ_INT(1, count_file_lines(tsv));

    /* 2. Compile error -> ATTEMPT_COMPILE_ERROR persisted at 0.00 marks. */
    ui_stub_reset();
    editor_stub_reset();
    editor_stub_set_mode(EDITOR_STUB_WRITE_CODE, "int main(void){ int bad = ; return bad; }\n");
    ui_stub_push_action(UI_ACTION_SELECT_CHALLENGE, 0);
    ui_stub_push_action(UI_ACTION_EDIT_VIM, 0);
    ui_stub_push_action(UI_ACTION_RUN_EVALUATION, 0);
    ui_stub_push_action(UI_ACTION_QUIT, 0);
    ASSERT_EQ_INT(0, app_run(&cfg));
    st = ui_stub_stats();
    ASSERT_EQ_INT(ATTEMPT_COMPILE_ERROR, st->last_result_status);
    ASSERT_TRUE(fabs(st->last_result_earned - 0.0) < 1e-9);
    ASSERT_EQ_INT(2, count_file_lines(tsv));

    /* 3. Wrong answer -> ATTEMPT_FAILED persisted, best_marks remains 20.00! */
    ui_stub_reset();
    editor_stub_reset();
    editor_stub_set_mode(EDITOR_STUB_WRITE_CODE,
        "#include <stdio.h>\nint main(void){printf(\"999\\n\");return 0;}\n");
    ui_stub_push_action(UI_ACTION_SELECT_CHALLENGE, 0);
    ui_stub_push_action(UI_ACTION_EDIT_VIM, 0);
    ui_stub_push_action(UI_ACTION_RUN_EVALUATION, 0);
    ui_stub_push_action(UI_ACTION_BACK, 0);
    ui_stub_push_action(UI_ACTION_QUIT, 0);
    ASSERT_EQ_INT(0, app_run(&cfg));
    st = ui_stub_stats();
    ASSERT_EQ_INT(ATTEMPT_FAILED, st->last_result_status);
    ASSERT_TRUE(st->saw_progress);
    ASSERT_TRUE(fabs(st->last_best_marks - 20.0) < 1e-9);
    ASSERT_EQ_INT(ATTEMPT_FAILED, st->last_latest_status);
    ASSERT_TRUE(fabs(st->last_latest_marks - 0.0) < 1e-9);
    ASSERT_TRUE(st->last_ever_accepted);
    ASSERT_EQ_INT(3, count_file_lines(tsv));

    /* 4. Infrastructure error (gcc missing) -> shown as ATTEMPT_INFRA_ERROR, NOT persisted. */
    ASSERT_EQ_INT(0, join_path(empty_path_dir, sizeof(empty_path_dir), tmp_root, "no_gcc"));
    ASSERT_EQ_INT(0, mkdir(empty_path_dir, 0700));
    ASSERT_EQ_INT(0, setenv("PATH", empty_path_dir, 1));

    ui_stub_reset();
    editor_stub_reset();
    ui_stub_push_action(UI_ACTION_SELECT_CHALLENGE, 0);
    ui_stub_push_action(UI_ACTION_RUN_EVALUATION, 0);
    ui_stub_push_action(UI_ACTION_QUIT, 0);
    ASSERT_EQ_INT(0, app_run(&cfg));
    (void)setenv("PATH", saved_path, 1);

    st = ui_stub_stats();
    ASSERT_EQ_INT(ATTEMPT_INFRA_ERROR, st->last_result_status);
    ASSERT_EQ_INT(3, count_file_lines(tsv));

    ASSERT_EQ_INT(0, storage_load_progress(tsv, NULL, &sum, warn, sizeof(warn)));
    cp = storage_find_progress(&sum, "EXP01-Q01");
    ASSERT_TRUE(cp != NULL);
    ASSERT_EQ_INT(3, cp->attempt_count);
    ASSERT_TRUE(fabs(cp->best_marks - 20.0) < 1e-9);
    ASSERT_EQ_INT(ATTEMPT_FAILED, cp->latest_status);
    return 0;
}

static int test_storage_failure_and_repeated_runs(const char *tmp_root)
{
    char bank[LABCHECK_DIR_MAX];
    char udata[LABCHECK_DIR_MAX];
    char tsv[LABCHECK_PATH_MAX];
    char real_tsv[LABCHECK_PATH_MAX];
    char err[256];
    AppConfig cfg;
    const UiStubStats *st;
    int initial_fds;

    ASSERT_EQ_INT(0, join_path(bank, sizeof(bank), tmp_root, "stor_bank"));
    ASSERT_EQ_INT(0, join_path(udata, sizeof(udata), tmp_root, "udata_stor"));
    ASSERT_EQ_INT(0, join_path(tsv, sizeof(tsv), udata, "attempts.tsv"));
    ASSERT_EQ_INT(0, join_path(real_tsv, sizeof(real_tsv), tmp_root, "real.tsv"));
    ASSERT_EQ_INT(0, mkdir(bank, 0700));
    ASSERT_EQ_INT(0, create_test_bundle(bank, 1, 1, 10, false));
    ASSERT_EQ_INT(0, write_text_file(real_tsv, ""));

    cfg.challenges_dir = bank;
    cfg.user_data_dir = udata;
    ASSERT_EQ_INT(0, storage_init_dirs(udata, err, sizeof(err)));
    ASSERT_EQ_INT(0, symlink(real_tsv, tsv));

    ui_stub_reset();
    editor_stub_reset();
    editor_stub_set_mode(EDITOR_STUB_WRITE_CODE,
        "#include <stdio.h>\n"
        "int main(void){int a,b;if(scanf(\"%d %d\",&a,&b)!=2)return 1;printf(\"%d\\n\",a+b);return 0;}\n");
    ui_stub_push_action(UI_ACTION_SELECT_CHALLENGE, 0);
    ui_stub_push_action(UI_ACTION_EDIT_VIM, 0);
    ui_stub_push_action(UI_ACTION_RUN_EVALUATION, 0);
    ui_stub_push_action(UI_ACTION_QUIT, 0);
    ASSERT_EQ_INT(0, app_run(&cfg));
    st = ui_stub_stats();
    ASSERT_TRUE(st->message_calls >= 1);
    ASSERT_TRUE(st->last_msg_is_error);

    /* Repeated app_run cycles without symlink error leave no open FD leaks. */
    ASSERT_EQ_INT(0, unlink(tsv));
    initial_fds = count_open_fds();
    for (int i = 0; i < 6; i++) {
        ui_stub_reset();
        editor_stub_reset();
        ui_stub_push_action(UI_ACTION_SELECT_CHALLENGE, 0);
        ui_stub_push_action(UI_ACTION_QUIT, 0);
        ASSERT_EQ_INT(0, app_run(&cfg));
    }
    ASSERT_EQ_INT(initial_fds, count_open_fds());
    return 0;
}

int main(void)
{
    char tmp_template[] = "/tmp/labcheck_m6_app_XXXXXX";
    char *tmp_root = mkdtemp(tmp_template);
    int failures = 0;

    if (tmp_root == NULL) {
        fprintf(stderr, "mkdtemp failed\n");
        return 1;
    }

    if (test_empty_malformed_and_ui_create_fail(tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: empty_malformed_and_ui_create_fail\n");
    }
    if (test_navigation_edit_handoff_and_empty_guard(tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: navigation_edit_handoff_and_empty_guard\n");
    }
    if (test_eval_persist_best_latest_and_infra_exclusion(tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: eval_persist_best_latest_and_infra_exclusion\n");
    }
    if (test_storage_failure_and_repeated_runs(tmp_root) != 0) {
        failures++;
    } else {
        printf("PASS: storage_failure_and_repeated_runs\n");
    }

    (void)remove_tree(tmp_root);
    printf("Summary: %d/4 tests passed.\n", 4 - failures);
    return (failures == 0) ? 0 : 1;
}
