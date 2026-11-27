#include <stdio.h>
#include <stdlib.h>

static void swap(int* a, int* b) {
    int t = *a;
    *a = *b;
    *b = t;
}

static int partition(int arr[], int low, int high) {
    int pivot = arr[high];
    int i = low - 1;
    for (int j = low; j < high; j++) {
        if (arr[j] <= pivot) {
            i++;
            swap(&arr[i], &arr[j]);
        }
    }
    swap(&arr[i + 1], &arr[high]);
    return i + 1;
}

static void quicksort(int arr[], int low, int high) {
    if (low < high) {
        int pi = partition(arr, low, high);
        quicksort(arr, low, pi - 1);
        quicksort(arr, pi + 1, high);
    }
}

int main(void) {
    const int N = 10000;
    int* arr = (int*)malloc(sizeof(int) * N);
    if (!arr) return 1;

    srand(42);
    for (int i = 0; i < N; i++) {
        arr[i] = rand();
    }
    quicksort(arr, 0, N - 1);
    printf("Sorted %d elements. First=%d Last=%d\n", N, arr[0], arr[N - 1]);
    free(arr);
    return 0;
}