int resta(int a, int b) {
    return a - b;
}

int main() {
    int a = resta(resta(9, 2), 4);
    int b = 2 * (a + 1);
    printf("100%%: %d %d %d\n", a, b, (0 - 7) / 3);
    printf("%d %d %d %d %d %d\n", a == 3, a != b, b > a, b >= 8, a < b, a <= 3);
    return 7;
}
