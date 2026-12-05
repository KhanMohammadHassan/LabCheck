#include <stdio.h>

void swap_by_value(int x, int y);
void swap_by_reference(int *x, int *y);

int main(void)
{
    int a = 0;
    int b = 0;

    if (scanf("%d %d", &a, &b) != 2) {
        return 1;
    }

    swap_by_value(a, b);
    printf("After call by value: a = %d, b = %d\n", a, b);

    swap_by_reference(&a, &b);
    printf("After call by reference: a = %d, b = %d\n", a, b);

    return 0;
}

void swap_by_value(int x, int y)
{
    int temp = x;
    x = y;
    y = temp;
    printf("Inside call by value: a = %d, b = %d\n", x, y);
}

void swap_by_reference(int *x, int *y)
{
    int temp = *x;
    *x = *y;
    *y = temp;
}
