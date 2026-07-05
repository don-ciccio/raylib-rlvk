/**********************************************************************************************
*
*   rcore_performance_capture.c - Full-speed frame-time + resource benchmarking hook
*
*   Compiled as its OWN translation unit (it includes <windows.h>/<dxgi1_4.h>, which would
*   collide with raylib's HWND/CloseWindow/ShowCursor redefinitions if pulled into rcore.c).
*   It uses no raylib API - timing is done with QueryPerformanceCounter - so there is no clash.
*
*   PerfCapture_Tick() is called once per frame from EndDrawing() (when PERFORMANCE_CAPTURE is
*   defined). It measures the running example at full speed for a fixed wall-clock window and
*   then writes per-run statistics and exits.
*
*   Each frame it records the frame time. At ~10 Hz it samples process CPU utilization,
*   working-set RAM, and per-process GPU video-memory usage. VRAM is read through DXGI
*   QueryVideoMemoryInfo, which is backend-agnostic: OpenGL, Vulkan, and the software renderer
*   are all measured identically (the software renderer simply reports ~0 VRAM).
*
*   After RAYLIB_PERF_WARMUP_MS of warm-up (excluded from stats) plus RAYLIB_PERF_DURATION_MS of
*   measurement, it writes:  <RAYLIB_PERF_DIR>/run_<RAYLIB_PERF_RUN>.rini  then exit(0).
*
*   All Windows measurement entry points are resolved dynamically (dxgi.dll, psapi.dll) so the
*   example link line needs no extra import libraries. On non-Windows the resource fields are 0.
*
**********************************************************************************************/

#include "rcore_performance_capture.h"

#include <stdlib.h>     // Required for: getenv(), malloc(), realloc(), qsort(), atoi(), atof(), exit()
#include <stdio.h>      // Required for: FILE, fopen(), fprintf(), snprintf()
#include <string.h>     // Required for: memset()
#include <stdbool.h>    // Required for: bool

#if defined(_WIN32)
    #define WIN32_LEAN_AND_MEAN
    #define COBJMACROS                      // Enable C-style COM method macros (IDXGIAdapter3_QueryVideoMemoryInfo, ...)
    #include <windows.h>
    #include <psapi.h>                      // PROCESS_MEMORY_COUNTERS (struct only; the function is resolved dynamically)
    #include <dxgi1_4.h>                    // IDXGIFactory1/Adapter3, DXGI_QUERY_VIDEO_MEMORY_INFO (header-only; COM via COBJMACROS)

    // GUIDs defined locally so we never have to link -ldxguid
    static const GUID RLPERF_IID_IDXGIFactory1 = { 0x770aae78, 0xf26f, 0x4dba, { 0xa8, 0x29, 0x25, 0x3c, 0x83, 0xd1, 0xb3, 0x87 } };
    static const GUID RLPERF_IID_IDXGIAdapter3 = { 0x645967a4, 0x1392, 0x4310, { 0xa7, 0x98, 0x80, 0x53, 0xce, 0x3e, 0x93, 0xfd } };

    typedef HRESULT (WINAPI *PFN_RLPERF_CreateDXGIFactory1)(REFIID, void **);
    typedef BOOL    (WINAPI *PFN_RLPERF_GetProcessMemoryInfo)(HANDLE, PROCESS_MEMORY_COUNTERS *, DWORD);
#endif

//----------------------------------------------------------------------------------
// High-resolution wall clock (independent of raylib's GetTime)
//----------------------------------------------------------------------------------
static double PerfNow(void)     // seconds
{
#if defined(_WIN32)
    static LARGE_INTEGER freq = { 0 };
    if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER c; QueryPerformanceCounter(&c);
    return (double)c.QuadPart/(double)freq.QuadPart;
#else
    return 0.0;
#endif
}

//----------------------------------------------------------------------------------
// Performance capture state
//----------------------------------------------------------------------------------
typedef struct rlPerfCapture {
    bool    inited;
    double  runStart;               // PerfNow() at the very first tick
    double  measureStart;           // PerfNow() when warm-up ended (0 until then)
    double  lastFrame;              // PerfNow() at previous tick
    double  durationMs;             // measurement window length (RAYLIB_PERF_DURATION_MS)
    double  warmupMs;               // warm-up length excluded from stats (RAYLIB_PERF_WARMUP_MS)

    double *frameMs;                // recorded per-frame times (ms), measurement window only
    int     frameCount;
    int     frameCap;

    double  lastSample;             // PerfNow() of last resource sample
    double  sampleIntervalMs;

    double  cpuSum, cpuPeak;  int cpuN;     // CPU utilization, percent of the whole machine
    double  ramSum, ramPeak;  int ramN;     // working-set RAM, bytes
    double  vramSum, vramPeak; int vramN;   // per-process GPU memory, bytes

#if defined(_WIN32)
    int             numCpu;
    ULARGE_INTEGER  prevKernel, prevUser;
    double          prevCpuWall;
    PFN_RLPERF_GetProcessMemoryInfo pGetProcessMemoryInfo;
    IDXGIAdapter3  *dxgiAdapter;
#endif
} rlPerfCapture;

static rlPerfCapture rlPerf = { 0 };

//----------------------------------------------------------------------------------
// Platform resource sampling (Windows; 0 elsewhere)
//----------------------------------------------------------------------------------
static void PerfCapture_InitResources(void)
{
#if defined(_WIN32)
    SYSTEM_INFO si; GetSystemInfo(&si);
    rlPerf.numCpu = (int)si.dwNumberOfProcessors;
    if (rlPerf.numCpu < 1) rlPerf.numCpu = 1;

    // Seed the CPU-time baseline
    FILETIME ftCreate, ftExit, ftKernel, ftUser;
    if (GetProcessTimes(GetCurrentProcess(), &ftCreate, &ftExit, &ftKernel, &ftUser))
    {
        rlPerf.prevKernel.LowPart = ftKernel.dwLowDateTime;  rlPerf.prevKernel.HighPart = ftKernel.dwHighDateTime;
        rlPerf.prevUser.LowPart   = ftUser.dwLowDateTime;    rlPerf.prevUser.HighPart   = ftUser.dwHighDateTime;
    }
    rlPerf.prevCpuWall = PerfNow();

    // Resolve GetProcessMemoryInfo dynamically (psapi.dll is always present) - no -lpsapi needed
    HMODULE hPsapi = LoadLibraryA("psapi.dll");
    if (hPsapi != NULL) rlPerf.pGetProcessMemoryInfo = (PFN_RLPERF_GetProcessMemoryInfo)(void *)GetProcAddress(hPsapi, "GetProcessMemoryInfo");

    // Resolve DXGI and pick the adapter with the most dedicated VRAM (the rendering GPU)
    HMODULE hDxgi = LoadLibraryA("dxgi.dll");
    if (hDxgi != NULL)
    {
        PFN_RLPERF_CreateDXGIFactory1 pCreate = (PFN_RLPERF_CreateDXGIFactory1)(void *)GetProcAddress(hDxgi, "CreateDXGIFactory1");
        if (pCreate != NULL)
        {
            IDXGIFactory1 *factory = NULL;
            if (SUCCEEDED(pCreate(&RLPERF_IID_IDXGIFactory1, (void **)&factory)) && (factory != NULL))
            {
                IDXGIAdapter3 *best = NULL;
                SIZE_T bestVram = 0;
                for (UINT i = 0; ; i++)
                {
                    IDXGIAdapter1 *adapter = NULL;
                    if (IDXGIFactory1_EnumAdapters1(factory, i, &adapter) != S_OK) break;

                    IDXGIAdapter3 *adapter3 = NULL;
                    if (SUCCEEDED(IDXGIAdapter1_QueryInterface(adapter, &RLPERF_IID_IDXGIAdapter3, (void **)&adapter3)) && (adapter3 != NULL))
                    {
                        DXGI_ADAPTER_DESC desc; memset(&desc, 0, sizeof(desc));
                        IDXGIAdapter3_GetDesc(adapter3, &desc);
                        if (desc.DedicatedVideoMemory >= bestVram)
                        {
                            bestVram = desc.DedicatedVideoMemory;
                            if (best != NULL) IDXGIAdapter3_Release(best);
                            best = adapter3;
                        }
                        else IDXGIAdapter3_Release(adapter3);
                    }
                    IDXGIAdapter1_Release(adapter);
                }
                rlPerf.dxgiAdapter = best;
                IDXGIFactory1_Release(factory);
            }
        }
    }
#endif
}

// Process CPU utilization since the previous call, in percent of one whole machine
static double PerfCapture_SampleCPU(void)
{
#if defined(_WIN32)
    FILETIME ftCreate, ftExit, ftKernel, ftUser;
    if (!GetProcessTimes(GetCurrentProcess(), &ftCreate, &ftExit, &ftKernel, &ftUser)) return 0.0;

    ULARGE_INTEGER k, u;
    k.LowPart = ftKernel.dwLowDateTime;  k.HighPart = ftKernel.dwHighDateTime;
    u.LowPart = ftUser.dwLowDateTime;    u.HighPart = ftUser.dwHighDateTime;

    double now = PerfNow();
    double busySec = (double)((k.QuadPart - rlPerf.prevKernel.QuadPart) + (u.QuadPart - rlPerf.prevUser.QuadPart))*1.0e-7; // 100ns -> s
    double wallSec = now - rlPerf.prevCpuWall;

    rlPerf.prevKernel = k;  rlPerf.prevUser = u;  rlPerf.prevCpuWall = now;

    if (wallSec <= 0.0) return 0.0;
    return (busySec/(wallSec*rlPerf.numCpu))*100.0;
#else
    return 0.0;
#endif
}

// Process working-set RAM, in bytes
static double PerfCapture_SampleRAM(void)
{
#if defined(_WIN32)
    if (rlPerf.pGetProcessMemoryInfo == NULL) return 0.0;
    PROCESS_MEMORY_COUNTERS pmc; memset(&pmc, 0, sizeof(pmc)); pmc.cb = sizeof(pmc);
    if (!rlPerf.pGetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) return 0.0;
    return (double)pmc.WorkingSetSize;
#else
    return 0.0;
#endif
}

// Per-process GPU video-memory usage on the local memory segment, in bytes
static double PerfCapture_SampleVRAM(void)
{
#if defined(_WIN32)
    if (rlPerf.dxgiAdapter == NULL) return 0.0;
    DXGI_QUERY_VIDEO_MEMORY_INFO info; memset(&info, 0, sizeof(info));
    if (FAILED(IDXGIAdapter3_QueryVideoMemoryInfo(rlPerf.dxgiAdapter, 0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info))) return 0.0;
    return (double)info.CurrentUsage;
#else
    return 0.0;
#endif
}

//----------------------------------------------------------------------------------
// Statistics + output
//----------------------------------------------------------------------------------
static int PerfCapture_CompareDouble(const void *a, const void *b)
{
    double da = *(const double *)a, db = *(const double *)b;
    return (da < db) ? -1 : (da > db) ? 1 : 0;
}

// Percentile from a pre-sorted ascending array (p in [0,100])
static double PerfCapture_Percentile(const double *sorted, int n, double p)
{
    if (n <= 0) return 0.0;
    int idx = (int)((p/100.0)*(n - 1) + 0.5);
    if (idx < 0) idx = 0;
    if (idx >= n) idx = n - 1;
    return sorted[idx];
}

static void PerfCapture_Finish(void)
{
    double elapsedSec = (rlPerf.measureStart > 0.0) ? (PerfNow() - rlPerf.measureStart) : 0.0;

    // Frame-time statistics (over the measurement window)
    double fMin = 0.0, fMax = 0.0, fMed = 0.0, fAvg = 0.0, fP95 = 0.0, fP99 = 0.0, fps = 0.0;
    if (rlPerf.frameCount > 0)
    {
        qsort(rlPerf.frameMs, rlPerf.frameCount, sizeof(double), PerfCapture_CompareDouble);
        double sum = 0.0;
        for (int i = 0; i < rlPerf.frameCount; i++) sum += rlPerf.frameMs[i];
        fMin = rlPerf.frameMs[0];
        fMax = rlPerf.frameMs[rlPerf.frameCount - 1];
        fMed = PerfCapture_Percentile(rlPerf.frameMs, rlPerf.frameCount, 50.0);
        fAvg = sum/rlPerf.frameCount;
        fP95 = PerfCapture_Percentile(rlPerf.frameMs, rlPerf.frameCount, 95.0);
        fP99 = PerfCapture_Percentile(rlPerf.frameMs, rlPerf.frameCount, 99.0);
        fps  = (elapsedSec > 0.0) ? (rlPerf.frameCount/elapsedSec) : 0.0;
    }

    double cpuAvg  = (rlPerf.cpuN  > 0) ? rlPerf.cpuSum/rlPerf.cpuN   : 0.0;
    double ramAvg  = (rlPerf.ramN  > 0) ? rlPerf.ramSum/rlPerf.ramN   : 0.0;
    double vramAvg = (rlPerf.vramN > 0) ? rlPerf.vramSum/rlPerf.vramN : 0.0;

    const char *dir = getenv("RAYLIB_PERF_DIR");
    if (dir == NULL) dir = ".";
    const char *runEnv = getenv("RAYLIB_PERF_RUN");
    int run = (runEnv != NULL) ? atoi(runEnv) : 1;

    char path[1024] = { 0 };
    snprintf(path, sizeof(path), "%s/run_%d.rini", dir, run);

    FILE *f = fopen(path, "w");
    if (f != NULL)
    {
        // rini "key value" format, consumed by the performance report tool
        fprintf(f, "# raylib performance capture run\n");
        fprintf(f, "run %d\n", run);
        fprintf(f, "frames %d\n", rlPerf.frameCount);
        fprintf(f, "measured_seconds %.6f\n", elapsedSec);
        fprintf(f, "fps %.4f\n", fps);
        fprintf(f, "frame_min_ms %.6f\n", fMin);
        fprintf(f, "frame_max_ms %.6f\n", fMax);
        fprintf(f, "frame_median_ms %.6f\n", fMed);
        fprintf(f, "frame_avg_ms %.6f\n", fAvg);
        fprintf(f, "frame_p95_ms %.6f\n", fP95);
        fprintf(f, "frame_p99_ms %.6f\n", fP99);
        fprintf(f, "cpu_avg_pct %.4f\n", cpuAvg);
        fprintf(f, "cpu_peak_pct %.4f\n", rlPerf.cpuPeak);
        fprintf(f, "ram_avg_bytes %.0f\n", ramAvg);
        fprintf(f, "ram_peak_bytes %.0f\n", rlPerf.ramPeak);
        fprintf(f, "vram_avg_bytes %.0f\n", vramAvg);
        fprintf(f, "vram_peak_bytes %.0f\n", rlPerf.vramPeak);
        fclose(f);
    }

    exit(0);
}

//----------------------------------------------------------------------------------
// Per-frame entry point (called from EndDrawing)
//----------------------------------------------------------------------------------
void PerfCapture_Tick(void)
{
    double now = PerfNow();

    // Lazy init on the first frame; that frame is a throwaway (window/context still warming)
    if (!rlPerf.inited)
    {
        rlPerf.inited = true;
        rlPerf.runStart = now;
        rlPerf.lastFrame = now;
        rlPerf.lastSample = now;
        rlPerf.sampleIntervalMs = 100.0;                    // 10 Hz resource sampling

        const char *durEnv = getenv("RAYLIB_PERF_DURATION_MS");
        const char *wupEnv = getenv("RAYLIB_PERF_WARMUP_MS");
        rlPerf.durationMs = (durEnv != NULL) ? atof(durEnv) : 10000.0;
        rlPerf.warmupMs   = (wupEnv != NULL) ? atof(wupEnv) : 500.0;
        if (rlPerf.durationMs <= 0.0) rlPerf.durationMs = 10000.0;
        if (rlPerf.warmupMs < 0.0) rlPerf.warmupMs = 0.0;

        rlPerf.frameCap = 4096;
        rlPerf.frameMs = (double *)malloc(sizeof(double)*rlPerf.frameCap);

        PerfCapture_InitResources();
        return;
    }

    double dtMs = (now - rlPerf.lastFrame)*1000.0;
    rlPerf.lastFrame = now;

    // Still warming up: nothing recorded, just let the window/pipeline settle
    if ((now - rlPerf.runStart)*1000.0 < rlPerf.warmupMs) return;

    // First measured frame: mark the measurement start and reset the resource baselines
    if (rlPerf.measureStart <= 0.0)
    {
        rlPerf.measureStart = now;
        rlPerf.lastSample = now;
        rlPerf.prevCpuWall = now;
        PerfCapture_SampleCPU();            // discard the warm-up-spanning first CPU delta
        return;                             // this frame's dt straddles the warm-up boundary; skip it
    }

    // Record this frame time
    if (rlPerf.frameMs != NULL)
    {
        if (rlPerf.frameCount >= rlPerf.frameCap)
        {
            rlPerf.frameCap *= 2;
            rlPerf.frameMs = (double *)realloc(rlPerf.frameMs, sizeof(double)*rlPerf.frameCap);
        }
        if (rlPerf.frameMs != NULL) rlPerf.frameMs[rlPerf.frameCount++] = dtMs;
    }

    // Sample CPU / RAM / VRAM at a fixed cadence (independent of frame rate)
    if ((now - rlPerf.lastSample)*1000.0 >= rlPerf.sampleIntervalMs)
    {
        rlPerf.lastSample = now;

        double cpu = PerfCapture_SampleCPU();
        rlPerf.cpuSum += cpu; rlPerf.cpuN++;  if (cpu > rlPerf.cpuPeak) rlPerf.cpuPeak = cpu;

        double ram = PerfCapture_SampleRAM();
        rlPerf.ramSum += ram; rlPerf.ramN++;  if (ram > rlPerf.ramPeak) rlPerf.ramPeak = ram;

        double vram = PerfCapture_SampleVRAM();
        rlPerf.vramSum += vram; rlPerf.vramN++;  if (vram > rlPerf.vramPeak) rlPerf.vramPeak = vram;
    }

    // Measurement window elapsed -> write stats and exit
    if ((now - rlPerf.measureStart)*1000.0 >= rlPerf.durationMs) PerfCapture_Finish();
}
