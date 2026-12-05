#include <stdio.h>

static void print_matrix(const char *label, int mat[3][3])
{
    int i;
    int j;

    printf("%s:\n", label);
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            printf("%s%d", (j == 0) ? "" : " ", mat[i][j]);
        }
        printf("\n");
    }
}

int main(void)
{
    int m1[3][3];
    int m2[3][3];
    int sum[3][3];
    int diff[3][3];
    int prod[3][3];
    int trans[3][3];
    int i;
    int j;
    int k;

    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            if (scanf("%d", &m1[i][j]) != 1) {
                return 1;
            }
        }
    }
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            if (scanf("%d", &m2[i][j]) != 1) {
                return 1;
            }
        }
    }

    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            sum[i][j] = m1[i][j] + m2[i][j];
            diff[i][j] = m1[i][j] - m2[i][j];
            prod[i][j] = 0;
            for (k = 0; k < 3; k++) {
                prod[i][j] += m1[i][k] * m2[k][j];
            }
        }
    }

    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            trans[j][i] = prod[i][j];
        }
    }

    print_matrix("Sum", sum);
    print_matrix("Difference", diff);
    print_matrix("Product", prod);
    print_matrix("Transpose of Product", trans);

    return 0;
}
