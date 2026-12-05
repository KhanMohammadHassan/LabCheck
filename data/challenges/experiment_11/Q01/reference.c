#include <stdio.h>

static void result(int a, int b, int *sum, int *diff, int *product)
{
    *sum = a + b;
    *diff = a - b;
    *product = a * b;
}

int main(void)
{
    int x = 0;
    int y = 0;
    int s = 0;
    int d = 0;
    int p = 0;

    if (scanf("%d %d", &x, &y) != 2) {
        return 1;
    }

    result(x, y, &s, &d, &p);

    printf("Sum = %d\n", s);
    printf("Difference = %d\n", d);
    printf("Product = %d\n", p);

    return 0;
}
