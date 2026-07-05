/*******************************************************************************************
*
*   raylib [others] - isolated micro-benchmark: many individual draw calls
*
*   Isolates ONE thing: per-draw-call CPU submission cost. It draws RAYLIB_STRESS_LOAD separate
*   cubes, each as its own DrawModel (one draw call each), with the default unlit shader, DIRECT
*   to the screen (no MSAA, no render texture, trivial fragment cost). So the frame time is
*   dominated by how cheaply the backend can issue N draws - exactly the regime where the Vulkan
*   backend (rlvk) currently loses to OpenGL (rlgl). Baseline for the GL-vs-Vulkan draw-submission
*   comparison; later isolated tests (instancing, pre-recorded/multithreaded command buffers) are
*   measured against this.
*
*   Default count is deliberately high so the CPU submission path, not the GPU, is the bottleneck.
*
********************************************************************************************/

#include "raylib.h"
#include <stdlib.h>     // getenv, atoi
#include <math.h>       // cosf, sinf

int main(void)
{
    const int screenW = 1280;
    const int screenH = 720;

    // No MSAA: keep the pipeline minimal so per-draw CPU cost dominates.
    InitWindow(screenW, screenH, "raylib - bench: many draw calls");

    int count = 8000;
    const char *env = getenv("RAYLIB_STRESS_LOAD");
    if (env != NULL) count = atoi(env);
    if (count < 1) count = 1;

    Camera3D cam = { 0 };
    cam.position = (Vector3){ 0.0f, 20.0f, 45.0f };
    cam.target   = (Vector3){ 0.0f, 0.0f, 0.0f };
    cam.up       = (Vector3){ 0.0f, 1.0f, 0.0f };
    cam.fovy     = 60.0f;
    cam.projection = CAMERA_PERSPECTIVE;

    Model cube = LoadModelFromMesh(GenMeshCube(1.0f, 1.0f, 1.0f));   // one small mesh, drawn many times

    SetTargetFPS(0);    // uncapped (PERFORMANCE_CAPTURE also uncaps)

    // Precompute a stable lattice so per-cube CPU work is negligible vs the draw-call cost
    int side = (int)ceilf(cbrtf((float)count));

    while (!WindowShouldClose())
    {
        float t = (float)GetTime();
        cam.position.x = cosf(t*0.2f)*55.0f;
        cam.position.z = sinf(t*0.2f)*55.0f;

        BeginDrawing();
            ClearBackground((Color){ 12, 14, 20, 255 });
            BeginMode3D(cam);
                for (int i = 0; i < count; i++)
                {
                    int x = i % side;
                    int y = (i / side) % side;
                    int z = i / (side*side);
                    Vector3 p = { (x - side*0.5f)*1.6f, (y - side*0.5f)*1.6f, (z - side*0.5f)*1.6f };
                    Color c = { (unsigned char)(x*255/side), (unsigned char)(y*255/side), (unsigned char)(z*255/side), 255 };
                    DrawModel(cube, p, 0.5f, c);        // ONE draw call per cube
                }
            EndMode3D();

            DrawRectangle(0, 0, 300, 68, Fade(BLACK, 0.6f));
            DrawText("bench: many draw calls", 12, 10, 18, RAYWHITE);
            DrawText(TextFormat("draws/frame: %d", count), 12, 32, 16, GREEN);
            DrawFPS(12, 50);
        EndDrawing();
    }

    UnloadModel(cube);
    CloseWindow();
    return 0;
}
