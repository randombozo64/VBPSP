#include "vb_core.h"
#include "vb_cpu.h"
#include <pspkernel.h>
#include <pspdebug.h>
#include <pspctrl.h>
#include <pspiofilemgr.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static VbBus bus;
static V810 cpu;
static unsigned char *rom_data=0;
static unsigned int rom_size=0;

bool vb_load_rom(const char *path) {
    if(rom_data) { free(rom_data); rom_data=0; }
    SceUID fd=sceIoOpen(path,PSP_O_RDONLY,0);
    if(fd<0) return false;
    SceOff sz=sceIoLseek(fd,0,PSP_SEEK_END);
    sceIoLseek(fd,0,PSP_SEEK_SET);
    if(sz<=0 || sz>0x01000000 || ((sz&(sz-1))!=0)) { sceIoClose(fd); return false; }
    rom_data=(unsigned char*)malloc((size_t)sz);
    if(!rom_data) { sceIoClose(fd); return false; }
    int got=sceIoRead(fd,rom_data,(unsigned int)sz); sceIoClose(fd);
    if(got!=sz) { free(rom_data); rom_data=0; return false; }
    rom_size=(unsigned int)sz;
    memset(&bus,0,sizeof(bus)); bus.rom=rom_data; bus.rom_size=rom_size;
    cpu.reset(&bus);
    return true;
}

void vb_run(int frameskip,bool swap_display) {
    (void)frameskip; (void)swap_display;
    SceCtrlData pad;
    pspDebugScreenClear();
    pspDebugScreenSetTextColor(0xFF3030FF);
    pspDebugScreenPrintf("VBPSP - NEW V810 CORE\n");
    pspDebugScreenSetTextColor(0xFFCCCCCC);
    pspDebugScreenPrintf("ROM: %u bytes\n",rom_size);
    pspDebugScreenPrintf("CPU interpreter active (integer subset).\n");
    pspDebugScreenPrintf("VIP compositor is not implemented yet.\n\n");
    pspDebugScreenPrintf("This build is a CPU-core development milestone,\nnot yet a playable commercial-game emulator.\n\n");
    pspDebugScreenPrintf("X: run 100k instructions   O: return\n");
    while(1) {
        sceCtrlReadBufferPositive(&pad,1);
        bus.pad=0;
        if(pad.Buttons&PSP_CTRL_UP) bus.pad|=0x0001;
        if(pad.Buttons&PSP_CTRL_DOWN) bus.pad|=0x0002;
        if(pad.Buttons&PSP_CTRL_LEFT) bus.pad|=0x0004;
        if(pad.Buttons&PSP_CTRL_RIGHT) bus.pad|=0x0008;
        if(pad.Buttons&PSP_CTRL_CROSS) bus.pad|=0x0010;
        if(pad.Buttons&PSP_CTRL_CIRCLE) bus.pad|=0x0020;
        if(pad.Buttons&PSP_CTRL_START) bus.pad|=0x0400;
        if(pad.Buttons&PSP_CTRL_SELECT) bus.pad|=0x0800;
        if(pad.Buttons&PSP_CTRL_CROSS) {
            cpu.run(100000);
            pspDebugScreenSetXY(0,14);
            pspDebugScreenPrintf("PC=%08X  cycles=%llu  halted=%d      ",(unsigned)cpu.pc,(unsigned long long)cpu.cycles,cpu.halted?1:0);
            pspDebugScreenSetXY(0,15);
            pspDebugScreenPrintf("r1=%08X r2=%08X r3=%08X             ",(unsigned)cpu.r[1],(unsigned)cpu.r[2],(unsigned)cpu.r[3]);
            sceKernelDelayThread(180000);
        }
        if(pad.Buttons&PSP_CTRL_CIRCLE) break;
        sceKernelDelayThread(16000);
    }
}
