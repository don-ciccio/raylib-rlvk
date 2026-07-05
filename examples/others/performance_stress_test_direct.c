/*******************************************************************************************
*
*   raylib [others] example - performance stress test (direct-to-screen, fragment-bound)
*
*   The sympathetic counterpart to performance_stress_test. Where that scene is render-texture +
*   thousands of draw calls (which punishes a GL-emulating Vulkan backend via per-frame flush
*   serialization and per-draw overhead), THIS scene is the opposite regime on purpose:
*
*     - renders DIRECTLY to the screen (no RenderTexture / BeginTextureMode -> no forced flush)
*     - ONE heavy draw call: a single full-screen rectangle running an expensive raymarching
*       fragment shader (soft shadows + ambient occlusion) over every pixel
*     - the load knob scales the shader's per-pixel ITERATION COUNT, not the draw count
*
*   So it is purely GPU fragment-bound with negligible submission cost, which is exactly where
*   OpenGL and a Vulkan backend should converge. Comparing this against performance_stress_test
*   isolates how much of rlvk's cost is fragment work (this: ~tied with rlgl) versus flush
*   serialization + draw-call overhead (that: several times slower).
*
*   Load scales with RAYLIB_STRESS_LOAD (raymarch step budget); the default is tuned to ~60 FPS
*   on the reference machine (RTX 4090, rlgl). Nothing is loaded from disk.
*
*   NOTE: the raymarch runs on the GPU, so the software backend (rlsw) cannot execute it.
*
*   Licensed under zlib/libpng (same as raylib).
*
********************************************************************************************/

#include "raylib.h"

#include <stdlib.h>     // getenv, atoi

// Full-screen Mandelbulb raymarcher. Uses gl_FragCoord (not vertex texcoords) so a plain
// DrawRectangle covering the screen shades every pixel. The fractal distance estimator is
// expensive per map() eval and rays creep along the fractal boundary (many evals), so the
// per-pixel cost is high and scales strongly with uSteps - enough to bring a fast GPU to ~60 FPS.
static const char *raymarchFS =
"#version 330\n"
"out vec4 finalColor;\n"
"uniform vec2 uResolution; uniform float uTime; uniform int uSteps;\n"
"mat2 rot(float a){ float c=cos(a), s=sin(a); return mat2(c,-s,s,c); }\n"
// Mandelbulb distance estimator (8th order); expensive: pow/acos/atan/sin/cos per iteration
"float mandelbulb(vec3 pos){\n"
"  vec3 z = pos; float dr = 1.0; float r = 0.0; const float power = 8.0;\n"
"  for (int i = 0; i < 10; i++){\n"
"    r = length(z); if (r > 2.0) break;\n"
"    float theta = acos(z.z/r); float phi = atan(z.y, z.x);\n"
"    dr = pow(r, power - 1.0)*power*dr + 1.0;\n"
"    float zr = pow(r, power); theta *= power; phi *= power;\n"
"    z = zr*vec3(sin(theta)*cos(phi), sin(phi)*sin(theta), cos(theta)) + pos;\n"
"  }\n"
"  return 0.5*log(r)*r/dr;\n"
"}\n"
"float map(vec3 p){ p.xz = rot(uTime*0.15)*p.xz; p.xy = rot(uTime*0.1)*p.xy; return mandelbulb(p); }\n"
"vec3 calcNormal(vec3 p){\n"
"  vec2 e = vec2(0.0015, 0.0);\n"
"  return normalize(vec3(map(p+e.xyy)-map(p-e.xyy), map(p+e.yxy)-map(p-e.yxy), map(p+e.yyx)-map(p-e.yyx)));\n"
"}\n"
// Trace one jittered ray through the fractal; MS = fixed per-ray march budget.
"vec3 trace(vec2 fragXY){\n"
"  const int MS = 160;\n"
"  vec2 uv = (fragXY - 0.5*uResolution)/uResolution.y;\n"
"  float ct = uTime*0.2;\n"
"  vec3 ro = vec3(cos(ct)*2.6, 0.9*sin(uTime*0.17), sin(ct)*2.6);\n"
"  vec3 fw = normalize(-ro);\n"
"  vec3 rt = normalize(cross(fw, vec3(0.0,1.0,0.0)));\n"
"  vec3 up = cross(rt, fw);\n"
"  vec3 rd = normalize(uv.x*rt + uv.y*up + 1.8*fw);\n"
"  float t = 0.0; float d = 1.0; int i;\n"
"  for (i = 0; i < MS; i++){\n"
"    vec3 p = ro + rd*t; d = map(p);\n"
"    if (d < 0.0004 || t > 6.0) break;\n"
"    t += d*0.7;\n"                                                     // understep: more evals, sharper
"  }\n"
"  vec3 col = vec3(0.015, 0.02, 0.035);\n"
"  if (d < 0.002 && t < 6.0){\n"
"    vec3 p = ro + rd*t; vec3 n = calcNormal(p);\n"
"    vec3 l = normalize(vec3(cos(uTime*0.5)*2.0, 2.0, sin(uTime*0.5)*2.0) - p);\n"
"    float diff = max(dot(n, l), 0.0);\n"
"    float spec = pow(max(dot(reflect(-l, n), -rd), 0.0), 24.0);\n"
"    float glow = 1.0 - float(i)/float(MS);\n"                          // orbit-trap-ish glow
"    vec3 base = 0.5 + 0.5*cos(3.0*p + vec3(0.0, 2.0, 4.0) + uTime);\n"
"    col = base*(0.1 + diff*0.9) + spec*0.6 + base*glow*0.3;\n"
"    col = mix(col, vec3(0.015,0.02,0.035), 1.0 - exp(-0.4*t*t));\n"
"  }\n"
"  return col;\n"
"}\n"
// Supersample: uSteps jittered samples per pixel. Purely GPU fragment work, scales linearly.
"void main(){\n"
"  int n = uSteps; if (n < 1) n = 1;\n"
"  vec3 col = vec3(0.0);\n"
"  for (int s = 0; s < n; s++){\n"
"    float fs = float(s);\n"
"    vec2 jit = vec2(fract(sin(fs*12.9898)*43758.5453), fract(sin(fs*78.233)*43758.5453)) - 0.5;\n"
"    col += trace(gl_FragCoord.xy + jit);\n"
"  }\n"
"  col /= float(n);\n"
"  col = pow(col, vec3(0.4545));\n"
"  finalColor = vec4(col, 1.0);\n"
"}\n";

int main(void)
{
    const int screenW = 1280;
    const int screenH = 720;

    InitWindow(screenW, screenH, "raylib [others] example - performance stress test (direct)");

    // Load = supersamples per pixel (each a full Mandelbulb raymarch). Default tuned to ~60 FPS
    // on the reference machine (RTX 4090, rlgl); override with RAYLIB_STRESS_LOAD. Purely GPU
    // fragment work, scales linearly, so higher = heavier with negligible extra draw/submit cost.
    int steps = 23;
    const char *env = getenv("RAYLIB_STRESS_LOAD");
    if (env != NULL) steps = atoi(env);
    if (steps < 8) steps = 8;

    Shader raymarch = LoadShaderFromMemory(NULL, raymarchFS);
    int locRes   = GetShaderLocation(raymarch, "uResolution");
    int locTime  = GetShaderLocation(raymarch, "uTime");
    int locSteps = GetShaderLocation(raymarch, "uSteps");

    float resolution[2] = { (float)screenW, (float)screenH };
    SetShaderValue(raymarch, locRes, resolution, SHADER_UNIFORM_VEC2);

    SetTargetFPS(0);    // uncapped: expose the real ceiling (PERFORMANCE_CAPTURE also uncaps)

    while (!WindowShouldClose())
    {
        float t = (float)GetTime();
        SetShaderValue(raymarch, locTime, &t, SHADER_UNIFORM_FLOAT);
        SetShaderValue(raymarch, locSteps, &steps, SHADER_UNIFORM_INT);

        BeginDrawing();
            ClearBackground(BLACK);

            // ONE heavy draw call: full-screen rectangle shaded by the raymarcher.
            // gl_FragCoord drives the ray, so a plain rectangle fill is all that is needed.
            BeginShaderMode(raymarch);
                DrawRectangle(0, 0, screenW, screenH, WHITE);
            EndShaderMode();

            // Tiny HUD (a handful of trivial draws; negligible next to the fragment cost)
            DrawRectangle(0, 0, 320, 78, Fade(BLACK, 0.55f));
            DrawText("raylib stress test - direct / fragment-bound", 12, 10, 16, RAYWHITE);
            DrawText(TextFormat("RAYLIB_STRESS_LOAD (supersamples/pixel): %d", steps), 12, 32, 14, GREEN);
            DrawFPS(12, 52);
        EndDrawing();
    }

    UnloadShader(raymarch);
    CloseWindow();
    return 0;
}
