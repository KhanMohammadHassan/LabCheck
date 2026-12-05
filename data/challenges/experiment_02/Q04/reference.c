#include <stdio.h>

int main(void)
{
    int row;
    int col;

    for (row = 1; row <= 7; row++) {
        for (col = 1; col <= row; col++) {
            putchar('*');
        }
        putchar('\n');
    }

    for (row = 6; row >= 1; row--) {
        for (col = 1; col <= row; col++) {
            putchar('*');
        }
        putchar('\n');
    }

    return 0;
}
