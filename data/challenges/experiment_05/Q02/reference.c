#include <stdio.h>

int main(void)
{
    int n = 0;
    int first = 0;
    int second = 1;
    int next = 0;
    int i;

    if (scanf("%d", &n) != 1 || n < 1 || n > 20) {
        return 1;
    }

    printf("Fibonacci Series:");
    for (i = 0; i < n; i++) {
        if (i <= 1) {
            next = i;
        } else {
            next = first + second;
            first = second;
            second = next;
        }
        printf(" %d", next);
    }
    printf("\n");

    return 0;
}
