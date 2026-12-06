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

static int exit_callback(int, int, void *) { sceKernelExitGame(); return 0; }
static int callback_thread(SceSize, void *) {
    int cbid = sceKernelCreateCallback("VBPSP Exit Callback", exit_callback, 0);
    if (cbid >= 0) sceKernelRegisterExitCallback(cbid);
    sceKernelSleepThreadCB(); return 0;
}
static void setup_callbacks() {
    SceUID thid = sceKernelCreateThread("VBPSP Callback Thread", callback_thread, 0x11, 0xFA0, 0, 0);
    if (thid >= 0) sceKernelStartThread(thid, 0, 0);
}

static int g_frameskip = 1;
static bool g_swap = false;
static int g_clock = 333;
static bool g_fps_counter = false;
static bool g_audio_enabled = true;
static int g_3d_mode = 0;
static const char *g_3d_modes[] = { "2D (Standard red)", "Anaglyph", "Side-by-side", "Vertical lines", "Horizontal lines", "CyberScope" };

static const unsigned int DEFAULT_MAP[10] = {
    PSP_CTRL_CROSS, PSP_CTRL_CIRCLE, PSP_CTRL_START, PSP_CTRL_SELECT,
    PSP_CTRL_UP, PSP_CTRL_DOWN, PSP_CTRL_LEFT, PSP_CTRL_RIGHT,
    PSP_CTRL_LTRIGGER, PSP_CTRL_RTRIGGER
};
static const char *CONTROL_NAMES[10] = { "VB A", "VB B", "Start", "Select", "Up", "Down", "Left", "Right", "L", "R" };
static const unsigned int PSP_BUTTONS[] = {
    PSP_CTRL_CROSS, PSP_CTRL_CIRCLE, PSP_CTRL_SQUARE, PSP_CTRL_TRIANGLE,
    PSP_CTRL_UP, PSP_CTRL_DOWN, PSP_CTRL_LEFT, PSP_CTRL_RIGHT,
    PSP_CTRL_LTRIGGER, PSP_CTRL_RTRIGGER, PSP_CTRL_START, PSP_CTRL_SELECT
};
static const char *PSP_BUTTON_NAMES[] = {
    "Cross", "Circle", "Square", "Triangle", "Up", "Down", "Left", "Right",
    "L", "R", "Start", "Select"
};
static unsigned int g_mapping[10];
static unsigned int g_presets[4][10];
static bool g_preset_valid[4] = { true, false, false, false };
static int g_preset = 0;
static const char *PRESET_FILE = "ms0:/VBPSP_CONTROLS.DAT";

static void wait_release() {
    SceCtrlData pad;
    do { sceCtrlReadBufferPositive(&pad, 1); sceKernelDelayThread(16000); } while (pad.Buttons);
}
static int button_index(unsigned int mask) {
    for (int i=0; i<12; ++i) if (PSP_BUTTONS[i] == mask) return i;
    return -1;
}
static void apply_mapping() { vb_set_button_mapping(g_mapping); }
static void load_presets() {
    memcpy(g_presets[0], DEFAULT_MAP, sizeof(DEFAULT_MAP));
    SceUID fd = sceIoOpen(PRESET_FILE, PSP_O_RDONLY, 0);
    if (fd >= 0) {
        struct PresetData { unsigned int magic; unsigned int maps[3][10]; } data;
        int n = sceIoRead(fd, &data, sizeof(data)); sceIoClose(fd);
        if (n == (int)sizeof(data) && data.magic == 0x56425031) {
            for (int p=1; p<4; ++p) {
                bool valid = true;
                for (int i=0; i<10; ++i) {
                    bool known = false;
                    for (int b=0; b<12; ++b) if (data.maps[p-1][i] == PSP_BUTTONS[b]) known = true;
                    if (!known) valid = false;
                }
                if (valid) { memcpy(g_presets[p], data.maps[p-1], sizeof(g_presets[p])); g_preset_valid[p] = true; }
            }
        }
    }
    memcpy(g_mapping, g_presets[0], sizeof(g_mapping));
}
static void save_presets() {
    struct PresetData { unsigned int magic; unsigned int maps[3][10]; } data;
    data.magic = 0x56425031;
    for (int p=1; p<4; ++p) memcpy(data.maps[p-1], g_presets[p], sizeof(g_presets[p]));
    SceUID fd = sceIoOpen(PRESET_FILE, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd >= 0) { sceIoWrite(fd, &data, sizeof(data)); sceIoClose(fd); }
}
static void draw_controls(int selected, const char *message) {
    pspDebugScreenClear();
    pspDebugScreenSetTextColor(0xFF3030FF); pspDebugScreenSetXY(4,1);
    pspDebugScreenPrintf("CONTROLS / MAPPING");
    pspDebugScreenSetTextColor(0xFFAAAAAA); pspDebugScreenSetXY(4,2);
    pspDebugScreenPrintf("Preset: %s", g_preset == 0 ? "Default (built-in)" : (g_preset == 1 ? "Custom 1" : (g_preset == 2 ? "Custom 2" : "Custom 3")));
    for (int i=0; i<10; ++i) {
        int bi = button_index(g_mapping[i]);
        pspDebugScreenSetXY(5,4+i);
        pspDebugScreenSetTextColor(i == selected ? 0xFF3030FF : 0xFFEEEEEE);
        pspDebugScreenPrintf("%c %-7s : %s", i == selected ? '>' : ' ', CONTROL_NAMES[i], bi >= 0 ? PSP_BUTTON_NAMES[bi] : "?");
    }
    pspDebugScreenSetTextColor(0xFFAAAAAA); pspDebugScreenSetXY(4,16);
    pspDebugScreenPrintf("X: remap selected   Left/Right: choose preset");
    pspDebugScreenSetXY(4,17); pspDebugScreenPrintf("Square: save custom preset   O: return");
    pspDebugScreenSetXY(4,19); pspDebugScreenSetTextColor(0xFF777777);
    pspDebugScreenPrintf("%s", message ? message : "");
}
static void controls_menu() {
    int selected = 0; bool redraw = true; const char *message = "";
    while (1) {
        if (redraw) { draw_controls(selected, message); redraw = false; }
        SceCtrlData pad; sceCtrlReadBufferPositive(&pad, 1);
        if (pad.Buttons & PSP_CTRL_UP) { selected = (selected + 9) % 10; wait_release(); redraw = true; }
        else if (pad.Buttons & PSP_CTRL_DOWN) { selected = (selected + 1) % 10; wait_release(); redraw = true; }
        else if (pad.Buttons & PSP_CTRL_LEFT || pad.Buttons & PSP_CTRL_RIGHT) {
            bool right = (pad.Buttons & PSP_CTRL_RIGHT) != 0;
            g_preset = (g_preset + (right ? 1 : 3)) % 4;
            if (g_preset == 0 || g_preset_valid[g_preset]) {
                memcpy(g_mapping, g_presets[g_preset], sizeof(g_mapping)); apply_mapping();
                message = "Preset loaded.";
            } else message = "Empty preset: remap buttons, then press Square to save.";
            wait_release(); redraw = true;
        }
        else if (pad.Buttons & PSP_CTRL_CROSS) {
            pspDebugScreenClear(); pspDebugScreenSetTextColor(0xFFEEEEEE);
            pspDebugScreenSetXY(4,8); pspDebugScreenPrintf("Press a PSP button for %s...", CONTROL_NAMES[selected]);
            SceCtrlData capture;
            while (1) {
                sceCtrlReadBufferPositive(&capture, 1);
                unsigned int pressed = capture.Buttons & (PSP_CTRL_CROSS|PSP_CTRL_CIRCLE|PSP_CTRL_SQUARE|PSP_CTRL_TRIANGLE|PSP_CTRL_UP|PSP_CTRL_DOWN|PSP_CTRL_LEFT|PSP_CTRL_RIGHT|PSP_CTRL_LTRIGGER|PSP_CTRL_RTRIGGER|PSP_CTRL_START|PSP_CTRL_SELECT);
                if (pressed) {
                    for (int b=0; b<12; ++b) if (pressed & PSP_BUTTONS[b]) { g_mapping[selected] = PSP_BUTTONS[b]; break; }
                    break;
                }
                sceKernelDelayThread(10000);
            }
            wait_release(); apply_mapping(); message = "Mapping changed. Save it to keep it after reboot."; redraw = true;
        }
        else if (pad.Buttons & PSP_CTRL_SQUARE) {
            if (g_preset == 0) message = "Default is protected. Choose Custom 1, 2, or 3 first.";
            else {
                memcpy(g_presets[g_preset], g_mapping, sizeof(g_mapping));
                g_preset_valid[g_preset] = true; save_presets(); message = "Custom preset saved to Memory Stick.";
            }
            wait_release(); redraw = true;
        }
        else if (pad.Buttons & PSP_CTRL_CIRCLE) { wait_release(); return; }
        sceKernelDelayThread(16000);
    }
}

static void draw_menu(int selected) {
    pspDebugScreenSetBackColor(0xFF080808); pspDebugScreenSetTextColor(0xFFEEEEEE); pspDebugScreenClear();
    pspDebugScreenSetXY(7,2); pspDebugScreenSetTextColor(0xFF3030FF); pspDebugScreenPrintf("VIRTUAL BOY PSP");
    pspDebugScreenSetTextColor(0xFFAAAAAA); pspDebugScreenSetXY(7,3); pspDebugScreenPrintf("PSP-3000 / ARK-5 edition");
    const char *items[] = {"Load ROM", "Frame skip", "Swap display", "CPU clock", "FPS counter", "Audio output", "Display mode", "Controls / Mapping", "About / Exit"};
    for (int i=0; i<9; ++i) {
        pspDebugScreenSetXY(7,6+i*2); pspDebugScreenSetTextColor(i == selected ? 0xFF3030FF : 0xFFBBBBBB);
        pspDebugScreenPrintf("%s %s", i == selected ? ">" : " ", items[i]);
        if (i == 5) pspDebugScreenPrintf(": %s", g_audio_enabled ? "ON" : "OFF");
        if (i == 6) pspDebugScreenPrintf(": %s", g_3d_modes[g_3d_mode]);
    }
    pspDebugScreenSetTextColor(0xFF777777); pspDebugScreenSetXY(7,23);
    pspDebugScreenPrintf("D-pad: navigate   X: select / cycle   O: back");
    pspDebugScreenSetXY(3,25);
    pspDebugScreenPrintf("Frameskip:%d Display:%s CPU:%d FPS:%s", g_frameskip, g_swap ? "Swapped" : "Normal", g_clock, g_fps_counter ? "ON" : "OFF");
}

int main() {
    setup_callbacks(); pspDebugScreenInit(); sceCtrlSetSamplingCycle(0); sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    load_presets(); apply_mapping(); scePowerSetClockFrequency(g_clock, g_clock, g_clock/2);
    int selected = 0; bool redraw_menu = true; SceCtrlData pad;
    while (1) {
        if (redraw_menu) { draw_menu(selected); redraw_menu = false; }
        sceCtrlReadBufferPositive(&pad, 1);
        if (pad.Buttons & PSP_CTRL_UP) { selected = (selected + 8) % 9; wait_release(); redraw_menu = true; }
        else if (pad.Buttons & PSP_CTRL_DOWN) { selected = (selected + 1) % 9; wait_release(); redraw_menu = true; }
        else if (pad.Buttons & PSP_CTRL_CROSS) {
            wait_release();
            if (selected == 0) {
                char path[256] = {0};
                if (browse_rom(path, sizeof(path))) {
                    if (vb_load_rom(path)) { vb_set_3d_mode(g_3d_mode); apply_mapping(); vb_run(g_frameskip, g_swap, g_fps_counter); }
                    else { pspDebugScreenClear(); pspDebugScreenSetTextColor(0xFF3030FF); pspDebugScreenPrintf("Could not load ROM: %s\nPress X.", path); wait_release(); }
                }
                redraw_menu = true;
            } else if (selected == 1) { g_frameskip = (g_frameskip + 1) % 4; redraw_menu = true; }
            else if (selected == 2) { g_swap = !g_swap; redraw_menu = true; }
            else if (selected == 3) { g_clock = (g_clock == 333) ? 300 : 333; scePowerSetClockFrequency(g_clock, g_clock, g_clock/2); redraw_menu = true; }
            else if (selected == 4) { g_fps_counter = !g_fps_counter; redraw_menu = true; }
            else if (selected == 5) { g_audio_enabled = !g_audio_enabled; vb_set_audio_enabled(g_audio_enabled); redraw_menu = true; }
            else if (selected == 6) { g_3d_mode = (g_3d_mode + 1) % 6; redraw_menu = true; }
            else if (selected == 7) { controls_menu(); redraw_menu = true; }
            else if (selected == 8) {
                pspDebugScreenClear(); pspDebugScreenPrintf("VBPSP development build\n\nX: return   O: exit\n");
                sceCtrlReadBufferPositive(&pad, 1);
                while (!(pad.Buttons & PSP_CTRL_CROSS) && !(pad.Buttons & PSP_CTRL_CIRCLE)) { sceCtrlReadBufferPositive(&pad, 1); sceKernelDelayThread(16000); }
                if (pad.Buttons & PSP_CTRL_CIRCLE) break; redraw_menu = true;
            }
        } else if (pad.Buttons & PSP_CTRL_CIRCLE) break;
        sceKernelDelayThread(16000);
    }
    sceKernelExitGame(); return 0;
}
