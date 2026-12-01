int main() {
    int x = 4;
    {
        int x = 8;
        x = x + 1;
        printf("interno=%d\n", x);
    }
    printf("externo=%d\n", x);
    return 0;
}
