#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

int main(void)
{
    int mode = 0;
    if (scanf("%d", &mode) != 1) {
        mode = 0;
    }

    if (mode == 0) {
        FILE *fp = fopen("out.txt", "w");
        if (fp == NULL) {
            return 1;
        }
        fprintf(fp, "artifact-ok\n");
        fclose(fp);

        if (mkdir("nested", 0700) != 0 || mkdir("nested/dir", 0700) != 0) {
            return 2;
        }
        fp = fopen("nested/dir/result.txt", "w");
        if (fp == NULL) {
            return 3;
        }
        fprintf(fp, "nested-ok\n");
        fclose(fp);

        if (symlink("out.txt", "link.txt") != 0) {
            return 4;
        }
        if (symlink("nested", "symdir") != 0) {
            return 5;
        }
        if (mkdir("adir", 0700) != 0) {
            return 6;
        }
        printf("created\n");
    } else if (mode == 1) {
        /* Mode 1: write oversized artifact (1000 bytes when limit is 512). */
        FILE *fp = fopen("big.bin", "wb");
        char buf[1000];
        if (fp == NULL) {
            return 1;
        }
        for (size_t i = 0; i < sizeof(buf); i++) {
            buf[i] = 'Z';
        }
        fwrite(buf, 1, sizeof(buf), fp);
        fclose(fp);
    } else if (mode == 2) {
        /* Mode 2: sentinel isolation test (create sentinel.txt in work/). */
        FILE *fp = fopen("sentinel.txt", "w");
        if (fp == NULL) {
            return 1;
        }
        fprintf(fp, "present\n");
        fclose(fp);
        printf("wrote-sentinel\n");
    } else if (mode == 3) {
        /* Mode 3: check sentinel.txt does not exist in fresh work/. */
        if (access("sentinel.txt", F_OK) == 0) {
            printf("leaked\n");
            return 9;
        }
        printf("clean\n");
    }
    return 0;
}
