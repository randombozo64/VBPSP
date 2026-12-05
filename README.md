# VBPSP — new V810 core milestone

This revision adds a from-scratch C++ V810 interpreter and Virtual Boy address-bus scaffold. It is **not yet a playable emulator**.

Implemented:
- 27-bit address bus with VIP/VSU/hardware/WRAM/cart-RAM/cart-ROM regions and mirrored reset-vector ROM reads
- V810 register state, reset vector, PSW flags and core integer instructions
- Register ALU, shifts, branches, JR/JAL, immediate ALU, loads/stores, basic system registers, HALT/TRAP handling
- ROM loading and basic gamepad mapping in the PSP wrapper

Not implemented:
- VIP world/background/affine/object compositor, display timing and interrupts
- VSU sound, timer/interrupt controller, link port, cartridge save hardware
- V810 bit-string and floating-point extensions, complete exception semantics, cycle-accurate timing
- PSP framebuffer renderer / game display

Consequently this is a real CPU-core development step, but commercial games will not yet boot/render correctly. The PSP wrapper currently has a small instruction-run diagnostic, not gameplay.

## Build
Install PSPSDK/PSPDEV, then run `make` from this directory. Output target: `EBOOT.PBP`.
Copy to `ms0:/PSP/GAME/VBPSP/EBOOT.PBP`.

## Notes
- CPU interpreter is new code; verify against V810 test ROMs before relying on it.
- Current ROM loader requires power-of-two ROM sizes up to 16 MiB.
- No claim of 20 FPS is made. Rendering and VIP timing are the major next milestones.
