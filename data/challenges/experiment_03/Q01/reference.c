#include <stdio.h>

int main(void)
{
    int n = 0;
    int val = 0;
    int min_val = 0;
    int max_val = 0;
    int i;

    if (scanf("%d", &n) != 1 || n < 1) {
        return 1;
    }

    if (scanf("%d", &val) != 1) {
        return 1;
    }
    min_val = val;
    max_val = val;

    for (i = 2; i <= n; i++) {
        if (scanf("%d", &val) != 1) {
            return 1;
        }
        if (val < min_val) {
            min_val = val;
        }
        if (val > max_val) {
            max_val = val;
        }
    }

    printf("Range: %d\n", max_val - min_val);
    return 0;
}
