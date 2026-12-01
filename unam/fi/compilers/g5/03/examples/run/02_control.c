int main() {
    int i = 0;
    int total = 0;
    while (i < 4) {
        if (i < 2) {
            total = total + 1;
        } else {
            total = total + 10;
        }
        i = i + 1;
    }
    printf("total=%d\n", total);
    return 0;
}
