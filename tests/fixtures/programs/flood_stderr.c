#include <stdio.h>

int main(void)
{
    char chunk[1024];
    for (size_t i = 0; i < sizeof(chunk); i++) {
        chunk[i] = 'E';
    }
    for (int i = 0; i < 80; i++) {
        if (fwrite(chunk, 1, sizeof(chunk), stderr) != sizeof(chunk)) {
            return 1;
        }
    }
    fflush(stderr);
    return 0;
}
