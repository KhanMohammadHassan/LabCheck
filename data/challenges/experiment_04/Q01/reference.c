#include <stdio.h>

static int abs_int(int x)
{
    return (x < 0) ? -x : x;
}

static int find_gcd(int a, int b)
{
    int temp;

    a = abs_int(a);
    b = abs_int(b);

    while (b != 0) {
        temp = b;
        b = a % b;
        a = temp;
    }

    return (a == 0) ? 1 : a;
}

static void simplify_fraction(int *num, int *den)
{
    int gcd;

    if (*num == 0) {
        *den = 1;
        return;
    }
    if (*den < 0) {
        *num = -(*num);
        *den = -(*den);
    }

    gcd = find_gcd(*num, *den);
    *num /= gcd;
    *den /= gcd;
}

int main(void)
{
    int num1 = 0, den1 = 0, num2 = 0, den2 = 0;
    int result_num = 0, result_den = 1;

    if (scanf("%d %d %d %d", &num1, &den1, &num2, &den2) != 4) {
        return 1;
    }

    if (den1 == 0 || den2 == 0) {
        printf("Denominator cannot be zero.\n");
        return 0;
    }

    simplify_fraction(&num1, &den1);
    simplify_fraction(&num2, &den2);

    printf("Simplified first fraction: %d/%d\n", num1, den1);
    printf("Simplified second fraction: %d/%d\n", num2, den2);

    result_num = num1 * den2 + num2 * den1;
    result_den = den1 * den2;
    simplify_fraction(&result_num, &result_den);

    printf("Sum of fractions (simplified): %d/%d\n", result_num, result_den);
    return 0;
}
