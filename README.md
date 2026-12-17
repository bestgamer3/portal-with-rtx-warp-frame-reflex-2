# Portal RTX Frame Warp — community experiment

Unofficial source distribution for a late camera reprojection experiment in
Portal with RTX (RTX Remix / Vulkan). Not an official NVIDIA Reflex 2 SDK
implementation, an NVIDIA product, or an endorsement by NVIDIA or Valve.

**Stable reference: Alpha50.** The project tester reported no visible tearing
in their Alpha50 test on an RTX 2060. This is one user report, not a guarantee
for every scene, game version, GPU, display or configuration. Alpha51 is an
unverified timing experiment on the identical compiled Alpha50 shader.

## Repository contents

| Directory | Contents |
| --- | --- |
| `renderer-overlay/` | Selected native C++ and header files, including Vulkan presentation, FG integration, HUD, read-only camera access and Alpha48 menu guard |
| `mouse-helper/` | Windows foreground-only relative mouse input helper source |
| `PortalRTX_Alpha50/` | Stable shader source, generated SPIR-V, launcher source, startup and test notes |
| `PortalRTX_Alpha51/` | Experimental timing launchers, same shader source and SPIR-V |
| `tests/` | Reproducible software-rendered coverage tests and previous-shader fixture |
| `tools/` | Offline shader compilation utility |

The C++ directory is a curated source overlay reconstructed from local source
snapshots and historical patch kits. It is **not** a fresh-build verified
complete renderer fork. No upstream checkout, game assets, game binaries,
proprietary SDK packages, DLLs, EXEs, logs, credentials or installed machine
receipts are distributed. The two generated SPIR-V assets are compiled
project-authored shader code and are included specifically for reproducibility.

## What the experiment does

Alpha50 uses a single camera-wide projective mapping with bounded source
coverage instead of stretching local edges or blending two scene positions.
It limits correction on larger turns, which trades some apparent input
responsiveness for scene stability. It does not generate new scene geometry.
Prediction uses validated recent relative mouse reports where available.
Alpha48's menu guard starts Warp OFF so the menu remains at stock FOV.
The project keeps FIFO presentation and existing frame-generation integration.

## Running

These launchers are **updates for the previously installed Alpha48 renderer**
and require its original Alpha34 build receipt, helper executable, Alpha48
installation journal and compatible purchased game. They intentionally reject
modified software or a different game build. For fresh source integration see
[BUILDING.md](BUILDING.md). The included source alone is not a fresh installer.

Use `PortalRTX_Alpha50/LAUNCH_ALPHA50.cmd` first. Select your local paths when
prompted. Start a game, press F8 in gameplay, and compare at identical settings.
The diagnostic launcher deliberately uses identity projection (no visual
mouse correction) for troubleshooting. Logs are saved locally on exit; review
them before sharing. For a software-cursor menu turn Warp off manually.

| Profile | Prediction lead | Minimum wake lead |
| --- | ---: | ---: |
| Alpha50 / Alpha51 baseline | 2600 us | 1400 us |
| Alpha51 predict | 3200 us | 1400 us |
| Alpha51 late wake | 2600 us | 1200 us |

Higher prediction may overshoot and later wake may miss GPU deadlines.
Neither demonstrates actual input-to-photon improvement without measurements.
For rollback, close the game and run the original Alpha50 launcher.

## Verification

Alpha50 previously passed 219 synthetic projection cases with bounded
coordinates and positive sampled Jacobians. It has not undergone independent
Windows gameplay qualification. See the Alpha50 test report and
[BUILDING.md](BUILDING.md) for test commands and scope. Alpha51 uses the exact
same shader but changes timing parameters; its gameplay is not validated here.

## Attribution and licensing

See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). This export keeps upstream
copyright notices and identifies altered source. The project owner should
choose a license for their own contributions before public release. No blanket
license is asserted over third-party components or game assets.
