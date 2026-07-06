/*******************************************************************************************
*
*   raylib [others] - isolated micro-benchmark: instanced rendering (a "different approach")
*
*   Draws the SAME RAYLIB_STRESS_LOAD cubes as bench_drawcalls, but as a SINGLE instanced draw
*   call (DrawMeshInstanced) instead of one DrawModel per cube. This moves the bottleneck off the
*   CPU draw-submission path (where OpenGL's mature driver wins) and onto the GPU (where the Vulkan
*   backend already ties/wins). It is the head-to-head demonstration that the immediate-mode
*   one-draw-per-object model - not Vulkan itself - is what caps rlvk in bench_drawcalls.
*
********************************************************************************************/

#include "raylib.h"
#include "raymath.h"
#include <stdlib.h>     // getenv, atoi, malloc
#include <math.h>

static const char *instVS =
"#version 330\n"
"in vec3 vertexPosition; in vec4 vertexColor; in mat4 instanceTransform;\n"
"uniform mat4 mvp;\n"
"out vec4 fragColor;\n"
"void main(){ fragColor = vertexColor; gl_Position = mvp*instanceTransform*vec4(vertexPosition, 1.0); }\n";

static const char *instFS =
"#version 330\n"
"in vec4 fragColor; out vec4 finalColor;\n"
"void main(){ finalColor = fragColor; }\n";

int main(void)
{
    const int screenW = 1280, screenH = 720;
    InitWindow(screenW, screenH, "raylib - bench: instanced (1 draw call)");

    int count = 8000;
    const char *env = getenv("RAYLIB_STRESS_LOAD");
    if (env != NULL) count = atoi(env);
    if (count < 1) count = 1;

    Camera3D cam = { 0 };
    cam.position = (Vector3){ 0, 20, 45 }; cam.target = (Vector3){ 0, 0, 0 };
    cam.up = (Vector3){ 0, 1, 0 }; cam.fovy = 60.0f; cam.projection = CAMERA_PERSPECTIVE;

    Mesh cube = GenMeshCube(1.0f, 1.0f, 1.0f);
    Material mat = LoadMaterialDefault();
    mat.shader = LoadShaderFromMemory(instVS, instFS);
    mat.shader.locs[SHADER_LOC_MATRIX_MVP]   = GetShaderLocation(mat.shader, "mvp");
    mat.shader.locs[SHADER_LOC_VERTEX_COLOR] = GetShaderLocationAttrib(mat.shader, "vertexColor");
    // DrawMeshInstanced feeds per-instance matrices into the "instanceTransform" mat4 attribute
    mat.shader.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocationAttrib(mat.shader, "instanceTransform");

    int side = (int)ceilf(cbrtf((float)count));
    Matrix *transforms = (Matrix *)malloc(count*sizeof(Matrix));
    for (int i = 0; i < count; i++)
    {
        int x = i % side, y = (i/side) % side, z = i/(side*side);
        transforms[i] = MatrixMultiply(MatrixScale(0.5f, 0.5f, 0.5f),
            MatrixTranslate((x - side*0.5f)*1.6f, (y - side*0.5f)*1.6f, (z - side*0.5f)*1.6f));
    }

    SetTargetFPS(0);

    while (!WindowShouldClose())
    {
        float t = (float)GetTime();
        cam.position.x = cosf(t*0.2f)*55.0f;
        cam.position.z = sinf(t*0.2f)*55.0f;

        BeginDrawing();
            ClearBackground((Color){ 12, 14, 20, 255 });
            BeginMode3D(cam);
                // probe A: instanced draw removed - measures the frame shell (3D mode, text, present)
            EndMode3D();
            DrawRectangle(0, 0, 300, 68, Fade(BLACK, 0.6f));
            DrawText("bench: instanced (1 draw call)", 12, 10, 18, RAYWHITE);
            DrawText(TextFormat("cubes: %d", count), 12, 32, 16, GREEN);
            DrawFPS(12, 50);
        EndDrawing();
    }

    free(transforms);
    UnloadMaterial(mat);
    UnloadMesh(cube);
    CloseWindow();
    return 0;
}
