# viewer/: the viewer

Read the root [AGENTS.md](../AGENTS.md) first.

`viewer/core/` is the GL-free library `nacad_viewer_core`; `viewer/app/` is the `NACad` executable (GL, GLFW,
ImGui, and assimp on the desktop). This file also covers `shaders/`.

- Namespace `Viewer`, texture helpers in `Viewer::Utils`; `main()` is global.
- **Logic that can be unit-tested goes in `viewer/core/`** (camera math, picking, selection, tool state), with
  tests in `viewer/tests/` (`nacad_viewer_tests`). GL calls aren't unit-tested: check rendering by running the
  viewer.
- Core headers are included with the prefix, `#include "core/Camera.h"`; app headers without one,
  `#include "App.h"`.
- Code under `__EMSCRIPTEN__` is the web build.

## core/: the `nacad_viewer_core` library

A static library (C++23 + glm only), CMake alias `nacad::viewer_core`.

| File | Role |
|---|---|
| `Camera.h/.cpp` | FPS-style camera with yaw, pitch and field of view. |
| `Projection.h/.cpp` | Aspect ratio of the framebuffer and the projection matrix. |
| `MouseLook.h/.cpp` | Turns cursor positions into offsets without a jump on the first event. |
| `AssetPaths.h/.cpp` | `findAssetRoot()` picks the asset folder. |
| `ShaderSource.h/.cpp` | `prepareShaderSource()` adapts a shader file to desktop GLSL or GLSL ES. |

## app/: the `NACad` executable

| File | Role |
|---|---|
| `main.cpp` | Entry point. On the web `app` is `static`, because the browser keeps calling the main loop. |
| `GlApi.h` | The only place that includes the GL headers. App code includes it, never glad directly. |
| `App.h/.cpp` | Owns all viewer state: window, camera, lights, materials, shader, models. `frame_()` is one frame: `processInput_()`, `drawScene_()`, `drawImGui_()`. |
| `ShaderProgram.h/.cpp` | The core data types (`TextureType`, `TextureData`, `Material`, the lights) and the shader program with its `setUniform()` overloads. |
| `RenderMesh.h/.cpp` | A mesh on the GPU with material and transforms, and the cube. The name `Mesh` is reserved for `Geom::Mesh`. |
| `Model.h/.cpp` | A model file loaded with assimp; packs all its textures into one texture array. Every mesh is kept, also one without textures or with an out-of-range material index (it gets the default colour). Desktop only. |
| `Utils.h/.cpp` | `createTextureFromImages()`: images to one texture array. |
| `stb_image.cpp` | The single translation unit with the stb implementation macros. Don't define them anywhere else. |
| `../web/shell.html` | The page template of the web build (`--shell-file`): a full-window `<canvas id="canvas">`, output routed to the browser console. |

- GLFW callbacks are free functions that get the `App*` from `glfwGetWindowUserPointer()` and forward to
  `onFramebufferSize()`, `onKey()`, `onMouseMove()` and `onScroll()`. `initImGui_()` must run after they are
  installed, because the ImGui backend chains to them.
- **GL objects must be freed while the context is alive.** `App::shutdown()` does it before it closes ImGui
  and GLFW; a new GL object of `App` must be freed in `destroyScene_()`.

## Assets and samples

- **Assets are found next to the executable**, not via the CWD: at startup `App` takes the first of
  `<exe dir>/..` (the build root), `<exe dir>` and the CWD that contains `shaders/shader.vs`, prints it as
  `Asset root: ...` and loads `shaders/`, `samples/` and `imgui.ini` from there. On the web the executable
  path is empty and the CWD is `/`, so the root is `/`.
- `samples/` is **gitignored and empty in the repo**. `App::initScene_()` expects `samples/container.png`,
  `samples/containerMetalBorder.png`, `samples/matrix.jpg`, `samples/backpack/backpack.obj` (the learnopengl
  backpack) and `samples/spider/Only_Spider_with_Animations_Export.obj` (~200 units across, so it is scaled by
  0.02). If they are missing, loading fails with console messages and nothing crashes.

## Platform notes

- At startup the console prints `OpenGL renderer: ...` and `GLFW platform: ...`; the ImGui window shows the
  FPS (the rest of it is placeholder text).
- On Linux GLFW uses Wayland when available; `NACAD_GLFW_PLATFORM=x11 ./bin/NACad` forces X11 (XWayland).
- On hybrid-GPU laptops the app starts on the integrated GPU; `switcherooctl launch ./bin/NACad` runs it on
  the discrete one.
- On GNOME Wayland, interactive window resizing drops to ~10 FPS and looks jerky (GLFW 3.4's Wayland resize
  handshake, not our rendering: the same build stays at 60 FPS under X11). Wayland is kept as the default on
  purpose; revisit after a GLFW update.

## Rendering

- **Single shader** for everything: `shaders/shader.vs` + `shaders/shader.fs`. `shaderLightSource.fs` is
  currently unused; the light cubes are drawn with the main shader and a solid `material.color`.
- **After editing only a shader, a desktop build doesn't copy it**: the copy runs when `NACad` is relinked.
  Copy `shaders/` into `<build>/` by hand or force a relink. For the web build, add a new shader file to
  `NACAD_WEB_LINK_DEPENDS` in `viewer/CMakeLists.txt`.
- **Keep the GLSL valid in both dialects**: the files say `#version 330 core`, and on the web
  `prepareShaderSource()` swaps that line for the GLSL ES header. Use explicit `float(...)` conversions and no
  desktop-only built-ins.
- Transform chain: `projectionTr * viewTr * modelTr * localTr * pos`. The aspect ratio comes from the
  framebuffer size, so resizing the window keeps proportions.
- Lighting is Phong with one `globalLight` (directional, where `position` means −direction), `pointlights[4]`
  and one `spotLight` (a flashlight attached to the camera).
- **Texture model**: a material holds one texture-array id plus, for each `TextureType`, a list of layer
  indices, not separate textures. The fragment shader averages the layers of each type. Emission scrolls with
  the `time` uniform and is masked where specular is present. `material.color` is added on top, so it should
  be black (0) for textured meshes.
- Meshes without textures render as flat unlit colour, because `shader.fs` multiplies the lighting by the
  texture colours.
- Texture arrays need sized internal formats (`GL_RGB8`, ...), which WebGL2 requires.

### Uniform names

They are built as strings in C++ and **must match the GLSL exactly**; a wrong name is ignored silently.

- `material.{diffuse,specular,emission}LayersIndices[i]` / `...LayersCount`, `material.shininess`,
  `material.color`.
- Light fields use the misspelling `ambientIntence` / `diffuseIntence` / `specularIntence` on both sides.
  Rename both or neither.
- The array is called `pointlights` (lowercase L).
- `cPointLightsNumber` in `App.cpp` must equal `NR_POINT_LIGHTS` in `shader.fs`.
- The GLSL arrays hold at most 256 layer indices per type.

## Web build

The commands are in the root [AGENTS.md](../AGENTS.md#web-build-emscripten).

- Output: `build/Web/bin/NACad.{html,js,wasm,data}`. `.data` holds `shaders/` (at `/shaders` in the virtual
  file system) and the three container images (at `/samples/...`), only those that exist at configure time;
  re-run `emcmake cmake` after adding them, otherwise the containers render black.
- The page must be served over HTTP (`file://` can't fetch the `.wasm`/`.data`);
  `emrun build/Web/bin/NACad.html` works too.
- Differences from the desktop build:
  - no models (assimp and nfd aren't built), so no backpack or spider; the containers are textured;
  - no glad: GL comes from `<GLES3/gl3.h>`; the context is WebGL2 (OpenGL ES 3.0), and ImGui uses
    `#version 300 es`;
  - `run()` hands `frame_()` to `emscripten_set_main_loop_arg`;
  - the canvas follows the browser window size (`ImGui_ImplGlfw_InstallEmscriptenCallbacks`);
  - the app starts in interactive mode (free cursor), because the browser only grants pointer lock after a
    user gesture. The browser handles Esc itself: it releases the lock, and the pointer-lock callbacks switch
    back to interactive mode;
  - the console prints `OpenGL renderer`, `OpenGL version` and `Max fragment uniform vectors` instead of
    `GLFW platform`. The shader's three `int[256]` layer arrays need ~800 vectors; WebGL2 only guarantees 224,
    desktop browsers give ~1024;
  - WebGL2 has no `glPolygonMode`, so a wireframe mode (roadmap day 11) needs an edge index buffer drawn with
    `GL_LINES` instead.
- **Browser support.** WebGL2 is required. Emscripten 4.0.23's defaults (`src/settings.js`) target
  Chrome ≥ 85 (`MIN_CHROME_VERSION`), Firefox ≥ 79 (`MIN_FIREFOX_VERSION`), Safari ≥ 15.0
  (`MIN_SAFARI_VERSION = 150000`) and Node ≥ 16.0 (`MIN_NODE_VERSION = 160000`). The build uses no threads,
  wasm SIMD or WebGPU, so the server needs no COOP/COEP headers.

## Controls

WASD move, Space/C up/down, mouse look, scroll zoom, F reset camera, G/P/Q toggle the global/point/spot light,
I toggle interactive mode (frees the cursor for ImGui), Esc quit. On the web I locks the pointer, and Esc
releases it (back to interactive mode) instead of quitting.
