#ifndef VB_CORE_H
#define VB_CORE_H
bool vb_load_rom(const char *path);
void vb_set_3d_mode(int mode);
void vb_run(int frameskip, bool swap_display, bool fps_counter);
#endif
