#include <stdio.h>
#include <stdlib.h>

#define N 100

int main(void) {
    static double A[N][N], B[N][N], C[N][N];
    for (int i = 0; i < N; i++) {
        for (int j = 0; j < N; j++) {
            A[i][j] = (double)(i + j);
            B[i][j] = (double)(i - j);
            C[i][j] = 0.0;
        }
    }

    for (int i = 0; i < N; i++) {
        for (int k = 0; k < N; k++) {
            double r = A[i][k];
            for (int j = 0; j < N; j++) {
                C[i][j] += r * B[k][j];
            }
        }
    }

    printf("Matmul %dx%d complete. C[0][0]=%.2f\n", N, N, C[0][0]);
    return 0;
}