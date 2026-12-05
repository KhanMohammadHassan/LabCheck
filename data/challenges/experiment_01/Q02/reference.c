#include <math.h>
#include <stdio.h>

int main(void)
{
    const double pi = 3.14;
    const double ground_radius = 14.0;
    const double track_width = 2.0;
    const double tile_side = 1.0;
    const int cost_per_tile = 15;

    double outer_radius = ground_radius + track_width;
    double track_area =
        pi * (outer_radius * outer_radius - ground_radius * ground_radius);
    double tile_area = tile_side * tile_side;
    int tiles_required = (int)ceil(track_area / tile_area);
    int total_cost = tiles_required * cost_per_tile;

    printf("Track Area: %.2f m^2\n", track_area);
    printf("Tiles Required: %d\n", tiles_required);
    printf("Total Cost: Rs. %d\n", total_cost);

    return 0;
}
