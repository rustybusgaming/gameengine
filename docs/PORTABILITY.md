# Platform support and the compatibility layer

## Where things stand

Nexus was originally written directly against the Windows SDK: DirectXMath for
all vector and matrix maths, Direct3D 11 for rendering, DirectInput for input,
XAudio2 for sound, and Win32 for windowing. Those dependencies reached into
almost every header, so nothing outside Windows compiled at all.

That is no longer the case. The split now looks like this:

| Component | Windows | Linux / macOS |
|---|---|---|
| Engine headers (`include/`) | ✅ | ✅ |
| Math (`XMFLOAT3`, `XMMATRIX`, …) | ✅ SDK DirectXMath | ✅ `compat/win32/DirectXMath.h` |
| Core library `NexusCore` | ✅ | ✅ |
| ECS, components, systems | ✅ | ✅ |
| Platform layer (timing, filesystem, memory) | ✅ | ✅ |
| Scripting (Lua, Python) | ✅ | ✅ |
| Asset importers and `NexusAssetConverter` | ✅ | ✅ |
| Test suite | ✅ | ✅ |
| RHI: Vulkan backend | ✅ | ✅ (needs SDL2) |
| RHI: OpenGL backend | ✅ | ✅ (needs SDL2 + GLAD) |
| RHI: Direct3D 9 / 10 / 11 | ✅ | ❌ Windows-only by nature |
| Window | ✅ Win32 | ✅ SDL2 |
| Renderer (`GraphicsDevice`) | ✅ Direct3D 11 | ✅ OpenGL 3.3 core |
| On-screen text (`TextRenderer`) | ⚠️ draws nothing yet | ✅ OpenGL + `stb_easy_font` |
| Input (`InputManager`) | ✅ Win32 | ✅ SDL2, incl. wheel and controllers |
| Editor UI (`EngineUI`, ImGui) | ✅ Win32 + D3D11 backends | ✅ SDL2 + OpenGL3 backends |
| Physics, AI, animation, particles | ✅ | ✅ |
| Audio (`AudioSystem`) | ✅ XAudio2 | ❌ engine runs silent; see below |
| Motion control (Kinect, XInput) | ✅ | ❌ not available; see below |
| Deferred lighting (`LightingEngine`) | ✅ Direct3D 11 | ❌ renderer's built-in light instead |
| Texture / mesh loading from files | ✅ Direct3D 11 | ❌ loads fail and are reported |
| `NexusEngine` executable | ✅ | ✅ with SDL2 |

## The compatibility layer: `compat/win32/`

Added to the include path **only on non-Windows builds**. Windows keeps using
the real Windows SDK, unchanged.

### `DirectXMath.h`

A scalar, dependency-free implementation of the DirectXMath subset the engine
uses. It reproduces the original *conventions* exactly, because that is what
determines whether the renderer produces a correct image:

- Row-major storage, **row-vector** convention — a point transforms as
  `v' = v * M`, so translation lives in the fourth **row**.
- `XMMatrixMultiply(A, B)` means "apply A, then B".
- Left-handed projections, with Direct3D's `z ∈ [0, 1]` clip range.
- `XMQuaternionMultiply(q1, q2)` means "q1 then q2" — the reverse of the usual
  Hamilton product, matching the SDK.

`tests/MathTests.cpp` asserts every one of these directly. On Windows that file
compiles against the real SDK header, which makes it a conformance test of the
portable version against the original rather than a test of it against itself.

Two deliberate differences from the SDK, both strictly safer:

- Storage types (`XMFLOAT3` and friends) zero-initialise by default instead of
  leaving members uninitialised.
- Normalising a zero-length vector returns the zero vector rather than
  propagating `NaN` or infinity through the rest of the frame.

### `Windows.h` and the DirectX headers

`Windows.h` supplies the Win32 **typedefs** the engine's declarations use —
`HWND`, `HRESULT`, `DWORD`, `LARGE_INTEGER`, the `VK_*` key codes — with the
same sizes and values as the SDK.

It deliberately declares **no Win32 functions**. Anything that genuinely needs
the Windows API belongs behind `#ifdef _WIN32` or in a platform backend, and
leaving the functions undeclared keeps that boundary honest: a stray
`CreateWindowEx` call fails to compile rather than failing mysteriously at link
time.

`d3d11.h`, `d3d12.h`, `dxgi.h`, `dinput.h`, `dsound.h`, `xaudio2.h`, `xinput.h`
and friends are **declaration-only**. The COM interfaces are forward-declared
but never defined, so a pointer to one can be stored and passed — which is all
the engine's headers need — while any attempt to actually *call* a Direct3D
method off Windows is a compile error.

## How the engine runs on each platform

`Engine` itself is one portable source file. It talks to its subsystems
through the same class declarations everywhere; each platform supplies the
implementations, selected by `src/CMakeLists.txt`:

- **Windows** builds `NEXUS_WINDOWS_ONLY_SOURCES`: Direct3D 11, XAudio2, the
  Kinect SDK and Win32.
- **Linux and macOS with SDL2** build `NEXUS_PORTABLE_RUNTIME_SOURCES`: an SDL2
  window (in `Platform.cpp`), an OpenGL 3.3 core renderer, SDL2 input, and ImGui
  on its SDL2/OpenGL3 backends. This is the *portable runtime*, and CMake
  reports whether it is on.
- **Linux and macOS without SDL2** have no window to run in, so there is no
  engine executable. `NexusEngineCoreCompileCheck` still compiles `Engine.cpp`
  and its dependants so they cannot rot.

The window belongs to the platform layer, not the engine:
`Platform::CreateGameWindow` / `ProcessMessages` own the Win32 window class and
message loop, or the SDL window and event pump. That is what lets `Engine.cpp`
be identical everywhere.

### What the portable runtime does not have

Some subsystems are built on Windows-only SDKs with no portable equivalent in
the repository. Off Windows they are `_Null` stand-ins, and the engine treats
each one as optional — it logs why, and runs without it:

| Subsystem | Why | Off Windows |
|---|---|---|
| `AudioSystem` | XAudio2 / X3DAudio | Engine runs silent |
| `MotionControlSystem` | Kinect SDK, XInput | Not available |
| `LightingEngine` | Direct3D 11 deferred pipeline | The renderer's own directional light, the same one the Direct3D primitive shader uses. `Engine` never calls past `Initialize()` on any platform. |
| `Texture`, `Mesh` | Direct3D 11 resources | Loads fail at runtime, and `ResourceManager` reports them |

The `_Null` files define only each class's lifecycle. Calling anything else —
`AudioSystem::PlaySound`, say — off Windows is a **link error**, not a function
that quietly does nothing, so nothing comes to depend on audio there by
accident. `Texture` and `Mesh` are the exception, and deliberately: a load can
always fail (a missing file), callers already handle that, so failing at
runtime asks nothing new of them.

The OpenGL renderer implements the frame, camera and primitive-drawing calls
the engine makes. It does not provide the Direct3D resource loaders, which
return `ID3D11Texture2D*`, or the post-processing passes; those are link errors
too.

The longer-term route to a single renderer is the RHI under `include/RHI/` and
`src/rhi/`, which has Vulkan and OpenGL backends. Its OpenGL backend needs GLAD,
which the repository does not actually vendor (`thirdparty/glad` holds only a
README); the portable runtime's renderer avoids that by resolving GL entry
points through `SDL_GL_GetProcAddress`.

## Guarding against regression

Five things keep this from quietly reverting:

1. **The test suite** (`ctest --test-dir build --output-on-failure`) runs on
   Windows, Linux and macOS in CI, and covers the math conventions, the ECS, the
   platform layer and the Valve asset parser.

2. **The header self-containment check** compiles every public header as the
   first include in its own translation unit. This catches the exact class of
   bug that made the engine Windows-only: a header that happens to compile
   because some *other* header included `<algorithm>` or `<d3d11.h>` first, and
   breaks the moment include order or platform changes. Two headers are skipped
   because they need third-party SDKs this repository does not ship
   (`PhysXEngine.h` needs PhysX; `AdvancedPhysicsEngine.h` needs Bullet); both
   now fail with an explicit `#error` naming the missing dependency.

3. **The combined-header check** compiles every public header into a *single*
   translation unit. Compiling headers one at a time cannot see a conflict
   *between* two of them, which is its own bug class: `Nexus::AudioSystem`,
   `Nexus::ParticleSystem` and `Nexus::AISystem` were each declared twice, with
   different definitions, so any translation unit that included both headers
   failed to compile. The ECS-side systems in `Systems.h` are now
   `AudioUpdateSystem`, `ParticleUpdateSystem` and `AIBehaviorSystem`.

4. **The engine-core compile check** builds `Engine.cpp` and its dependants on
   Linux and macOS builds that have no runtime to link them against.

5. **The engine smoke test** (`NexusEngineSmoke`, label `smoke`) runs the real
   `NexusEngine` for 120 frames and saves the last one, and
   `NexusEngineFrameCheck` then requires that frame to show the demo scene.
   The engine exiting 0 is not enough on its own: a renderer that clears the
   screen and draws nothing also exits 0, and the frame check is what catches
   it. It runs wherever there is a display or `xvfb-run`; CI's Linux job uses
   Xvfb with Mesa's software rasteriser and uploads the frame as an artifact.

## Building and running on Linux

```bash
sudo apt-get install -y build-essential cmake libsdl2-dev
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure

./build/bin/NexusEngine
```

macOS is the same with `brew install cmake sdl2`. Every other third-party
dependency is optional: a missing one disables its feature with a message and
does not stop the build. Without SDL2 the core library, tools and tests still
build, but there is no engine executable.

### Without a display

On a server or in CI there is no display to open a window on. Xvfb provides one,
and Mesa's software rasteriser provides OpenGL:

```bash
sudo apt-get install -y xvfb libgl1-mesa-dri
xvfb-run -a -s "-screen 0 1280x720x24" ./build/bin/NexusEngine --frames 120 --screenshot frame.png
```

`--frames N` exits after N frames, and `--screenshot FILE.png` saves the last
one (it requires `--frames`). The process exits non-zero if a requested
screenshot was not written, which is what the smoke test relies on.
