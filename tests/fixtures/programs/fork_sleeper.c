#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

int main(void)
{
    char pid_path[512];
    char done_path[528];
    pid_t child;

    if (fgets(pid_path, sizeof(pid_path), stdin) == NULL) {
        return 1;
    }
    size_t len = strlen(pid_path);
    while (len > 0 && (pid_path[len - 1] == '\n' || pid_path[len - 1] == '\r')) {
        pid_path[--len] = '\0';
    }
    if (len == 0) {
        return 1;
    }
    snprintf(done_path, sizeof(done_path), "%s.done", pid_path);

    child = fork();
    if (child < 0) {
        return 2;
    }
    if (child == 0) {
        FILE *fp = fopen(pid_path, "w");
        if (fp != NULL) {
            fprintf(fp, "%ld\n", (long)getpid());
            fclose(fp);
        }
        {
            struct timespec ts;
            ts.tv_sec = 5;
            ts.tv_nsec = 0;
            nanosleep(&ts, NULL);
        }
        fp = fopen(done_path, "w");
        if (fp != NULL) {
            fprintf(fp, "survived\n");
            fclose(fp);
        }
        return 0;
    }

    for (;;) {
        struct timespec ts;
        ts.tv_sec = 1;
        ts.tv_nsec = 0;
        nanosleep(&ts, NULL);
    }
}
