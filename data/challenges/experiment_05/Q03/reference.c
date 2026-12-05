#include <stdio.h>

int power(int y, int n);

int main(void)
{
    int y = 0;
    int n = 0;
    int x = 0;

    if (scanf("%d %d", &y, &n) != 2 || y < -8 || y > 8 || n < 0 || n > 10) {
        return 1;
    }

    x = power(y, n);
    printf("x = %d\n", x);

    return 0;
}

int power(int y, int n)
{
    if (n == 0) {
        return 1;
    }
    return y * power(y, n - 1);
}
