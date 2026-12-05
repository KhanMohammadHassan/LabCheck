#include <stdio.h>

int sum_digits_iterative(int num);
int sum_digits_recursive(int num);

int main(void)
{
    int num = 0;

    if (scanf("%d", &num) != 1 || num < 10000 || num > 99999) {
        return 1;
    }

    printf("Iterative: %d\n", sum_digits_iterative(num));
    printf("Recursive: %d\n", sum_digits_recursive(num));

    return 0;
}

int sum_digits_iterative(int num)
{
    int sum = 0;
    int digit;

    while (num > 0) {
        digit = num % 10;
        sum += digit;
        num /= 10;
    }

    return sum;
}

int sum_digits_recursive(int num)
{
    if (num == 0) {
        return 0;
    }
    return (num % 10) + sum_digits_recursive(num / 10);
}
