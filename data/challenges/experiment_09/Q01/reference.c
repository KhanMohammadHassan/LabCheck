#include <stdio.h>
#include <string.h>

static void strip_newline(char *s)
{
    size_t len = strlen(s);

    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r')) {
        s[--len] = '\0';
    }
}

int main(void)
{
    char sentence[256];
    int length = 0;
    int spaces = 0;
    int digits = 0;
    int vowels = 0;
    int consonants = 0;
    int i;

    if (fgets(sentence, (int)sizeof(sentence), stdin) == NULL) {
        return 1;
    }

    strip_newline(sentence);
    length = (int)strlen(sentence);

    for (i = 0; sentence[i] != '\0'; i++) {
        char ch = sentence[i];

        if (ch == ' ') {
            spaces++;
        } else if (ch >= '0' && ch <= '9') {
            digits++;
        } else if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z')) {
            if (ch >= 'A' && ch <= 'Z') {
                ch = (char)(ch + ('a' - 'A'));
            }
            if (ch == 'a' || ch == 'e' || ch == 'i' || ch == 'o' || ch == 'u') {
                vowels++;
            } else {
                consonants++;
            }
        }
    }

    printf("Sentence length: %d\n", length);
    printf("Blank spaces: %d\n", spaces);
    printf("Digits: %d\n", digits);
    printf("Vowels: %d\n", vowels);
    printf("Consonants: %d\n", consonants);

    return 0;
}
