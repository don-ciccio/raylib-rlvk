/*******************************************************************************************
*
*   raylib [others] test - memory soak (resource churn leak detector)
*
*   Rapidly creates, uses, and destroys resources of every type for a fixed duration while
*   sampling process CPU RAM (private bytes) and process VRAM (DXGI local-segment usage).
*   A baseline is snapshotted after a warmup phase (pools, caches, and pipelines reach
*   steady state); the test FAILS if memory does not return to that plateau at the end.
*
*   Churned per wave: textures (two formats + update + mipmaps), render textures (color +
*   depth attachment), meshes (static device-local vertex buffers + staged update),
*   instanced draws (per-call transform buffer), and shaders (unique source per wave, so
*   shader slots AND their cached pipelines recycle).
*
*   Runs on any backend (rlgl, rlvk, rlsw) - the measurement is backend-agnostic.
*
*   Exit code: 0 = PASS, 1 = FAIL. Console output is a settle-sampled table.
*
*   Example licensed under an unmodified zlib/libpng license.
*
*   Copyright (c) 2026 rygo6 and claude
*
********************************************************************************************/

#include "raylib.h"
#include "raymath.h"          // MatrixTranslate, MatrixIdentity

#include <stdio.h>              // printf
#include <stdlib.h>             // malloc, free
#include <string.h>             // memset

// Metrics live in memory_soak_metrics.c: windows.h and raylib.h cannot share a TU
// (Rectangle/CloseWindow/ShowCursor collide)
long long SoakCpuBytes(void);
long long SoakVramBytes(void);

#define SOAK_WARMUP_SECONDS     6.0     // churn before the baseline: pools/caches plateau
#define SOAK_RUN_SECONDS        60.0    // measured churn duration
#define SOAK_SETTLE_FRAMES      12      // idle frames before each sample (drain deferred destruction)
#define SOAK_SAMPLE_PERIOD      5.0     // seconds between samples
#define SOAK_CPU_TOLERANCE      (16*1024*1024)   // allocator + driver noise allowance
#define SOAK_VRAM_TOLERANCE     (32*1024*1024)   // driver suballocator pool granularity

// One churn wave: create resources of every type, exercise each in a real frame, destroy all
static void SoakWave(int wave)
{
    // Textures: two formats, one updated after creation (host-image-copy path), one mipmapped
    Image img = GenImageChecked(256, 256, 32, 32, (Color){ (unsigned char)wave, 80, 160, 255 }, RAYWHITE);
    Texture2D textures[8];
    for (int i = 0; i < 8; i++) textures[i] = LoadTextureFromImage(img);
    Color *pixels = LoadImageColors(img);
    UpdateTexture(textures[0], pixels);
    UnloadImageColors(pixels);
    Image mipImg = ImageCopy(img);
    ImageMipmaps(&mipImg);
    Texture2D mipTex = LoadTextureFromImage(mipImg);
    UnloadImage(mipImg);
    UnloadImage(img);

    // Render textures: color + depth attachment (framebuffer slot churn)
    RenderTexture2D targets[4];
    for (int i = 0; i < 4; i++) targets[i] = LoadRenderTexture(128, 128);

    // Meshes: static device-local vertex buffers; one gets a staged in-frame update
    Mesh sphere = GenMeshSphere(0.5f, 12, 12);
    Mesh cube = GenMeshCube(0.7f, 0.7f, 0.7f);
    Model model = LoadModelFromMesh(GenMeshTorus(0.3f, 0.8f, 12, 16));
    UpdateMeshBuffer(sphere, 0, sphere.vertices, sphere.vertexCount*3*(int)sizeof(float), 0);

    // Shader: UNIQUE source per wave so shader slots and their cached pipelines recycle
    char fsCode[512];
    snprintf(fsCode, sizeof(fsCode),
        "#version 330\n"
        "in vec2 fragTexCoord; in vec4 fragColor;\n"
        "uniform sampler2D texture0; uniform vec4 colDiffuse; uniform float waveTint;\n"
        "out vec4 finalColor;\n"
        "void main() { finalColor = texture(texture0, fragTexCoord)*colDiffuse*fragColor*vec4(1.0, waveTint, %d.0/(%d.0 + 1.0), 1.0); }\n",
        wave%3, wave%3);
    Shader shader = LoadShaderFromMemory(NULL, fsCode);
    float tint = 0.9f;
    SetShaderValue(shader, GetShaderLocation(shader, "waveTint"), &tint, SHADER_UNIFORM_FLOAT);

    // Exercise everything in real frames (offscreen scope, instanced draw, custom shader)
    Camera3D camera = { { 4.0f, 3.0f, 4.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, 45.0f, CAMERA_PERSPECTIVE };
    Matrix transforms[32];
    for (int i = 0; i < 32; i++) transforms[i] = MatrixTranslate((float)(i%8) - 4.0f, 0.0f, (float)(i/8) - 2.0f);

    BeginTextureMode(targets[0]);
        ClearBackground(DARKBLUE);
        DrawTexture(textures[1], 0, 0, WHITE);
        DrawTexture(mipTex, 32, 32, WHITE);
    EndTextureMode();

    // One shared material for the whole run: LoadMaterialDefault() allocates a maps array
    // the caller owns, so per-wave loads without an unload leak CPU memory (~1KB/wave -
    // this test caught itself doing exactly that on its first run)
    static Material soakMaterial;
    static bool soakMaterialLoaded = false;
    if (!soakMaterialLoaded) { soakMaterial = LoadMaterialDefault(); soakMaterialLoaded = true; }

    BeginDrawing();
        ClearBackground(RAYWHITE);
        BeginMode3D(camera);
            DrawMesh(sphere, soakMaterial, MatrixIdentity());
            DrawModel(model, (Vector3){ 1.5f, 0.0f, 0.0f }, 1.0f, BEIGE);
            DrawMeshInstanced(cube, soakMaterial, transforms, 32);
        EndMode3D();
        BeginShaderMode(shader);
            DrawTextureRec(targets[0].texture, (Rectangle){ 0, 0, 128, -128 }, (Vector2){ 8, 8 }, WHITE);
        EndShaderMode();
        DrawText(TextFormat("soak wave %d", wave), 8, 150, 10, DARKGRAY);
    EndDrawing();

    // Destroy everything
    UnloadShader(shader);
    UnloadModel(model);
    UnloadMesh(sphere);
    UnloadMesh(cube);
    for (int i = 0; i < 4; i++) UnloadRenderTexture(targets[i]);
    for (int i = 0; i < 8; i++) UnloadTexture(textures[i]);
    UnloadTexture(mipTex);
}

// Idle frames so fence-gated deferred destruction fully drains, then sample
static void SoakSettleAndSample(long long *cpu, long long *vram)
{
    for (int i = 0; i < SOAK_SETTLE_FRAMES; i++)
    {
        BeginDrawing();
        ClearBackground(RAYWHITE);
        EndDrawing();
    }
    *cpu = SoakCpuBytes();
    *vram = SoakVramBytes();
}

int main(void)
{
    SetTraceLogLevel(LOG_WARNING);
    InitWindow(480, 270, "raylib [others] test - memory soak");

    // Warmup: reach the pool/cache/pipeline plateau before snapshotting the baseline
    int wave = 0;
    double warmupStart = GetTime();
    while (GetTime() - warmupStart < SOAK_WARMUP_SECONDS) SoakWave(wave++);

    long long baseCpu = 0, baseVram = 0;
    SoakSettleAndSample(&baseCpu, &baseVram);
    printf("SOAK baseline (after %d warmup waves): cpu=%.1fMB vram=%.1fMB\n",
        wave, baseCpu/1048576.0, baseVram/1048576.0);

    // Measured churn: sample at a fixed period, always relative to the baseline
    double runStart = GetTime(), lastSample = runStart;
    long long peakCpu = 0, peakVram = 0;
    while (GetTime() - runStart < SOAK_RUN_SECONDS)
    {
        SoakWave(wave++);
        if (GetTime() - lastSample >= SOAK_SAMPLE_PERIOD)
        {
            long long cpu = 0, vram = 0;
            SoakSettleAndSample(&cpu, &vram);
            long long dCpu = cpu - baseCpu, dVram = vram - baseVram;
            if (dCpu > peakCpu) peakCpu = dCpu;
            if (dVram > peakVram) peakVram = dVram;
            printf("SOAK t=%4.0fs waves=%4d cpu=%+.1fMB vram=%+.1fMB\n",
                GetTime() - runStart, wave, dCpu/1048576.0, dVram/1048576.0);
            lastSample = GetTime();
        }
    }

    // Final verdict: memory must return to the warmup plateau
    long long endCpu = 0, endVram = 0;
    SoakSettleAndSample(&endCpu, &endVram);
    long long dCpu = endCpu - baseCpu, dVram = endVram - baseVram;
    bool pass = (dCpu <= SOAK_CPU_TOLERANCE) && (dVram <= SOAK_VRAM_TOLERANCE);
    printf("SOAK %s: waves=%d final cpu=%+.1fMB vram=%+.1fMB (tolerance %+.0fMB/%+.0fMB, settle-peak %+.1fMB/%+.1fMB)\n",
        pass? "PASS" : "FAIL", wave, dCpu/1048576.0, dVram/1048576.0,
        SOAK_CPU_TOLERANCE/1048576.0, SOAK_VRAM_TOLERANCE/1048576.0,
        peakCpu/1048576.0, peakVram/1048576.0);

    CloseWindow();
    return pass? 0 : 1;
}
