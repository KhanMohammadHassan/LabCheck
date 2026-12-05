#include <stdio.h>

int main(void)
{
    double height_ft = 0.0;
    double weight_kg = 0.0;
    int postgraduate_flag = 0;
    int eligible_job_flag = 0;

    if (scanf("%lf %lf %d %d", &height_ft, &weight_kg,
              &postgraduate_flag, &eligible_job_flag) != 4) {
        return 1;
    }

    if (height_ft >= 5.8 && height_ft <= 6.0 &&
        weight_kg >= 65.0 && weight_kg <= 75.0 &&
        postgraduate_flag == 1 && eligible_job_flag == 1) {
        printf("Eligible\n");
    } else {
        printf("Not Eligible\n");
    }

    return 0;
}
