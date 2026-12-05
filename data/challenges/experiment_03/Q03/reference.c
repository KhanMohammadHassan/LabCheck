#include <stdio.h>

int main(void)
{
    int class_code = 0;
    int failed_subjects = 0;
    int grace_marks = 0;

    if (scanf("%d %d", &class_code, &failed_subjects) != 2 ||
        failed_subjects < 0) {
        return 1;
    }

    switch (class_code) {
        case 1:
            if (failed_subjects > 3) {
                grace_marks = 0;
            } else {
                grace_marks = 5 * failed_subjects;
            }
            break;
        case 2:
            if (failed_subjects > 2) {
                grace_marks = 0;
            } else {
                grace_marks = 4 * failed_subjects;
            }
            break;
        case 3:
            if (failed_subjects == 1) {
                grace_marks = 5;
            } else {
                grace_marks = 0;
            }
            break;
        default:
            return 1;
    }

    printf("Grace Marks: %d\n", grace_marks);
    return 0;
}
