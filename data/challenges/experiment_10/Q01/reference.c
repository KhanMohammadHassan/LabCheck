#include <stdio.h>

struct Student {
    char name[50];
    int roll_no;
    double cet_marks;
    double fees;
};

int main(void)
{
    struct Student students[20];
    struct Student temp;
    int n = 0;
    int i;
    int j;

    if (scanf("%d", &n) != 1 || n < 1 || n > 20) {
        return 1;
    }

    for (i = 0; i < n; i++) {
        if (scanf("%49s %d %lf %lf",
                  students[i].name,
                  &students[i].roll_no,
                  &students[i].cet_marks,
                  &students[i].fees) != 4) {
            return 1;
        }
    }

    for (i = 0; i < n - 1; i++) {
        for (j = i + 1; j < n; j++) {
            if (students[i].cet_marks < students[j].cet_marks) {
                temp = students[i];
                students[i] = students[j];
                students[j] = temp;
            }
        }
    }

    printf("Name Roll No CET Marks Fees\n");
    for (i = 0; i < n; i++) {
        printf("%s %d %.2f %.2f\n",
               students[i].name,
               students[i].roll_no,
               students[i].cet_marks,
               students[i].fees);
    }

    return 0;
}
