#include <stdio.h>
#include <string.h>

static void strip_newline(char *s)
{
    size_t len = strlen(s);

    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r')) {
        s[--len] = '\0';
    }
}

static void to_uppercase(char *s)
{
    size_t i;

    for (i = 0; s[i] != '\0'; i++) {
        if (s[i] >= 'a' && s[i] <= 'z') {
            s[i] = (char)(s[i] - ('a' - 'A'));
        }
    }
}

int main(void)
{
    char name[128];
    char address[128];
    char city[128];

    if (fgets(name, (int)sizeof(name), stdin) == NULL ||
        fgets(address, (int)sizeof(address), stdin) == NULL ||
        fgets(city, (int)sizeof(city), stdin) == NULL) {
        return 1;
    }

    strip_newline(name);
    strip_newline(address);
    strip_newline(city);

    to_uppercase(name);
    to_uppercase(address);
    to_uppercase(city);

    printf("REGISTRATION DETAILS (IN UPPERCASE)\n");
    printf("Name: %s\n", name);
    printf("Address: %s\n", address);
    printf("City: %s\n", city);

    return 0;
}
