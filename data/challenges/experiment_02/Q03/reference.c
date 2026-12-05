#include <stdio.h>

int main(void)
{
    int matchsticks = 21;
    int player_pick = 0;

    while (matchsticks > 0) {
        int comp_pick;

        if (scanf("%d", &player_pick) != 1) {
            return 1;
        }

        matchsticks -= player_pick;
        printf("Player picks: %d\n", player_pick);
        printf("Remaining: %d\n", matchsticks);

        if (matchsticks == 0) {
            printf("Result: Computer wins\n");
            break;
        }

        comp_pick = 5 - player_pick;
        matchsticks -= comp_pick;
        printf("Computer picks: %d\n", comp_pick);
        printf("Remaining: %d\n", matchsticks);
    }

    return 0;
}
