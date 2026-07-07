/*******************************************************************************************
*
*   raylib [others] test - memory soak metrics (Windows measurement TU)
*
*   Process CPU RAM (private bytes via psapi) and process VRAM (DXGI local-segment usage).
*   Kept in its own translation unit: windows.h and raylib.h cannot be included together
*   (Rectangle/CloseWindow/ShowCursor collide).
*
*   Copyright (c) 2026 rygo6 and claude
*
********************************************************************************************/

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <psapi.h>              // GetProcessMemoryInfo
#include <dxgi1_4.h>            // IDXGIAdapter3::QueryVideoMemoryInfo

static const GUID SOAK_IID_IDXGIFactory4 = { 0x1bc6ea02, 0xef36, 0x464f, { 0xbf, 0x0c, 0x21, 0xca, 0x39, 0xe5, 0x16, 0x8a } };
static const GUID SOAK_IID_IDXGIAdapter3 = { 0x645967a4, 0x1392, 0x4310, { 0xa7, 0x98, 0x80, 0x53, 0xce, 0x3e, 0x93, 0xfd } };

static IDXGIAdapter3 *soakAdapter = NULL;

// Process CPU memory: private bytes (commit), immune to working-set trimming noise
long long SoakCpuBytes(void)
{
    PROCESS_MEMORY_COUNTERS_EX pmc = { 0 };
    pmc.cb = sizeof(pmc);
    GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&pmc, sizeof(pmc));
    return (long long)pmc.PrivateUsage;
}

// Process VRAM: DXGI local-segment usage for this process (driver-reported)
long long SoakVramBytes(void)
{
    if (soakAdapter == NULL)
    {
        IDXGIFactory4 *factory = NULL;
        if (CreateDXGIFactory1(&SOAK_IID_IDXGIFactory4, (void **)&factory) != 0) return -1;
        IDXGIAdapter1 *adapter = NULL;
        if (IDXGIFactory4_EnumAdapters1(factory, 0, &adapter) != 0) { IDXGIFactory4_Release(factory); return -1; }
        IDXGIAdapter1_QueryInterface(adapter, &SOAK_IID_IDXGIAdapter3, (void **)&soakAdapter);
        IDXGIAdapter1_Release(adapter);
        IDXGIFactory4_Release(factory);
        if (soakAdapter == NULL) return -1;
    }
    DXGI_QUERY_VIDEO_MEMORY_INFO info = { 0 };
    if (IDXGIAdapter3_QueryVideoMemoryInfo(soakAdapter, 0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info) != 0) return -1;
    return (long long)info.CurrentUsage;
}
#else
long long SoakCpuBytes(void)  { return 0; }
long long SoakVramBytes(void) { return 0; }
#endif
