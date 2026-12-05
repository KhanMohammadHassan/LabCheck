#include <stdio.h>

int main(void)
{
    int marks = 0;

    if (scanf("%d", &marks) != 1 || marks < 0 || marks > 100) {
        return 1;
    }

    switch (marks / 10) {
        case 10:
        case 9:
        case 8:
        case 7:
            printf("Distinction\n");
            break;
        case 6:
            printf("First Class\n");
            break;
        case 5:
            printf("Second Class\n");
            break;
        case 4:
            printf("Third Class\n");
            break;
        case 3:
        case 2:
        case 1:
        case 0:
            printf("Fail\n");
            break;
        default:
            return 1;
    }

    return 0;
}
