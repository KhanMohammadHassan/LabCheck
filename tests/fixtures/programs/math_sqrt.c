#include <math.h>
#include <stdio.h>

int main(void)
{
    double x = 0.0;
    if (scanf("%lf", &x) != 1) {
        x = 2.25;
    }
    printf("%.2f %.0f\n", sqrt(x), ceil(x));
    return 0;
}
