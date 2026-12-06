#include "vb_core.h"
#include "libretro.h"
#include <pspkernel.h>
#include <pspdebug.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <pspaudio.h>
#include <pspiofilemgr.h>
#include <cstdlib>
#include <cstring>
#include <cstdio>

static unsigned char *g_rom = 0;
static unsigned int g_rom_size = 0;
static char g_rom_path[256] = {0};
static int g_save_slot = 0;
static bool g_suppress_input = false;
static unsigned int g_state_feedback = 0;
static unsigned long long g_state_feedback_until = 0;
static unsigned int g_pad = 0;
static unsigned int g_audio_channel = 0xFFFFFFFFu;
static bool g_audio_enabled = true;
static enum retro_pixel_format g_pixel_format = RETRO_PIXEL_FORMAT_0RGB1555;
static int g_frameskip_level = 0;
static int g_video_frame_counter = 0;
static bool g_swap_display = false;
static unsigned int __attribute__((aligned(64))) g_framebuffer[2][512 * 272];
static unsigned int g_draw_index = 0;
static bool g_frame_ready = false;
static bool g_fps_enabled = false;
static unsigned int g_fps_value = 0;
static unsigned int g_fps_frames = 0;
static unsigned long long g_fps_time = 0;
static int g_3d_mode = 1;
static const char *g_3d_mode_value = "anaglyph";

extern "C" {
void retro_set_environment(retro_environment_t);
void retro_set_video_refresh(retro_video_refresh_t);
void retro_set_audio_sample(retro_audio_sample_t);
void retro_set_audio_sample_batch(retro_audio_sample_batch_t);
void retro_set_input_poll(retro_input_poll_t);
void retro_set_input_state(retro_input_state_t);
void retro_init(void);
void retro_deinit(void);
bool retro_load_game(const struct retro_game_info *);
void retro_unload_game(void);
void retro_run(void);
size_t retro_serialize_size(void);
bool retro_serialize(void *, size_t);
bool retro_unserialize(const void *, size_t);
}

static void log_message(enum retro_log_level, const char *, ...) {}

static bool environment_cb(unsigned command, void *data)
{
    switch (command) {
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
        if (data) { ((struct retro_log_callback *)data)->log = log_message; return true; }
        return false;
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
        if (!data) return false;
        g_pixel_format = *(enum retro_pixel_format *)data;
        return g_pixel_format == RETRO_PIXEL_FORMAT_0RGB1555 ||
               g_pixel_format == RETRO_PIXEL_FORMAT_XRGB8888 ||
               g_pixel_format == RETRO_PIXEL_FORMAT_RGB565;
    case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:
        if (!data) return false;
        *(unsigned *)data = 0; /* Force the legacy variables interface supported below. */
        return true;
    case RETRO_ENVIRONMENT_SET_VARIABLES:
        return true; /* The PSP menu supplies the selected value via GET_VARIABLE. */
    case RETRO_ENVIRONMENT_GET_VARIABLE:
        if (!data) return false;
        {
            struct retro_variable *var = (struct retro_variable *)data;
            if (var->key && strcmp(var->key, "vb_3dmode") == 0) {
                static const char *modes[] = { "anaglyph", "side-by-side", "vli", "hli", "cyberscope" };
                var->value = modes[g_3d_mode == 0 ? 0 : g_3d_mode - 1];
                return true;
            }
            if (var->key && strcmp(var->key, "vb_anaglyph_preset") == 0) {
                var->value = (g_3d_mode == 0) ? "disabled" : "red & cyan";
                return true;
            }
            /* Explicit frontend defaults: preserve the red palette and avoid
               the core's VR presentation path on this 2D PSP framebuffer. */
            if (var->key && strcmp(var->key, "vb_color_mode") == 0) {
                var->value = "black & red";
                return true;
            }
            if (var->key && strcmp(var->key, "vb_vr") == 0) {
                var->value = "disabled";
                return true;
            }
            if (var->key && strcmp(var->key, "vb_cpu_emulation") == 0) {
                var->value = "fast";
                return true;
            }
        }
        return false;
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
        if (!data) return false;
        *(bool *)data = false;
        return true;
    case RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL:
    case RETRO_ENVIRONMENT_SET_GEOMETRY:
    case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
        return true;
    case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:
    case RETRO_ENVIRONMENT_GET_PERF_INTERFACE:
        return false;
    default:
        return false;
    }
}

static unsigned char font5x7(char c, int row)
{
    static const unsigned char digits[10][7] = {
        {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14},
        {14,17,1,2,4,8,31}, {30,1,1,14,1,1,30},
        {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
        {6,8,16,30,17,17,14}, {31,1,2,4,8,8,8},
        {14,17,17,14,17,17,14}, {14,17,17,15,1,2,12}
    };
    switch (c) {
    case '0'...'9': return digits[c-'0'][row];
    case 'F': { const unsigned char a[7]={31,16,16,30,16,16,16}; return a[row]; }
    case 'P': { const unsigned char a[7]={30,17,17,30,16,16,16}; return a[row]; }
    case 'S': { const unsigned char a[7]={15,16,16,14,1,1,30}; return a[row]; }
    case ':': { const unsigned char a[7]={0,4,4,0,4,4,0}; return a[row]; }
    default: return 0;
    }
}

static void draw_fps_overlay(unsigned int *dst)
{
    if (!g_fps_enabled) return;
    char label[16];
    snprintf(label, sizeof(label), "FPS:%u", g_fps_value);
    const unsigned int scale = 2;
    const unsigned int x0 = 8, y0 = 8;
    unsigned int text_w = (unsigned int)strlen(label) * 12 - 2;
    /* Pure black panel with Virtual Boy red text. */
    for (unsigned y = 0; y < 20; ++y)
        for (unsigned x = 0; x < text_w + 8; ++x)
            dst[(y0 + y) * 512 + x0 + x] = 0xFF000000u;
    unsigned int x = x0 + 4, y = y0 + 3;
    for (const char *p = label; *p; ++p) {
        for (int ry = 0; ry < 7; ++ry) {
            unsigned char bits = font5x7(*p, ry);
            for (int rx = 0; rx < 5; ++rx) {
                if (bits & (1u << (4 - rx))) {
                    for (unsigned sy = 0; sy < scale; ++sy)
                        for (unsigned sx = 0; sx < scale; ++sx)
                            dst[(y + ry * scale + sy) * 512 + x + rx * scale + sx] = 0xFF0000FFu;
                }
            }
        }
        x += 12;
    }
}

static void video_cb(const void *data, unsigned width, unsigned height, size_t pitch)
{
    if (!data || !width || !height || width > 1024 || height > 448)
        return;
    /* Count frames actually submitted by Beetle's video callback, not
       merely retro_run() iterations. This makes the overlay report video FPS. */
    if (g_fps_enabled) {
        ++g_fps_frames;
        unsigned long long now = sceKernelGetSystemTimeWide();
        unsigned long long elapsed = now - g_fps_time;
        if (elapsed >= 250000ULL) {
            g_fps_value = (unsigned int)((g_fps_frames * 1000000ULL) / elapsed);
            g_fps_frames = 0;
            g_fps_time = now;
        }
    }
    int frame_index = g_video_frame_counter++;
    if (g_frameskip_level > 0 && (frame_index % (g_frameskip_level + 1)) != 0)
        return;

    unsigned int out_w = width;
    unsigned int out_h = height;
    if (out_w > 480) { out_h = (unsigned long long)out_h * 480 / out_w; out_w = 480; }
    if (out_h > 272) { out_w = (unsigned long long)out_w * 272 / out_h; out_h = 272; }
    unsigned int xoff = (480 - out_w) / 2;
    unsigned int yoff = (272 - out_h) / 2;
    unsigned int *dst = g_framebuffer[g_draw_index];
    /* Both buffers are cleared at startup. The active image rectangle is fully
       overwritten below, so clearing the entire 512x272 buffer every frame
       only wastes memory bandwidth on the PSP. */
    const unsigned int x_step = (width << 16) / out_w;
    const unsigned int y_step = (height << 16) / out_h;

    for (unsigned y = 0; y < out_h; ++y) {
        unsigned sy = (y * y_step) >> 16;
        const unsigned char *row = (const unsigned char *)data + sy * pitch;
        unsigned int x_accum = 0;
        for (unsigned x = 0; x < out_w; ++x, x_accum += x_step) {
            unsigned sx = x_accum >> 16;
            if (g_swap_display && width >= 2) sx = (sx < width / 2) ? sx + width / 2 : sx - width / 2;
            unsigned int r, g, b;
            if (g_pixel_format == RETRO_PIXEL_FORMAT_XRGB8888) {
                unsigned int p = ((const unsigned int *)row)[sx];
                r = (p >> 16) & 255; g = (p >> 8) & 255; b = p & 255;
            } else if (g_pixel_format == RETRO_PIXEL_FORMAT_RGB565) {
                unsigned short p = ((const unsigned short *)row)[sx];
                unsigned rv = (p >> 11) & 31, gv = (p >> 5) & 63, bv = p & 31;
                r = (rv << 3) | (rv >> 2);
                g = (gv << 2) | (gv >> 4);
                b = (bv << 3) | (bv >> 2);
            } else {
                unsigned short p = ((const unsigned short *)row)[sx];
                unsigned rv = (p >> 10) & 31, gv = (p >> 5) & 31, bv = p & 31;
                r = (rv << 3) | (rv >> 2);
                g = (gv << 3) | (gv >> 2);
                b = (bv << 3) | (bv >> 2);
            }
            /* PSP 8888 framebuffer stores ABGR in the word: red is the low byte. */
            dst[(y + yoff) * 512 + x + xoff] = 0xFF000000u | (b << 16) | (g << 8) | r;
        }
    }
    draw_fps_overlay(dst);
    if (g_state_feedback && sceKernelGetSystemTimeWide() < g_state_feedback_until) {
        unsigned int color = g_state_feedback == 1 ? 0xFF00FF00u : (g_state_feedback == 2 ? 0xFF0000FFu : 0xFFFFFFFFu);
        for (unsigned yy = 0; yy < 4; ++yy)
            for (unsigned xx = 8; xx < 8 + (unsigned)(g_save_slot + 1) * 24; ++xx)
                dst[(yy + 2) * 512 + xx] = color;
    }
    g_frame_ready = true;
}

static int16_t g_audio_chunk[2048 * 2];
static size_t audio_batch_cb(const int16_t *data, size_t frames)
{
    if (!data || !frames || !g_audio_enabled || g_audio_channel == 0xFFFFFFFFu) return frames;
    size_t consumed = frames;
    while (frames) {
        unsigned n = frames > 2048 ? 2048 : (unsigned)frames;
        memcpy(g_audio_chunk, data, n * 2 * sizeof(int16_t));
        if (n < 2048) memset(g_audio_chunk + n * 2, 0, (2048 - n) * 2 * sizeof(int16_t));
        sceAudioOutputPannedBlocking(g_audio_channel, PSP_AUDIO_VOLUME_MAX, PSP_AUDIO_VOLUME_MAX, g_audio_chunk);
        data += n * 2;
        frames -= n;
    }
    return consumed;
}

static void audio_cb(int16_t left, int16_t right)
{
    int16_t pair[2] = { left, right };
    audio_batch_cb(pair, 1);
}

static void input_poll_cb(void)
{
    SceCtrlData pad;
    sceCtrlReadBufferPositive(&pad, 1);
    g_pad = g_suppress_input ? 0 : pad.Buttons;
}

static void state_path(char *out, size_t cap)
{
    const char *base = strrchr(g_rom_path, '/');
    base = base ? base + 1 : g_rom_path;
    char name[96]; size_t n = 0;
    while (*base && *base != '.' && n + 1 < sizeof(name)) {
        char c = *base++;
        name[n++] = ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_') ? c : '_';
    }
    if (!n) { memcpy(name, "game", 5); n = 4; } else name[n] = 0;
    snprintf(out, cap, "ms0:/VBPSP_STATES/%s.slot%d", name, g_save_slot + 1);
}

static bool save_state_now()
{
    size_t size = retro_serialize_size();
    if (!size || size > 16 * 1024 * 1024) return false;
    unsigned char *data = (unsigned char *)malloc(size);
    if (!data) return false;
    bool ok = retro_serialize(data, size);
    if (ok) {
        sceIoMkdir("ms0:/VBPSP_STATES", 0777);
        char path[256]; state_path(path, sizeof(path));
        SceUID fd = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
        if (fd < 0) ok = false;
        else { int written = sceIoWrite(fd, data, size); sceIoClose(fd); ok = written == (int)size; }
    }
    free(data); return ok;
}

static bool load_state_now()
{
    size_t size = retro_serialize_size();
    if (!size || size > 16 * 1024 * 1024) return false;
    char path[256]; state_path(path, sizeof(path));
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd < 0) return false;
    SceOff file_size = sceIoLseek(fd, 0, PSP_SEEK_END);
    sceIoLseek(fd, 0, PSP_SEEK_SET);
    if (file_size != (SceOff)size) { sceIoClose(fd); return false; }
    unsigned char *data = (unsigned char *)malloc(size);
    if (!data) { sceIoClose(fd); return false; }
    int got = sceIoRead(fd, data, size); sceIoClose(fd);
    bool ok = got == (int)size && retro_unserialize(data, size);
    free(data); return ok;
}

static unsigned int g_button_mapping[10] = { PSP_CTRL_CROSS, PSP_CTRL_CIRCLE, PSP_CTRL_START, PSP_CTRL_SELECT, PSP_CTRL_UP, PSP_CTRL_DOWN, PSP_CTRL_LEFT, PSP_CTRL_RIGHT, PSP_CTRL_LTRIGGER, PSP_CTRL_RTRIGGER };
void vb_set_button_mapping(const unsigned int *mapping)
{
    if (mapping) memcpy(g_button_mapping, mapping, sizeof(g_button_mapping));
}
static int16_t input_state_cb(unsigned port, unsigned device, unsigned index, unsigned id)
{
    if (port != 0 || device != RETRO_DEVICE_JOYPAD || index != 0) return 0;
    static const unsigned char ids[10] = { RETRO_DEVICE_ID_JOYPAD_A, RETRO_DEVICE_ID_JOYPAD_B, RETRO_DEVICE_ID_JOYPAD_START, RETRO_DEVICE_ID_JOYPAD_SELECT, RETRO_DEVICE_ID_JOYPAD_UP, RETRO_DEVICE_ID_JOYPAD_DOWN, RETRO_DEVICE_ID_JOYPAD_LEFT, RETRO_DEVICE_ID_JOYPAD_RIGHT, RETRO_DEVICE_ID_JOYPAD_L, RETRO_DEVICE_ID_JOYPAD_R };
    for (int i=0; i<10; ++i) if (id == ids[i]) return (g_pad & g_button_mapping[i]) ? 1 : 0;
    return 0;
}

bool vb_load_rom(const char *path)
{
    if (g_rom) { free(g_rom); g_rom = 0; g_rom_size = 0; }
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd < 0) return false;
    SceOff size = sceIoLseek(fd, 0, PSP_SEEK_END);
    sceIoLseek(fd, 0, PSP_SEEK_SET);
    if (size < 256 || size > 0x01000000 || (size & (size - 1))) {
        sceIoClose(fd); return false;
    }
    g_rom = (unsigned char *)malloc((size_t)size);
    if (!g_rom) { sceIoClose(fd); return false; }
    int got = sceIoRead(fd, g_rom, (unsigned int)size);
    sceIoClose(fd);
    if (got != size) { free(g_rom); g_rom = 0; return false; }
    g_rom_size = (unsigned int)size;
    strncpy(g_rom_path, path, sizeof(g_rom_path) - 1); g_rom_path[sizeof(g_rom_path) - 1] = 0;
    return true;
}

void vb_set_audio_enabled(bool enabled) { g_audio_enabled = enabled; }

void vb_set_3d_mode(int mode)
{
    g_3d_mode = mode < 0 ? 0 : (mode > 5 ? 5 : mode);
}

static void wait_release(void)
{
    SceCtrlData release_pad;
    do {
        sceCtrlReadBufferPositive(&release_pad, 1);
        if (release_pad.Buttons) sceKernelDelayThread(10000);
    } while (release_pad.Buttons);
}

void vb_run(int frameskip, bool swap_display, bool fps_counter)
{
    g_frameskip_level = frameskip < 0 ? 0 : (frameskip > 3 ? 3 : frameskip);
    g_video_frame_counter = 0;
    g_swap_display = swap_display;
    g_fps_enabled = fps_counter;
    g_fps_value = 0;
    g_fps_frames = 0;
    g_fps_time = sceKernelGetSystemTimeWide();
    if (!g_rom || !g_rom_size) return;

    pspDebugScreenClear();
    pspDebugScreenPrintf("Starting Beetle VB...\n");
    sceDisplaySetMode(0, 480, 272);
    g_draw_index = 0;
    g_frame_ready = false;
    memset(g_framebuffer, 0, sizeof(g_framebuffer));
    sceDisplaySetFrameBuf(g_framebuffer[1], 512, PSP_DISPLAY_PIXEL_FORMAT_8888, PSP_DISPLAY_SETBUF_IMMEDIATE);

    retro_set_environment(environment_cb);
    retro_set_video_refresh(video_cb);
    retro_set_audio_sample(audio_cb);
    retro_set_audio_sample_batch(audio_batch_cb);
    retro_set_input_poll(input_poll_cb);
    retro_set_input_state(input_state_cb);
    retro_init();
    pspDebugScreenPrintf("Beetle initialized. Loading ROM...\\n");
    sceDisplayWaitVblankStart();

    struct retro_game_info game;
    memset(&game, 0, sizeof(game));
    game.data = g_rom;
    game.size = g_rom_size;
    bool loaded = retro_load_game(&game);
    if (!loaded) {
        pspDebugScreenPrintf("Beetle VB could not load this ROM.\nPress O to return.");
        SceCtrlData p;
        do { sceCtrlReadBufferPositive(&p, 1); sceKernelDelayThread(16000); } while (!(p.Buttons & PSP_CTRL_CIRCLE));
        retro_deinit();
        return;
    }

    pspDebugScreenPrintf("ROM loaded. Starting emulation...\\n");
    sceDisplayWaitVblankStart();
    if (g_audio_enabled) g_audio_channel = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, 2048, PSP_AUDIO_FORMAT_STEREO);
    SceCtrlData pad;
    bool running = true;
    int pause_selection = 0;
    const char *pause_items[] = { "Resume", "Save state", "Load state", "Save slot", "Audio output", "Benchmark overlay", "Exit game" };
    while (running) {
        input_poll_cb();
        unsigned int raw = g_pad;
        g_suppress_input = false;
        if (raw & PSP_CTRL_SELECT) {
            /* SELECT is a toggle, not a held pause condition. Drain the
               button press before reading pause-menu navigation so the
               opening press cannot immediately close the menu again. */
            g_pad = 0;
            wait_release();
            sceDisplayWaitVblankStart();
            pspDebugScreenInit();
            bool paused = true;
            while (paused) {
                pspDebugScreenSetBackColor(0xFF080808);
                pspDebugScreenSetTextColor(0xFFEEEEEE);
                pspDebugScreenClear();
                pspDebugScreenSetXY(8, 3); pspDebugScreenSetTextColor(0xFF3030FF);
                pspDebugScreenPrintf("VBPSP  PAUSE MENU");
                pspDebugScreenSetTextColor(0xFFAAAAAA); pspDebugScreenSetXY(8, 5);
                pspDebugScreenPrintf("Slot %d/3     Audio: %s     Benchmark: %s", g_save_slot + 1, g_audio_enabled ? "ON" : "OFF", g_fps_enabled ? "ON" : "OFF");
                for (int i = 0; i < 7; ++i) {
                    pspDebugScreenSetXY(10, 8 + i * 2);
                    pspDebugScreenSetTextColor(i == pause_selection ? 0xFF3030FF : 0xFFEEEEEE);
                    pspDebugScreenPrintf("%c %s", i == pause_selection ? '>' : ' ', pause_items[i]);
                    if (i == 3) pspDebugScreenPrintf(": %d", g_save_slot + 1);
                    if (i == 4) pspDebugScreenPrintf(": %s", g_audio_enabled ? "ON" : "OFF");
                    if (i == 5) pspDebugScreenPrintf(": %s", g_fps_enabled ? "ON" : "OFF");
                }
                pspDebugScreenSetTextColor(0xFF888888); pspDebugScreenSetXY(8, 24);
                pspDebugScreenPrintf("D-pad: move   X/Start: choose   O/Select: resume");
                sceCtrlReadBufferPositive(&pad, 1);
                if (pad.Buttons & PSP_CTRL_UP) { pause_selection = (pause_selection + 6) % 7; wait_release(); }
                else if (pad.Buttons & PSP_CTRL_DOWN) { pause_selection = (pause_selection + 1) % 7; wait_release(); }
                else if (pad.Buttons & (PSP_CTRL_CIRCLE | PSP_CTRL_SELECT)) { wait_release(); paused = false; }
                else if (pad.Buttons & (PSP_CTRL_CROSS | PSP_CTRL_START)) {
                    wait_release();
                    if (pause_selection == 0) paused = false;
                    else if (pause_selection == 1) {
                        bool ok = save_state_now();
                        pspDebugScreenSetXY(8, 22); pspDebugScreenPrintf(ok ? "State saved." : "Save failed.");
                        sceKernelDelayThread(500000);
                    } else if (pause_selection == 2) {
                        bool ok = load_state_now();
                        pspDebugScreenSetXY(8, 22); pspDebugScreenPrintf(ok ? "State loaded." : "Load failed / empty slot.");
                        sceKernelDelayThread(500000);
                    } else if (pause_selection == 3) g_save_slot = (g_save_slot + 1) % 3;
                    else if (pause_selection == 4) {
                        g_audio_enabled = !g_audio_enabled;
                        if (g_audio_enabled && g_audio_channel == 0xFFFFFFFFu)
                            g_audio_channel = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, 2048, PSP_AUDIO_FORMAT_STEREO);
                        else if (!g_audio_enabled && g_audio_channel != 0xFFFFFFFFu) {
                            sceAudioChRelease(g_audio_channel);
                            g_audio_channel = 0xFFFFFFFFu;
                        }
                    }
                    else if (pause_selection == 5) { g_fps_enabled = !g_fps_enabled; g_fps_value = 0; g_fps_frames = 0; g_fps_time = sceKernelGetSystemTimeWide(); }
                    else if (pause_selection == 6) { running = false; paused = false; }
                }
                sceKernelDelayThread(16000);
            }
            wait_release();
            if (running) {
                sceDisplaySetFrameBuf(g_framebuffer[g_draw_index ^ 1], 512, PSP_DISPLAY_PIXEL_FORMAT_8888, PSP_DISPLAY_SETBUF_IMMEDIATE);
                g_pad = 0;
            }
        } else {
            retro_run();
            if (g_frame_ready) {
                sceDisplaySetFrameBuf(g_framebuffer[g_draw_index], 512,
                                      PSP_DISPLAY_PIXEL_FORMAT_8888, PSP_DISPLAY_SETBUF_NEXTFRAME);
                sceDisplayWaitVblankStart();
                g_draw_index ^= 1;
                g_frame_ready = false;
            } else {
                sceDisplayWaitVblankStart();
            }
        }
    }

    retro_unload_game();
    retro_deinit();
    pspDebugScreenInit();
    if (g_audio_channel != 0xFFFFFFFFu) {
        sceAudioChRelease(g_audio_channel);
        g_audio_channel = 0xFFFFFFFFu;
    }
}
