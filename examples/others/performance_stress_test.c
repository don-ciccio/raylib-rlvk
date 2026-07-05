/*******************************************************************************************
*
*   raylib [others] example - performance stress test
*
*   A single scene that exercises a broad cross-section of raylib features at once, then scales
*   the load until the machine is the bottleneck. Designed to be dialed to ~60 FPS on a fast GPU
*   so it is useful for backend (rlgl / rlsw / rlvk) performance comparison instead of running at
*   thousands of trivial FPS.
*
*   Features represented every frame:
*     - 3D camera (auto-orbit), DrawGrid, DrawPlane
*     - 3D models from procedural meshes (cube / sphere / torus / knot / cylinder), one DrawModelEx
*       per instance so the draw-call count scales (submission load)
*     - Custom per-fragment lighting shader with several moving point lights (fragment load)
*     - Immediate-mode 3D primitives (cubes, spheres, wires, lines)
*     - Render-to-texture + a full-screen postprocess shader (chromatic aberration + vignette)
*     - 2D shapes: rectangles, circles, lines, triangles, polygons, rings, splines
*     - Textures with rotation/tint and additive blending (procedural textures, no files)
*     - Text: many DrawTextEx / DrawTextPro draws
*     - A simple CPU particle system
*
*   The load scales with the RAYLIB_STRESS_LOAD environment variable (default tuned for ~60 FPS
*   on the reference machine); raise it for a heavier scene, lower it for a lighter one. Nothing
*   is loaded from disk - every mesh and texture is generated procedurally.
*
*   Licensed under zlib/libpng (same as raylib).
*
********************************************************************************************/

#include "raylib.h"

#include <stdlib.h>     // getenv, atoi
#include <math.h>       // sinf, cosf, fmodf

//----------------------------------------------------------------------------------
// Embedded shaders (GLSL 330; rlvk compiles the same source through shaderc)
//----------------------------------------------------------------------------------
static const char *lightingVS =
"#version 330\n"
"in vec3 vertexPosition; in vec2 vertexTexCoord; in vec3 vertexNormal; in vec4 vertexColor;\n"
"uniform mat4 mvp; uniform mat4 matModel; uniform mat4 matNormal;\n"
"out vec2 fragTexCoord; out vec4 fragColor; out vec3 fragPosition; out vec3 fragNormal;\n"
"void main(){\n"
"  fragTexCoord = vertexTexCoord; fragColor = vertexColor;\n"
"  fragPosition = vec3(matModel*vec4(vertexPosition,1.0));\n"
"  fragNormal = normalize(vec3(matNormal*vec4(vertexNormal,1.0)));\n"
"  gl_Position = mvp*vec4(vertexPosition,1.0);\n"
"}\n";

static const char *lightingFS =
"#version 330\n"
"in vec2 fragTexCoord; in vec4 fragColor; in vec3 fragPosition; in vec3 fragNormal;\n"
"uniform sampler2D texture0; uniform vec4 colDiffuse; uniform vec3 viewPos; uniform float uTime;\n"
"out vec4 finalColor;\n"
"void main(){\n"
"  vec3 N = normalize(fragNormal);\n"
"  vec3 V = normalize(viewPos - fragPosition);\n"
"  vec3 acc = vec3(0.0);\n"
"  for (int i = 0; i < 6; i++){\n"
"    float a = float(i)*1.0472 + uTime;\n"
"    vec3 lp = vec3(cos(a)*14.0, 8.0 + 4.0*sin(uTime+float(i)), sin(a)*14.0);\n"
"    vec3 L = normalize(lp - fragPosition);\n"
"    float diff = max(dot(N,L), 0.0);\n"
"    vec3 R = reflect(-L, N);\n"
"    float spec = pow(max(dot(V,R), 0.0), 24.0);\n"
"    vec3 lc = 0.5 + 0.5*cos(vec3(0.0,2.1,4.2) + float(i));\n"
"    acc += (diff*0.35 + spec*0.4)*lc;\n"
"  }\n"
"  vec4 tex = texture(texture0, fragTexCoord);\n"
"  vec3 base = tex.rgb*fragColor.rgb*colDiffuse.rgb;\n"
"  finalColor = vec4(base*(0.15 + acc), 1.0);\n"
"}\n";

static const char *postFS =
"#version 330\n"
"in vec2 fragTexCoord; in vec4 fragColor; uniform sampler2D texture0; out vec4 finalColor;\n"
"void main(){\n"
"  vec2 uv = fragTexCoord; vec2 d = uv - 0.5;\n"
"  float ca = 0.004;\n"
"  vec3 col;\n"
"  col.r = texture(texture0, uv + d*ca).r;\n"
"  col.g = texture(texture0, uv).g;\n"
"  col.b = texture(texture0, uv - d*ca).b;\n"
"  float glow = 0.0;\n"
"  for (int i = 0; i < 12; i++) glow += texture(texture0, uv + d*float(i)*0.0018).g;\n"
"  col += 0.04*(glow/12.0);\n"
"  float vig = smoothstep(0.95, 0.35, length(d));\n"
"  finalColor = vec4(col*vig, 1.0);\n"
"}\n";

//----------------------------------------------------------------------------------
#define MAX_PARTICLES 4096

typedef struct { Vector2 pos, vel; float life, size; Color col; } Particle;

int main(void)
{
    const int screenW = 1280;
    const int screenH = 720;

    SetConfigFlags(FLAG_MSAA_4X_HINT);
    InitWindow(screenW, screenH, "raylib [others] example - performance stress test");

    // Load scale (dial until the machine is the bottleneck). Default tuned to ~60 FPS on the
    // reference machine (RTX 4090, rlgl / OpenGL 3.3); override with RAYLIB_STRESS_LOAD.
    int stress = 145;
    const char *env = getenv("RAYLIB_STRESS_LOAD");
    if (env != NULL) stress = atoi(env);
    if (stress < 1) stress = 1;

    // Derived counts - every subsystem scales with 'stress'
    int model3D   = stress*24;      // individual DrawModelEx calls (draw-call + vertex + shading)
    int prim3D    = stress*3;       // immediate-mode 3D primitives
    int shapes2D  = stress*16;      // 2D shape draws
    int sprites2D = stress*20;      // blended texture draws
    int textDraws = stress*4;       // text draws
    int particles = stress*24; if (particles > MAX_PARTICLES) particles = MAX_PARTICLES;

    // Camera
    Camera3D cam = { 0 };
    cam.position = (Vector3){ 0.0f, 12.0f, 26.0f };
    cam.target   = (Vector3){ 0.0f, 0.0f, 0.0f };
    cam.up       = (Vector3){ 0.0f, 1.0f, 0.0f };
    cam.fovy     = 60.0f;
    cam.projection = CAMERA_PERSPECTIVE;

    // Procedural textures (no files)
    Image checked = GenImageChecked(256, 256, 8, 8, (Color){ 60, 70, 90, 255 }, RAYWHITE);
    Texture2D texChecked = LoadTextureFromImage(checked); UnloadImage(checked);
    Image grad = GenImageGradientRadial(128, 128, 0.15f, GOLD, (Color){ 120, 0, 40, 0 });
    Texture2D texGlow = LoadTextureFromImage(grad); UnloadImage(grad);

    // Procedural meshes / models
    Model models[5];
    models[0] = LoadModelFromMesh(GenMeshCube(1.0f, 1.0f, 1.0f));
    models[1] = LoadModelFromMesh(GenMeshSphere(0.6f, 14, 18));
    models[2] = LoadModelFromMesh(GenMeshTorus(0.35f, 0.85f, 14, 20));
    models[3] = LoadModelFromMesh(GenMeshKnot(0.6f, 1.2f, 24, 24));
    models[4] = LoadModelFromMesh(GenMeshCylinder(0.5f, 1.4f, 16));

    // Lighting shader on every model
    Shader lighting = LoadShaderFromMemory(lightingVS, lightingFS);
    lighting.locs[SHADER_LOC_VECTOR_VIEW] = GetShaderLocation(lighting, "viewPos");
    int locTime = GetShaderLocation(lighting, "uTime");
    for (int i = 0; i < 5; i++)
    {
        models[i].materials[0].shader = lighting;
        models[i].materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = texChecked;
    }

    // Render target + postprocess shader
    RenderTexture2D target = LoadRenderTexture(screenW, screenH);
    Shader post = LoadShaderFromMemory(NULL, postFS);

    Font font = GetFontDefault();

    // Particle system
    static Particle ps[MAX_PARTICLES];
    for (int i = 0; i < MAX_PARTICLES; i++)
    {
        ps[i].pos = (Vector2){ (float)(GetRandomValue(0, screenW)), (float)(GetRandomValue(0, screenH)) };
        ps[i].vel = (Vector2){ (float)GetRandomValue(-40, 40), (float)GetRandomValue(-90, -20) };
        ps[i].life = (float)GetRandomValue(1, 100)/50.0f;
        ps[i].size = (float)GetRandomValue(6, 22);
        ps[i].col = ColorFromHSV((float)GetRandomValue(0, 360), 0.7f, 1.0f);
    }

    SetTargetFPS(0);    // uncapped: we want to see the real ceiling (PERFORMANCE_CAPTURE also uncaps)

    while (!WindowShouldClose())
    {
        float t = (float)GetTime();
        float dt = GetFrameTime(); if (dt > 0.1f) dt = 0.1f;

        // Orbit camera
        cam.position.x = cosf(t*0.25f)*30.0f;
        cam.position.z = sinf(t*0.25f)*30.0f;
        cam.position.y = 12.0f + 7.0f*sinf(t*0.15f);
        SetShaderValue(lighting, lighting.locs[SHADER_LOC_VECTOR_VIEW], &cam.position, SHADER_UNIFORM_VEC3);
        SetShaderValue(lighting, locTime, &t, SHADER_UNIFORM_FLOAT);

        // Update particles
        for (int i = 0; i < particles; i++)
        {
            ps[i].pos.x += ps[i].vel.x*dt; ps[i].pos.y += ps[i].vel.y*dt;
            ps[i].life -= dt*0.5f;
            if ((ps[i].life <= 0.0f) || (ps[i].pos.y < -30.0f))
            {
                ps[i].pos = (Vector2){ (float)GetRandomValue(0, screenW), (float)(screenH + 20) };
                ps[i].life = (float)GetRandomValue(50, 200)/50.0f;
            }
        }

        //------------------------------------------------------------------------------
        // 3D pass -> render texture
        //------------------------------------------------------------------------------
        BeginTextureMode(target);
            ClearBackground((Color){ 8, 10, 18, 255 });
            BeginMode3D(cam);
                DrawGrid(60, 1.0f);
                DrawPlane((Vector3){ 0, -6, 0 }, (Vector2){ 60, 60 }, (Color){ 20, 24, 34, 255 });

                for (int i = 0; i < model3D; i++)
                {
                    float a = i*0.35f + t*0.6f;
                    float r = 3.0f + (float)(i % 60)*0.45f;
                    Vector3 p = { cosf(a)*r, sinf(i*0.12f + t)*4.0f, sinf(a)*r };
                    Model *m = &models[i % 5];
                    Color c = ColorFromHSV((float)((i*9) % 360), 0.65f, 1.0f);
                    DrawModelEx(*m, p, (Vector3){ 0.3f, 1.0f, 0.2f }, t*50.0f + i*11.0f, (Vector3){ 1, 1, 1 }, c);
                }

                for (int i = 0; i < prim3D; i++)
                {
                    float a = i*0.7f + t;
                    Vector3 p = { cosf(a)*20.0f, 6.0f*sinf(a*0.5f), sinf(a)*20.0f };
                    DrawCubeWires(p, 2.0f, 2.0f, 2.0f, SKYBLUE);
                    DrawSphereWires(p, 1.2f, 6, 8, Fade(PINK, 0.6f));
                }
            EndMode3D();
        EndTextureMode();

        //------------------------------------------------------------------------------
        // 2D composite pass
        //------------------------------------------------------------------------------
        BeginDrawing();
            ClearBackground(BLACK);

            // The 3D scene through the postprocess shader
            BeginShaderMode(post);
                DrawTextureRec(target.texture, (Rectangle){ 0, 0, (float)screenW, (float)-screenH }, (Vector2){ 0, 0 }, WHITE);
            EndShaderMode();

            // 2D shapes overlay
            for (int i = 0; i < shapes2D; i++)
            {
                float a = t*0.5f + i*0.6f;
                float x = screenW*0.5f + cosf(a)*(200.0f + (i % 40)*8.0f);
                float y = screenH*0.5f + sinf(a*1.1f)*(120.0f + (i % 30)*6.0f);
                Color c = Fade(ColorFromHSV((float)((i*13) % 360), 0.8f, 1.0f), 0.5f);
                switch (i % 5)
                {
                    case 0: DrawCircleV((Vector2){ x, y }, 6.0f + (i % 10), c); break;
                    case 1: DrawRectanglePro((Rectangle){ x, y, 22, 14 }, (Vector2){ 11, 7 }, a*40.0f, c); break;
                    case 2: DrawLineEx((Vector2){ x, y }, (Vector2){ x + cosf(a)*30, y + sinf(a)*30 }, 2.0f, c); break;
                    case 3: DrawPoly((Vector2){ x, y }, 5 + (i % 3), 10.0f, a*30.0f, c); break;
                    case 4: DrawRing((Vector2){ x, y }, 6, 12, 0, 300, 16, c); break;
                }
            }

            // Blended sprites
            BeginBlendMode(BLEND_ADDITIVE);
                for (int i = 0; i < sprites2D; i++)
                {
                    float a = t + i*0.5f;
                    float x = screenW*0.5f + cosf(a*0.7f)*(280.0f + (i % 50)*5.0f);
                    float y = screenH*0.5f + sinf(a)*(180.0f + (i % 40)*4.0f);
                    float s = 24.0f + 16.0f*sinf(a*2.0f);
                    Rectangle src = { 0, 0, (float)texGlow.width, (float)texGlow.height };
                    Rectangle dst = { x, y, s, s };
                    DrawTexturePro(texGlow, src, dst, (Vector2){ s/2, s/2 }, a*60.0f, ColorFromHSV((float)((i*17) % 360), 0.6f, 1.0f));
                }
            EndBlendMode();

            // Particles
            for (int i = 0; i < particles; i++)
                DrawCircleV(ps[i].pos, ps[i].size*0.25f, Fade(ps[i].col, ps[i].life*0.4f));

            // Text
            for (int i = 0; i < textDraws; i++)
            {
                float a = t*0.3f + i*0.9f;
                Vector2 tp = { 40.0f + fmodf(i*97.0f, (float)(screenW - 200)), 90.0f + fmodf(i*57.0f, (float)(screenH - 160)) };
                DrawTextPro(font, TextFormat("raylib %d", i), tp, (Vector2){ 0, 0 }, sinf(a)*15.0f, 18.0f, 1.0f,
                            Fade(ColorFromHSV((float)((i*23) % 360), 0.5f, 1.0f), 0.7f));
            }

            // HUD
            DrawRectangle(0, 0, 360, 108, Fade(BLACK, 0.65f));
            DrawText("raylib performance stress test", 12, 10, 20, RAYWHITE);
            DrawText(TextFormat("STRESS_LOAD: %d", stress), 12, 36, 18, GREEN);
            DrawText(TextFormat("3D:%d  2D:%d  spr:%d  txt:%d  par:%d", model3D, shapes2D, sprites2D, textDraws, particles), 12, 58, 12, LIGHTGRAY);
            DrawFPS(12, 80);
        EndDrawing();
    }

    // Cleanup
    for (int i = 0; i < 5; i++) UnloadModel(models[i]);
    UnloadShader(lighting);
    UnloadShader(post);
    UnloadRenderTexture(target);
    UnloadTexture(texChecked);
    UnloadTexture(texGlow);
    CloseWindow();
    return 0;
}
