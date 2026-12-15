# src/render/ Directory

## Summary
Rendering subsystem providing OpenGL-based 3D graphics, font rendering, and display management. Built as `librender.a`.

**Doxygen Group**: `@defgroup Render` - Render library. Screen initialization and OpenGL utilities (defined in README.md)

## Details

The render directory implements the graphical output layer of Armagetron Advanced. It provides an abstraction over OpenGL (`rRenderer` interface with `rGLRender` implementation) allowing for different rendering backends, though currently only OpenGL is used. The system handles all visual aspects: 2D/3D rendering, text display, textures, models, viewports, and screen management.

Key components include: OpenGL wrapper (`rGL.h`, `rGL.cpp`) with safe GL function wrappers; renderer interface (`rRender.h`) defining the rendering API; display management (`rScreen.cpp/h`, `rSDL.h`) for screen initialization and SDL integration; console output (`rConsole.cpp/h`, `rConsoleGraph.cpp`) for in-game text display with graph-based layout; font system (`rFont.cpp/h`) for text rendering; texture management (`rTexture.cpp/h`); model loading and rendering (`rModel.cpp/h`); display lists (`rDisplayList.cpp/h`) for OpenGL display list management; viewport management (`rViewport.cpp/h`); and system-dependent code (`rSysdep.cpp/h`) for platform-specific rendering setup.

The renderer uses a state-stack pattern for managing OpenGL state changes (matrix stack, flag stack). It supports immediate mode and retained mode rendering. The console system provides both in-game overlay and dedicated console rendering.

## Directory Structure

```
.
├── README.md             # Doxygen @defgroup Render definition
├── rConsole.cpp           # Console system
├── rConsole.h            # Console system header
├── rConsoleGraph.cpp      # Graph-based console layout
├── rDisplayList.cpp       # OpenGL display lists
├── rDisplayList.h        # OpenGL display lists header
├── rFont.cpp              # Font rendering
├── rFont.h               # Font rendering header
├── rGL.cpp                # OpenGL wrapper
├── rGL.h                 # OpenGL wrapper header
├── rGLRender.cpp          # OpenGL renderer implementation
├── rModel.cpp             # 3D model loading
├── rModel.h              # 3D model loading header
├── rRender.cpp            # Renderer base
├── rRender.h             # Renderer base header
├── rScreen.cpp            # Screen management
├── rScreen.h             # Screen management header
├── rSDL.h                # SDL integration
├── rSysdep.cpp            # System-dependent rendering
├── rSysdep.h             # System-dependent rendering header
├── rTexture.cpp           # Texture management
├── rTexture.h            # Texture management header
├── rViewport.cpp          # Viewport management
└── rViewport.h           # Viewport management header
```

## Technologies

- **Language**: C++
- **Graphics API**: OpenGL (1.x immediate mode style)
- **Windowing**: SDL (Simple DirectMedia Layer)
- **Build System**: Autotools
- **Dependencies**: libtools.a, SDL, OpenGL

## Coding Conventions

- **Class Prefix**: `r` for render classes (rRenderer, rFont, rTexture, etc.)
- **Global Renderer**: `extern rRenderer *renderer` singleton pattern
- **Inline Wrappers**: Inline functions in `rRender.h` delegate to `renderer` instance
- **GL Safety**: `#define glBegin #error glBegin disabled` pattern prevents direct GL calls
- **State Management**: `PushFlags()`/`PopFlags()` for GL state stack
- **Matrix Stack**: `ProjMatrix()`, `ModelMatrix()`, `TexMatrix()` for matrix mode switching
- **Primitives**: `BeginLines()`, `BeginTriangles()`, `BeginQuads()`, etc. for primitive types
- **Console Output**: `con <<` streaming operator for console messages

## Key Patterns

- Singleton pattern for renderer
- Facade pattern for OpenGL API
- Adapter pattern for platform-specific code
- State pattern for GL state management
- Proxy pattern for GL function calls

## Build System

- Compiled as `librender.a` static library
- Platform-specific: `render_extra` variable for macOS Objective-C files (currently empty)
- Dependencies: `-iquote @srcdir@/render`, requires libtools.a
- `rConsoleCout.cpp` in `EXTRA_DIST` (not compiled into library)

## Optional effects

`rBloom.cpp/h` processes each finished 3D viewport before the HUD. Capture, blur and vignette stay within that view; split-screen players must not sample each other’s scenes. Its shader and framebuffer resources are released on context changes, with a fixed-function fallback on unsupported hardware. SDL2 MSAA and texture anisotropy are configurable; defaults preserve Classic rendering. `--hidden-window` and `--videoout-interval` support native renderer captures without taking focus.

The SDL2 client with GLEW accepts `--render-fhd` (1920×1080) and `--render-4k` (3840×2160). `rScreen.cpp` renders directly when the drawable matches or uses a colour and depth target at the selected size. `rSysdep.cpp` fits the complete frame to the window after screenshot capture. Wayland fullscreen first requests the exact render size, including an exact compositor-provided mode on a higher resolution desktop. Preserve the 16:9 aspect on taller panels. If only a different size is available, keep the fixed target and centred presentation blit. Check the actual SDL drawable after the window has settled. A fullscreen resize can start with a temporary drawable. When it reaches native size, the log reports the return to direct rendering. Keep input in window coordinates and release the target before changing contexts. This mode bypasses multisampling and motion blur without changing saved preferences.

For uncapped SDL2 play, `--fast-render` and `--fast-hd` request the closest fullscreen modes to 864×486 and 1280×800. Correct the pixel aspect for the desktop when stretching these modes. In windowed mode the drawable follows the window. Both skip the saved frame limiter, swap interval, multisampling and motion blur for that session. The last render switch wins. The independent `--uncapped` switch leaves the requested resolution and detail intact. It bypasses the saved frame cap and requests vsync off for that launch. Recordings retain their existing swap interval policy. On the uncapped throughput path, drivers with GL sync but no vendor fences wait on the previous scene. Use the same bounded overlap for the 4K G15C target with explicit throughput and vsync off, preserving the frame limiter. Keep recordings and playback synchronous. Release the fence before changing contexts. Keep the synchronous fallback for unsupported drivers or failed waits. Advance the frame counter only after a real swap. Once a fixed-resolution frame and any captures are complete, compatible tile renderers can discard depth before the fence. Keep colour for presentation.

The fixed target and postprocessing passes exchange equally sized RGBA8 textures only when drawing the full viewport. Each owner releases its current texture at context teardown. Copy any rows above the guaranteed floor coverage before exchanging. Keep the original window, split-screen, multisample and renderbuffer fallback paths. Invalidate only the colour of a fully overwritten attachment. On Asahi G15C the 4K fixed target can run the highlight extraction and both separable blurs with compute shaders. Keep the same RGB weights and sample positions, retain the full-resolution fragment composite and use the framebuffer filters when image unit zero is occupied or compute is unavailable.
