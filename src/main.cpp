#include <pspkernel.h>
#include <pspdebug.h>
#include <pspctrl.h>
#include <psppower.h>
#include <pspiofilemgr.h>
#include <cstdio>
#include <cstring>
#include "rom_browser.h"
#include "vb_core.h"

PSP_MODULE_INFO("VBPSP", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

static int exit_callback(int, int, void *)
{
    sceKernelExitGame();
    return 0;
}

static int callback_thread(SceSize, void *)
{
    int cbid = sceKernelCreateCallback("VBPSP Exit Callback", exit_callback, 0);
    if (cbid >= 0) sceKernelRegisterExitCallback(cbid);
    sceKernelSleepThreadCB();
    return 0;
}

static void setup_callbacks()
{
    SceUID thid = sceKernelCreateThread("VBPSP Callback Thread", callback_thread,
                                        0x11, 0xFA0, 0, 0);
    if (thid >= 0) sceKernelStartThread(thid, 0, 0);
}

static int g_frameskip = 1;
static bool g_swap = false;
static int g_clock = 333;
static bool g_fps_counter = false;
static int g_3d_mode = 1;
static const char *g_3d_modes[] = { "Original (red)", "Anaglyph", "Side-by-side", "Vertical lines", "Horizontal lines", "CyberScope" };

static void wait_release()
{
    SceCtrlData pad;
    do { sceCtrlReadBufferPositive(&pad, 1); sceKernelDelayThread(16000); }
    while (pad.Buttons);
}

static void draw_menu(int selected)
{
    pspDebugScreenSetBackColor(0xFF080808);
    pspDebugScreenSetTextColor(0xFFEEEEEE);
    pspDebugScreenClear();
    pspDebugScreenSetXY(7, 2);
    pspDebugScreenSetTextColor(0xFF3030FF);
    pspDebugScreenPrintf("VIRTUAL BOY PSP");
    pspDebugScreenSetTextColor(0xFFAAAAAA);
    pspDebugScreenSetXY(7, 3);
    pspDebugScreenPrintf("PSP-3000 / ARK-5 edition");
    const char *items[] = {"Load ROM", "Frame skip", "Swap display", "CPU clock", "FPS counter", "Display mode", "About / Exit"};
    for (int i=0; i<7; ++i) {
        pspDebugScreenSetXY(8, 7+i*2);
        pspDebugScreenSetTextColor(i == selected ? 0xFF3030FF : 0xFFBBBBBB);
        pspDebugScreenPrintf("%s %s", i == selected ? ">" : " ", items[i]);
        if (i == 5) pspDebugScreenPrintf(": %s", g_3d_modes[g_3d_mode]);
    }
    pspDebugScreenSetTextColor(0xFF777777);
    pspDebugScreenSetXY(7, 20);
    pspDebugScreenPrintf("D-pad: navigate   X: select   O: back");
    pspDebugScreenSetXY(3, 22);
    pspDebugScreenPrintf("Frameskip: %d   Display: %s   CPU: %d MHz   FPS: %s", g_frameskip, g_swap ? "Swapped" : "Normal", g_clock, g_fps_counter ? "ON" : "OFF");
}

int main()
{
    setup_callbacks();
    pspDebugScreenInit();
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    /* The PSP normally starts at a lower clock. Actually apply the 333 MHz
       setting shown in the menu instead of merely displaying that value. */
    scePowerSetClockFrequency(g_clock, g_clock, g_clock / 2);
    int selected = 0;
    bool redraw_menu = true;
    SceCtrlData pad;
    while (1) {
        if (redraw_menu) {
            draw_menu(selected);
            redraw_menu = false;
        }
        sceCtrlReadBufferPositive(&pad, 1);
        if (pad.Buttons & PSP_CTRL_UP) { selected = (selected + 6) % 7; wait_release(); redraw_menu = true; }
        if (pad.Buttons & PSP_CTRL_DOWN) { selected = (selected + 1) % 7; wait_release(); redraw_menu = true; }
        if (pad.Buttons & PSP_CTRL_CROSS) {
            wait_release();
            if (selected == 0) {
                char path[256] = {0};
                if (browse_rom(path, sizeof(path))) {
                    if (vb_load_rom(path)) {
                        vb_set_3d_mode(g_3d_mode);
                        vb_run(g_frameskip, g_swap, g_fps_counter);
                    } else {
                        pspDebugScreenClear();
                        pspDebugScreenSetTextColor(0xFF3030FF);
                        pspDebugScreenPrintf("Could not load ROM: %s\nPress X.", path);
                        wait_release();
                    }
                }
                redraw_menu = true;
            } else if (selected == 1) {
                g_frameskip = (g_frameskip + 1) % 4;
                redraw_menu = true;
            } else if (selected == 2) {
                g_swap = !g_swap;
                redraw_menu = true;
            } else if (selected == 3) {
                g_clock = (g_clock == 333) ? 300 : 333;
                scePowerSetClockFrequency(g_clock, g_clock, g_clock/2);
                redraw_menu = true;
            } else if (selected == 4) {
                g_fps_counter = !g_fps_counter;
                redraw_menu = true;
            } else if (selected == 5) {
                g_3d_mode = (g_3d_mode + 1) % 6;
                redraw_menu = true;
            } else if (selected == 6) {
                pspDebugScreenClear();
                pspDebugScreenPrintf("VBPSP development build\n\nX: return   O: exit\n");
                sceCtrlReadBufferPositive(&pad, 1);
                while (!(pad.Buttons & PSP_CTRL_CROSS) && !(pad.Buttons & PSP_CTRL_CIRCLE)) {
                    sceCtrlReadBufferPositive(&pad, 1); sceKernelDelayThread(16000);
                }
                if (pad.Buttons & PSP_CTRL_CIRCLE) break;
                redraw_menu = true;
            }
        }
        if (pad.Buttons & PSP_CTRL_CIRCLE) break;
        sceKernelDelayThread(16000);
    }
    sceKernelExitGame();
    return 0;
}
