#include <stdio.h>

int main(void)
{
    int y;
    double x;

    printf("i y x\n");
    for (y = 1; y <= 6; y++) {
        for (x = 5.5; x <= 12.5; x += 0.5) {
            double i = 2.0 + (y + 0.5 * x);
            printf("%.2f %d %.1f\n", i, y, x);
        }
    }

    return 0;
}
