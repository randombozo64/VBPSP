VBPSP GitHub Actions build
==========================

This project includes .github/workflows/build.yml. GitHub's Ubuntu runner
will download the official PSPDEV toolchain, run `make`, and upload EBOOT.PBP
as an Actions artifact if the build succeeds.

Minimal steps:
1. Sign in to GitHub (or create a free account).
2. Create a new repository. A public repository is simplest.
3. Upload the contents of this ZIP to the repository root (not the ZIP file
   itself). The .github folder must be included.
4. Open the repository's Actions tab. If prompted, enable Actions.
5. The workflow starts automatically after a push to main/master. Or select
   "Build VBPSP for PSP" and press "Run workflow".
6. Open the completed workflow run, scroll to Artifacts, and download
   VBPSP-EBOOT. Extract EBOOT.PBP and copy it to
   PSP/GAME/VBPSP/EBOOT.PBP on the PSP memory stick.

Important: A successful compile only proves that this current development
scaffold builds. It is NOT yet a playable Virtual Boy emulator: the VIP video
renderer, hardware timing/interrupts, sound, and other systems are incomplete.
