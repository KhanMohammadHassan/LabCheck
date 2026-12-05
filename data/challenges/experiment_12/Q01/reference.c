#include <stdio.h>
#include <string.h>

static void strip_newline(char *s)
{
    size_t len = strlen(s);

    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r')) {
        s[--len] = '\0';
    }
}

static void encrypt(char *message, int key)
{
    int i;

    for (i = 0; message[i] != '\0'; i++) {
        message[i] = (char)(message[i] + key);
    }
}

static void decrypt(char *message, int key)
{
    int i;

    for (i = 0; message[i] != '\0'; i++) {
        message[i] = (char)(message[i] - key);
    }
}

int main(void)
{
    char message[256];
    int key = 0;
    FILE *f1;
    FILE *f2;

    if (fgets(message, (int)sizeof(message), stdin) == NULL) {
        return 1;
    }
    strip_newline(message);

    if (scanf("%d", &key) != 1 || key < 1 || key > 5) {
        return 1;
    }

    encrypt(message, key);
    f1 = fopen("encrypted.txt", "w");
    if (f1 == NULL) {
        return 1;
    }
    if (fputs(message, f1) == EOF) {
        fclose(f1);
        return 1;
    }
    fclose(f1);

    printf("Encrypted data: %s\n", message);

    f2 = fopen("encrypted.txt", "r");
    if (f2 == NULL) {
        return 1;
    }
    if (fgets(message, (int)sizeof(message), f2) == NULL) {
        fclose(f2);
        return 1;
    }
    fclose(f2);

    decrypt(message, key);
    printf("Decrypted message: %s\n", message);

    return 0;
}
