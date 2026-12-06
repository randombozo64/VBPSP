
TARGET = VBPSP

OBJS = src/main.o \
       src/rom_browser.o \
       src/vb_core.o \
       src/vb_cpu.o

INCDIR =

CFLAGS = -O2 -G0 -Wall -Wextra -std=c++11
CXXFLAGS = $(CFLAGS)
ASFLAGS = $(CFLAGS)

LIBS = beetle-vb/mednafen_vb_libretro_psp1.a -lstdc++ -lpspdebug -lpspdisplay -lpspctrl -lpsppower -lpspge -lm -lz

BUILD_PRX = 1
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = Virtual Boy PSP

PSPSDK = $(shell psp-config --pspsdk-path)

include $(PSPSDK)/lib/build.mak
