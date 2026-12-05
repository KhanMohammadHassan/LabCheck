#include <stdio.h>

int main(void)
{
    int ch;
    fprintf(stderr, "diag-err\n");
    while ((ch = getchar()) != EOF) {
        putchar(ch);
    }
    return 0;
}
