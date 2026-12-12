#include "nx_clocks.h"

#include <switch.h>

extern void debugPrintf(const char *fmt, ...);

#define NX_TARGET_CPU_HZ          1224000000u
#define NX_TARGET_GPU_HANDHELD_HZ  460800000u

static int          g_clocks_ready = 0;
static int          g_game_active  = 0;
static int          g_logged_apply = 0;
static ClkrstSession g_cpu_sess;
static ClkrstSession g_gpu_sess;
static int          g_has_cpu      = 0;
static int          g_has_gpu      = 0;
static u32          g_orig_cpu_hz  = 0;
static u32          g_orig_gpu_hz  = 0;

void nx_clocks_init(void) {
    if (g_clocks_ready)
        return;

    if (!hosversionAtLeast(8, 0, 0)) {
        debugPrintf("[clocks] clkrst requires HOS 8.0.0+, keeping system defaults\n");
        return;
    }

    Result rc = clkrstInitialize();
    if (R_FAILED(rc)) {
        debugPrintf("[clocks] clkrstInitialize failed: 0x%x\n", rc);
        return;
    }

    rc = clkrstOpenSession(&g_cpu_sess, PcvModuleId_CpuBus, 3);
    if (R_SUCCEEDED(rc)) {
        g_has_cpu = 1;
        if (R_FAILED(clkrstGetClockRate(&g_cpu_sess, &g_orig_cpu_hz)))
            g_orig_cpu_hz = 1020000000u;
    } else {
        debugPrintf("[clocks] open CPU session failed: 0x%x\n", rc);
    }

    rc = clkrstOpenSession(&g_gpu_sess, PcvModuleId_GPU, 3);
    if (R_SUCCEEDED(rc)) {
        g_has_gpu = 1;
        if (R_FAILED(clkrstGetClockRate(&g_gpu_sess, &g_orig_gpu_hz)))
            g_orig_gpu_hz = 384000000u;
    } else {
        debugPrintf("[clocks] open GPU session failed: 0x%x\n", rc);
    }

    /* PcvModuleId_EMC (RAM) is intentionally never opened or modified (stock RAM). */
    g_clocks_ready = 1;
    debugPrintf("[clocks] init ok (orig CPU=%u MHz GPU=%u MHz, EMC/RAM untouched)\n",
                (unsigned)(g_orig_cpu_hz / 1000000u),
                (unsigned)(g_orig_gpu_hz / 1000000u));
}

void nx_clocks_set_game_active(int active) {
    g_game_active = active ? 1 : 0;
}

void nx_clocks_apply_game(void) {
    if (!g_clocks_ready || !g_game_active)
        return;

    u32 applied_cpu = 0;
    u32 applied_gpu = 0;

    if (g_has_cpu) {
        Result rc = clkrstSetClockRate(&g_cpu_sess, NX_TARGET_CPU_HZ);
        if (R_FAILED(rc))
            debugPrintf("[clocks] set CPU %u Hz failed: 0x%x\n", NX_TARGET_CPU_HZ, rc);
        clkrstGetClockRate(&g_cpu_sess, &applied_cpu);
    }

    if (g_has_gpu) {
        u32 cur_gpu = 0;
        clkrstGetClockRate(&g_gpu_sess, &cur_gpu);
        AppletOperationMode mode = appletGetOperationMode();
        if (mode == AppletOperationMode_Handheld || cur_gpu < NX_TARGET_GPU_HANDHELD_HZ) {
            Result rc = clkrstSetClockRate(&g_gpu_sess, NX_TARGET_GPU_HANDHELD_HZ);
            if (R_FAILED(rc))
                debugPrintf("[clocks] set GPU %u Hz failed: 0x%x\n", NX_TARGET_GPU_HANDHELD_HZ, rc);
        }
        clkrstGetClockRate(&g_gpu_sess, &applied_gpu);
    }

    if (!g_logged_apply) {
        g_logged_apply = 1;
        debugPrintf("[clocks] applied CPU=%u MHz GPU=%u MHz (RAM stock)\n",
                    (unsigned)(applied_cpu / 1000000u),
                    (unsigned)(applied_gpu / 1000000u));
    }
}

void nx_clocks_shutdown(void) {
    if (!g_clocks_ready)
        return;

    g_game_active = 0;
    if (g_has_cpu) {
        if (g_orig_cpu_hz > 0)
            clkrstSetClockRate(&g_cpu_sess, g_orig_cpu_hz);
        clkrstCloseSession(&g_cpu_sess);
        g_has_cpu = 0;
    }
    if (g_has_gpu) {
        if (g_orig_gpu_hz > 0)
            clkrstSetClockRate(&g_gpu_sess, g_orig_gpu_hz);
        clkrstCloseSession(&g_gpu_sess);
        g_has_gpu = 0;
    }
    clkrstExit();
    g_clocks_ready = 0;
    debugPrintf("[clocks] restored stock clocks and exited\n");
}
