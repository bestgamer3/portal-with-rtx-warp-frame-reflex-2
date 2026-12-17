# Building and testing

## Existing compatible installation

The stable launcher requires the exact installed Alpha48 native renderer.
The receipts are created by the previous guarded build/install workflow and
must not be fabricated. The exported Python launchers differ from the original
only in replacing machine-specific default paths with portable defaults;
explicit paths remain supported:

```bat
python PortalRTX_Alpha50\alpha50.py --check --base "C:\path\to\PortalRTX_Alpha34" --game "C:\path\to\PortalRTX" --alpha48 "C:\path\to\PortalRTX_Alpha48"
```

Use Python 3 on Windows. The original binaries and installer journals must
come from the original local installation. No automatic copy into the game
is performed by these launchers.

## Native development

Upstream: https://github.com/NVIDIAGameWorks/dxvk-remix

Obtain a compatible RTX Remix source checkout and its dependencies from their
authorized providers. Follow upstream build instructions. Windows, MSVC x64,
the Vulkan SDK and the matching configured Meson/Ninja build were used by the
historic project kits. The exact upstream Git commit for the local renderer
snapshot is not present in the supplied files; do not assume current main
is compatible. Inspect the overlay against your checked-out revision, preserving
copyright notices and integration changes. Use a separate branch with backups.
The export is not a verified clean build and no installer for a fresh checkout
is claimed.

The overlay contains the Alpha48 renderer include and Alpha34 presentation
integration, other custom helper headers and selected integration files from
the local snapshot, and the Alpha17 repaired Test07 and rotation GPU/math
helpers. SOURCE_PROVENANCE.json records origins and checksums. The older
helper snapshots may require reconciliation against the actual working checkout.
Do not overwrite an existing working installation with the entire overlay.

Mouse helper: compile from its own folder in an x64 MSVC developer prompt:

```bat
cl /nologo /std:c++17 /O2 /EHsc /MT /W3 /DUNICODE /D_UNICODE /I. /FeAlpha25Mouse.exe alpha25_mouse.cpp /link user32.lib /SUBSYSTEM:CONSOLE
```

Verify resulting executable compatibility before using it. A locally rebuilt
helper will not necessarily match the historical binary hash.

## GLSL / SPIR-V

Both Alpha50 and Alpha51 ship identical .comp and .spv files. The original
SPIR-V hashes are pinned by the launchers. Recompile into a scratch directory
using a Vulkan 1.1 target and optimization, e.g. with the Vulkan SDK:

```sh
glslc --target-env=vulkan1.1 -O -fshader-stage=compute alpha50.comp -o alpha50.spv
```

Alternatively use tools/compile_shader.py on a copied source file with
libshaderc available on Linux. Different compiler versions may produce
different SPIR-V bytes. Keep the pinned known-good shader unchanged; test
locally regenerated shaders separately and update validation explicitly after
auditing the output. Do not bypass checks silently.

## Offline tests (Linux)

Install Python 3, numpy, Mesa software OpenGL/EGL libraries, then run from
the repository root:

```sh
python tests/test_coverage.py
python -m py_compile PortalRTX_Alpha50/alpha50.py PortalRTX_Alpha51/alpha51.py
```

The coverage test runs the actual GLSL computational body on Mesa through
OpenGL; it does not test Vulkan presentation, true monitor scanout, frame
generation integration, input latency or RTX 2060 performance. Native Windows
build and fresh installation have not been verified from this export.
