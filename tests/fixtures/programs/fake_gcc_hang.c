#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

int main(void)
{
    const char *pid_file = getenv("LABCHECK_FAKE_GCC_PID_FILE");
    pid_t child = fork();

    if (child < 0) {
        return 1;
    }
    if (child == 0) {
        if (pid_file != NULL && pid_file[0] != '\0') {
            FILE *fp = fopen(pid_file, "w");
            if (fp != NULL) {
                fprintf(fp, "%ld\n", (long)getpid());
                fclose(fp);
            }
        }
        for (;;) {
            struct timespec ts;
            ts.tv_sec = 1;
            ts.tv_nsec = 0;
            nanosleep(&ts, NULL);
        }
    }

    for (;;) {
        struct timespec ts;
        ts.tv_sec = 1;
        ts.tv_nsec = 0;
        nanosleep(&ts, NULL);
    }
}
