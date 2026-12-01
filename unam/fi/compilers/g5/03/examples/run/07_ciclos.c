int main() {
    int suma = 0;
    for (int i = 1; i <= 10; i += 1) {
        if (i % 2 == 0) continue;
        suma += i;
    }
    printf("impares=%d\n", suma);

    int n = 0;
    do {
        n += 1;
    } while (n < 3);
    printf("do=%d\n", n);

    int primero;
    for (int k = 2; ; k += 1) {
        if (k * k > 50) {
            primero = k;
            break;
        }
    }
    printf("primero=%d\n", primero);

    int pares = 0;
    for (int i = 0; i < 4; i += 1) {
        for (int j = 0; j < 4; j += 1) {
            if (j > i) break;
            pares += 1;
        }
    }
    printf("pares=%d\n", pares);
    return 0;
}
