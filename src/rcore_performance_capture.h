/**********************************************************************************************
*
*   rcore_performance_capture.h - Full-speed frame-time + resource benchmarking hook (interface)
*
*   Declaration only. Included by rcore.c when PERFORMANCE_CAPTURE is defined. The implementation
*   lives in rcore_performance_capture.c, compiled as its own translation unit so it can include
*   <windows.h>/<dxgi1_4.h> without colliding with raylib's own HWND/CloseWindow/ShowCursor
*   redefinitions inside rcore.c.
*
*   PerfCapture_Tick() is called once per frame from EndDrawing(). It measures the example at
*   full speed for a fixed window, then writes per-run statistics (min/max/median/avg frame time,
*   fps, avg/peak CPU/RAM/VRAM) to <RAYLIB_PERF_DIR>/run_<RAYLIB_PERF_RUN>.rini and exits.
*
**********************************************************************************************/

#ifndef RCORE_PERFORMANCE_CAPTURE_H
#define RCORE_PERFORMANCE_CAPTURE_H

#ifdef __cplusplus
extern "C" {
#endif

void PerfCapture_Tick(void);    // Record frame time + sample resources; writes stats and exits after the run

#ifdef __cplusplus
}
#endif

#endif // RCORE_PERFORMANCE_CAPTURE_H
