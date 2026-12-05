#include "app.h"
#include "compiler.h"
#include "editor.h"
#include "storage.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void print_usage(FILE *stream, const char *prog)
{
    fprintf(stream,
            "Usage: %s [--help]\n\n"
            "LabCheck — Offline C11 Lab Practice Terminal Application\n"
            "Dependencies: interactive TTY, Vim, GCC, and terminal curses runtime.\n"
            "Default paths: data/challenges and user_data.\n",
            (prog != NULL && prog[0] != '\0') ? prog : "labcheck");
}

int main(int argc, char **argv)
{
    AppConfig config;
    char err_buf[LABCHECK_TEST_DETAIL_MAX];

    if (argc == 2 && strcmp(argv[1], "--help") == 0) {
        print_usage(stdout, argv[0]);
        return 0;
    }
    if (argc != 1) {
        fprintf(stderr, "Error: unsupported arguments.\n");
        print_usage(stderr, argv[0]);
        return 1;
    }

    if (geteuid() == 0) {
        fprintf(stderr,
                "Error: LabCheck must not be run as root. "
                "Please run under a normal user account.\n");
        return 1;
    }

    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) {
        fprintf(stderr,
                "Error: LabCheck requires an interactive terminal "
                "(both stdin and stdout must be TTYs).\n");
        return 1;
    }

    if (!editor_check_vim_available()) {
        fprintf(stderr,
                "Error: Vim was not found in PATH. "
                "Install Vim on Ubuntu with: sudo apt install vim\n");
        return 1;
    }

    if (!compiler_check_available()) {
        fprintf(stderr,
                "Error: GCC was not found in PATH. "
                "Install build tools on Ubuntu with: sudo apt install build-essential\n");
        return 1;
    }

    config.challenges_dir = "data/challenges";
    config.user_data_dir = "user_data";

    if (storage_init_dirs(config.user_data_dir, err_buf, sizeof(err_buf)) != 0) {
        fprintf(stderr, "Error: failed to initialize user data directories: %s\n",
                (err_buf[0] != '\0') ? err_buf : "unknown storage error");
        return 1;
    }

    return app_run(&config);
}
