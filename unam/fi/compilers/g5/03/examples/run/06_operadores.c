int avisa(int valor) {
    printf("avisa(%d) ", valor);
    return valor;
}

int main() {
    int a = 17;
    int b = 5;
    printf("%d %d %d\n", a % b, -a % b, a % -b);
    printf("%d %d %d\n", !a, !0, !!b);

    int x = 10;
    x += 5;
    x -= 3;
    x *= 4;
    x /= 6;
    x %= 5;
    printf("x=%d\n", x);

    printf("| %d\n", avisa(0) && avisa(1));
    printf("| %d\n", avisa(2) || avisa(3));
    printf("| %d\n", avisa(4) && avisa(5) || avisa(6));
    printf("%c%c%c\n", 79, 75, 33);
    return 0;
}
