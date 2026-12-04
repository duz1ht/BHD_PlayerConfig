#include "../src/high_frequency_menu_cursor_math.h"
#include <climits>
int main() {
    using namespace high_frequency_menu_cursor;
    // Explicit return values keep these checks active in Release builds.
    if (MoveAxis(50, 12, 100) != 62) return 1;
    if (MoveAxis(0, -50, 100) != 0) return 2;
    if (MoveAxis(90, 50, 100) != 99) return 3;
    if (MoveAxis(99, -1, 100) != 98) return 4;
    if (MoveAxis(50, INT_MAX, 100) != 99) return 5;
    if (MoveAxis(50, INT_MIN, 100) != 0) return 6;
    if (MoveAxis(5, 5, 0) != 0) return 7;
    if (ProjectAxis(100, 5, 0.5f) != 47) return 8;
    if (ProjectAxis(1, 4, 0.5f) != -1) return 9;
    return 0;
}
