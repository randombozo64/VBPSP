# NooDS-PSP build track

This branch, `ds-psp`, is the Nintendo DS emulator track for the PSP project. It is kept separate from the Virtual Boy work on `beetle-vb-port` and does not change `main`.

## Current implementation source

The current build pipeline fetches and builds [Xiro28/NooDS-PSP](https://github.com/Xiro28/NooDS-PSP), a PSP port of [NooDS](https://github.com/Hydr8gon/NooDS).

The upstream PSP port contains ARM7/ARM9 emulation, DS 2D graphics, and a software DS 3D geometry/rasterizer implementation. However, the upstream README still lists hardware 3D rendering, sound, and a finished GUI as TODO items. The PSP display backend currently draws the two 2D framebuffers; a complete, verified path for compositing DS 3D output into the displayed frame has not yet been established. Therefore this branch is an initial build/integration milestone, **not yet a claim of a playable DS emulator**.

## Build

GitHub Actions builds the upstream PSP port using PSPDEV/PSPSDK when code is pushed to this branch or when the workflow is run manually.

1. Open the repository's **Actions** tab.
2. Select **Build NooDS for PSP**.
3. Download the `NooDS-PSP-EBOOT` artifact from a successful run.
4. Copy `EBOOT.PBP` to `ms0:/PSP/GAME/NooDS/EBOOT.PBP`.

## BIOS and firmware

The upstream port's README requests ARM9 BIOS, ARM7 BIOS, and DS firmware files. Its direct-boot setting is enabled by default and the core has a direct-boot initialization path, but the constructor still attempts to load BIOS/firmware files for an NDS launch. Missing BIOS reads are silently skipped; firmware behavior and compatibility must be tested before claiming that commercial games boot without these files. This project does not distribute Nintendo BIOS or firmware.

## Next engineering milestones

- Get a reproducible PSPDEV build and fix any compile/link failures.
- Trace the DS 3D renderer output through the GPU/framebuffer path and display it correctly on PSP.
- Verify direct boot with homebrew that does not require proprietary BIOS/firmware.
- Add sound and improve performance after graphics correctness.
- Replace the unfinished ROM chooser with a usable GUI later.
