#define _POSIX_C_SOURCE 200809L

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static void sleep_short_ms(long ms)
{
    struct timespec ts;
    ts.tv_sec = ms / 1000L;
    ts.tv_nsec = (ms % 1000L) * 1000000L;
    (void)nanosleep(&ts, NULL);
}

int main(int argc, char **argv)
{
    const char *log_path = getenv("LABCHECK_MOCK_VIM_LOG");
    const char *mode = getenv("LABCHECK_MOCK_VIM_MODE");
    struct sigaction sa_int;
    struct sigaction sa_quit;
    int int_is_dfl = 0;
    int quit_is_dfl = 0;

    if (sigaction(SIGINT, NULL, &sa_int) == 0 && sa_int.sa_handler == SIG_DFL) {
        int_is_dfl = 1;
    }
    if (sigaction(SIGQUIT, NULL, &sa_quit) == 0 && sa_quit.sa_handler == SIG_DFL) {
        quit_is_dfl = 1;
    }

    if (log_path != NULL && log_path[0] != '\0') {
        FILE *fp = fopen(log_path, "w");
        if (fp != NULL) {
            fprintf(fp, "argc=%d\n", argc);
            for (int i = 0; i < argc; i++) {
                fprintf(fp, "argv[%d]=%s\n", i, argv[i]);
            }
            fprintf(fp, "int_dfl=%d\n", int_is_dfl);
            fprintf(fp, "quit_dfl=%d\n", quit_is_dfl);
            fprintf(fp, "pgrp=%ld\n", (long)getpgrp());
            (void)fclose(fp);
        }
    }

    if (mode == NULL || strcmp(mode, "ok") == 0) {
        return 0;
    }
    if (strcmp(mode, "nonzero") == 0) {
        return 3;
    }
    if (strcmp(mode, "signal") == 0) {
        (void)raise(SIGTERM);
        return 1;
    }
    if (strcmp(mode, "modify") == 0 && argc >= 3) {
        sleep_short_ms(10L);
        FILE *fp = fopen(argv[2], "w");
        if (fp == NULL) {
            return 2;
        }
        fprintf(fp, "int main(void) { return 0; }\n");
        if (fclose(fp) != 0) {
            return 2;
        }
        return 0;
    }
    if (strcmp(mode, "atomic_save") == 0 && argc >= 3) {
        char tmp_path[1200];
        FILE *fp;
        int n;
        sleep_short_ms(10L);
        if (strlen(argv[2]) >= 1024U) {
            return 2;
        }
        n = snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", argv[2]);
        if (n < 0 || (size_t)n >= sizeof(tmp_path)) {
            return 2;
        }
        fp = fopen(tmp_path, "w");
        if (fp == NULL) {
            return 2;
        }
        fprintf(fp, "/* atomic save */\n");
        if (fclose(fp) != 0) {
            return 2;
        }
        if (rename(tmp_path, argv[2]) != 0) {
            return 2;
        }
        return 0;
    }
    if (strcmp(mode, "touch_same_size") == 0 && argc >= 3) {
        sleep_short_ms(10L);
        FILE *fp = fopen(argv[2], "w");
        if (fp == NULL) {
            return 2;
        }
        fprintf(fp, "hello");
        if (fclose(fp) != 0) {
            return 2;
        }
        return 0;
    }

    return 4;
}
