/*******************************************************************************************
*
*   bench_idle - minimal per-frame overhead benchmark
*
*   Draws almost nothing: measures the fixed cost of a frame (begin/clear/end/present) and
*   the memory floor of the backend. Run with PERFORMANCE_CAPTURE to record statistics.
*
********************************************************************************************/

#include "raylib.h"

int main(void)
{
    InitWindow(1280, 720, "raylib - bench: idle frame");
    SetTargetFPS(0);    // uncapped

    while (!WindowShouldClose())
    {
        BeginDrawing();
            ClearBackground((Color){ 12, 14, 20, 255 });
            DrawText("bench: idle frame overhead", 12, 10, 18, RAYWHITE);
        EndDrawing();
    }

    CloseWindow();
    return 0;
}
