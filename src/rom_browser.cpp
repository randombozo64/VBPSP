#include "rom_browser.h"
#include <pspkernel.h>
#include <pspdebug.h>
#include <pspctrl.h>
#include <pspiofilemgr.h>
#include <cstdio>
#include <cstring>
#include <strings.h>  // strcasecmp

#ifndef FIO_ATTR_DIRECTORY
#define FIO_ATTR_DIRECTORY 0x10
#endif

struct Entry { char name[128]; bool dir; };
static Entry entries[256];
static const char *LAST_DIR_FILE = "ms0:/VBPSP_LASTDIR.TXT";

static void save_last_directory(const char *path)
{
    SceUID fd = sceIoOpen(LAST_DIR_FILE, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd >= 0) {
        sceIoWrite(fd, path, (unsigned int)strlen(path));
        sceIoClose(fd);
    }
}

static bool load_last_directory(char *path, unsigned int path_size)
{
    SceUID fd = sceIoOpen(LAST_DIR_FILE, PSP_O_RDONLY, 0);
    if (fd < 0) return false;
    int n = sceIoRead(fd, path, path_size - 1);
    sceIoClose(fd);
    if (n <= 0) return false;
    path[n] = 0;
    while (n > 5 && (path[n - 1] == '\\n' || path[n - 1] == '\\r' || path[n - 1] == ' ')) path[--n] = 0;
    if (n < 5 || strncmp(path, "ms0:/", 5) != 0) return false;
    if (path[n - 1] != '/' && n + 1 < (int)path_size) { path[n++] = '/'; path[n] = 0; }
    SceUID dir = sceIoDopen(path);
    if (dir < 0) return false;
    sceIoDclose(dir);
    return true;
}

bool browse_rom(char *out_path, unsigned int out_size)
{
    char current[256] = "ms0:/";
    load_last_directory(current, sizeof(current));
    int count = 0, cursor = 0;
    SceCtrlData pad;
    while (1) {
        count = 0;
        SceUID d = sceIoDopen(current);
        if (d >= 0) {
            SceIoDirent ent;
            memset(&ent, 0, sizeof(ent));
            while (count < 256 && sceIoDread(d, &ent) > 0) {
                if (!strcmp(ent.d_name, ".") || !strcmp(ent.d_name, "..")) continue;
                bool isdir = (ent.d_stat.st_attr & FIO_ATTR_DIRECTORY) != 0;
                bool isrom = false;
                const char *n = ent.d_name;
                size_t len = strlen(n);
                if (len >= 3) {
                    const char *ext = n + len - 3;
                    isrom = (!strcasecmp(ext, ".vb"));
                }
                if (len >= 5 && !strcasecmp(n + len - 5, ".vboy")) isrom = true;
                if (isdir || isrom) {
                    strncpy(entries[count].name, n, sizeof(entries[count].name)-1);
                    entries[count].dir = isdir;
                    ++count;
                }
                memset(&ent, 0, sizeof(ent));
            }
            sceIoDclose(d);
        }
        if (cursor >= count) cursor = count ? count-1 : 0;
        pspDebugScreenClear();
        pspDebugScreenSetBackColor(0xFF080808);
        pspDebugScreenSetTextColor(0xFF3030FF);
        pspDebugScreenSetXY(2,1); pspDebugScreenPrintf("SELECT VIRTUAL BOY ROM");
        pspDebugScreenSetTextColor(0xFFAAAAAA);
        pspDebugScreenSetXY(2,2); pspDebugScreenPrintf("%s", current);
        for (int i=0; i<count && i<20; ++i) {
            pspDebugScreenSetXY(3,4+i);
            pspDebugScreenSetTextColor(i==cursor ? 0xFF3030FF : 0xFFDDDDDD);
            pspDebugScreenPrintf("%c %s", i==cursor?'>':' ', entries[i].name);
        }
        pspDebugScreenSetXY(2,25); pspDebugScreenSetTextColor(0xFF777777);
        pspDebugScreenPrintf("X: open   O: back");
        sceCtrlReadBufferPositive(&pad, 1);
        if (pad.Buttons & PSP_CTRL_UP) { if(cursor>0)--cursor; sceKernelDelayThread(140000); }
        if (pad.Buttons & PSP_CTRL_DOWN) { if(cursor<count-1)++cursor; sceKernelDelayThread(140000); }
        if (pad.Buttons & PSP_CTRL_CIRCLE) {
            sceKernelDelayThread(180000);
            if (!strcmp(current, "ms0:/")) return false;
            size_t current_len = strlen(current);
            while (current_len > 5 && current[current_len - 1] == '/') current[--current_len] = 0;
            char *slash = strrchr(current, '/');
            if (slash && slash >= current + 4) {
                if (slash == current + 4) current[5] = 0;
                else slash[1] = 0;
            } else {
                strcpy(current, "ms0:/");
            }
            cursor=0;
        }
        if (pad.Buttons & PSP_CTRL_CROSS && count) {
            sceKernelDelayThread(180000);
            char next[512]; snprintf(next,sizeof(next),"%s%s",current,entries[cursor].name);
            if (entries[cursor].dir) {
                if (strlen(next)+1 < sizeof(current)) { strcat(next,"/"); strcpy(current,next); cursor=0; }
            } else {
                if (strlen(next)+1 <= out_size) { save_last_directory(current); strcpy(out_path,next); return true; }
            }
        }
        sceKernelDelayThread(16000);
    }
}
