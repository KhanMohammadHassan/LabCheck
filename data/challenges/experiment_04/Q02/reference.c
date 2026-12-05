#include <stdio.h>

int ChkPrime(int n);

int main(void)
{
    int num = 0;

    if (scanf("%d", &num) != 1) {
        return 1;
    }

    if (ChkPrime(num)) {
        printf("%d is a prime number.\n", num);
    } else {
        printf("%d is not a prime number.\n", num);
    }

    return 0;
}

int ChkPrime(int n)
{
    int i;

    if (n <= 1) {
        return 0;
    }

    for (i = 2; i <= n / 2; i++) {
        if (n % i == 0) {
            return 0;
        }
    }

    return 1;
}
