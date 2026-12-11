# VALO — Slang and new backends plan

Written 2026-12-11, after the math folder was finished and valoc was split out
of VALO.

Finish line: **one shader source per effect, written in Slang, running on every
backend: the software renderer, Vulkan, and later Metal, DX12 and WebGPU.** The
app code and `RenderCommand` state stay exactly as they are, and every backend
produces a frame that matches the software renderer within a set `image-diff`
threshold.

Order: Slang first, then new backends. No new backend starts until shaders are
single-source, because each backend added before that is one more hand-written
copy of every shader.

This supersedes the "Shader contract: two implementations, one spec" section of
[PLAN.md](PLAN.md), which argued that the software and GPU shaders should stay
separate by design. The rest of PLAN.md is still an accurate record of how the
Vulkan backend was built.

---

## Where things stand

- **Software backend:** shaders are C++ headers (`name.vert.hpp`,
  `name.frag.hpp`), registered with `VALO_VERTEX_SHADER` / `VALO_FRAGMENT_SHADER`
  and called through function pointers with typed structs.
- **Vulkan backend:** `createProgram("x.vert.hpp", ...)` loads the GLSL file beside
  each header (`x.vert`) and compiles it with glslc at runtime, or uses SPIR-V
  embedded at build time with `valo_embed_shaders`.
- **valoc:** a standalone tool (`./build.sh valoc`) that translates the C++
  shaders to GLSL. VALO no longer runs it. Keeping the two copies in sync is
  the developer's job, and nothing checks it.
- **The GPU binding contract** lives in `include/render/vulkan/valo.glsl`:
  - per-draw uniforms (`setUniforms`) are push constants, with only 128 bytes
    guaranteed
  - `MAX_UNIFORM_SLOTS` (8) uniform buffers, then `MAX_STORAGE_SLOTS` (4) storage
    buffers, all in set 0 through push descriptors
  - storage buffers begin with a 16-byte header holding their byte size
  - textures are bindless: one array, indexed by `TextureID` with
    `nonuniformEXT`, with samplers in a separate fixed array
  - `valoTextureLod0` is used whenever the uv is not a varying, to match the
    software backend's LOD rule
  - scalar block layout, so C++ structs are used as-is
- **Backend dispatch** is the `RenderBackend` function table in
  `render/Renderer.hpp`. A new backend fills in that table; nothing above
  `Renderer` changes.

## Why Slang

One language and one compiler, emitting:

| Backend | Slang target |
|---|---|
| Vulkan | SPIR-V |
| Metal | MSL |
| DX12 | HLSL or DXIL |
| WebGPU | WGSL |
| Software | C++ (to be proven, see phase 1) |

It replaces the GLSL files, and if the software target works, it replaces the
C++ shaders and valoc as well. It ships in the Vulkan SDK, and also has its own
releases, which are newer.

**What we give up:** today a shader *is* C++. On the software backend you can
set a breakpoint inside a fragment shader and step through it with real types.
With Slang you'd be debugging generated C++. That's a real loss, accepted in
exchange for one source across four or five backends.

---

## Phase 0 — prerequisites

**0a. Golden-image tests.** Before any shader is rewritten, add a test that
renders each example at a fixed time on every available backend. It compares
the result against a stored reference using `bin/image-diff` and fails above a
per-example threshold. Every later phase is then judged by this test rather
than by eye.
- Examples need a way to render one frame headlessly and save it: either a
  `--frame T --out file.png` flag, or a small runner that drives each example.
- Store references from the software backend. It's the ground truth for every
  other backend.
- Thresholds start from today's measured values. Seascape's paused frame is
  about 0.9% different between Vulkan and software. Measure the other four the
  same way when the test is built.

**0b. Getting slangc. DONE (2026-12-11).** `build.sh` vendors Slang 2026.22.1
into `ext/slang` (pinned with `SLANG_VERSION`, re-fetched when the pin changes),
pruned from 177 MB to 68 MB. The original note follows.

`build.sh` currently deletes `slangc` and the Slang DLLs
when it prunes the Vulkan SDK. Either stop pruning them, or vendor a standalone
Slang release into `ext/slang` with a pinned version, the same way SDL and the
SDK are vendored. The standalone release is preferred, because it's newer than
the SDK's copy and can be updated independently.

## Phase 1 — spike: one shader, end to end

Port **seascape** to Slang. It's all math, with no textures and no storage
buffers, which keeps the first test focused. Compile it to SPIR-V and to C++,
and answer these before committing to anything:

1. **Do vertex and fragment entry points work on Slang's CPU target?** Its CPU
   support is built mainly around compute shaders. If vertex and fragment
   aren't supported, the fallback is to write shader bodies as ordinary Slang
   functions and have VALO's rasterizer call them, rather than going through
   Slang's entry points.
2. **What does the generated C++ look like?** That means its vector types, how
   uniforms and inputs are passed, and what an adapter to the rasterizer's
   calling convention would need.
3. **Is it fast enough?** Compare seascape's software-backend frame rate with
   the current hand-written C++ version, at the same render scale.
4. **Does the SPIR-V match?** Run it through the Vulkan path and `image-diff` it
   against today's output.

**Early finding for question 1 (2026-12-11):** no. A `[shader("fragment")]`
entry point compiled with `-target cpp` fails with "this target doesn't support
this system-defined varying parameter". The fallback does work: an `export`ed
plain function compiles to clean C++, for example
`extern "C" Vector<float, 4> shadeFragment_0(Varyings_0* v_0)`. Things to note
in the output:
- Names get a `_0` suffix.
- Struct parameters are passed by pointer.
- It includes `slang-cpp-prelude.h` by absolute path, which needs fixing before
  the output can be committed or built elsewhere.

So the software path will call plain Slang functions through generated adapters,
not Slang entry points.

**Exit:** a go / no-go decision, written into this file. If the CPU target
can't be made to work, the fallback is Slang for every GPU backend only, with
the software backend keeping its C++ shaders. That still removes the
per-GPU-backend copies, and valoc stays as the C++ to Slang bridge, or is
retired.

## Phase 2 — the shader contract in Slang

Write `valo.slang`, a Slang module that replaces `valo.glsl` as the single
statement of how shaders talk to VALO:
- the per-draw uniforms (push constants) and uniform buffer slots
- storage buffer slots, including the 16-byte size header
- the bindless texture array and sampler indices, with `valoTexture` and
  `valoTextureLod0`
- names for VALO's built-ins (position, fragment coordinate, depth, discard)

Keep the semantics exactly as they are today (reversed Z, the LOD rule,
scalar layout) so the existing backends don't change behaviour.

**Uniform layout check.** Once uniforms are declared in Slang, compare the size
of each uniform struct as Slang lays it out against `sizeof` of the C++ struct
the app passes to `setUniforms`, and fail `createProgram` on a mismatch. Slang's
reflection API provides the size. This closes the one silent failure mode that
exists today: C++ and GPU struct layouts drifting apart.

## Phase 3 — build integration

A CMake function, `valo_slang_shaders(<target> SHADERS a.slang ...)`, that runs
`slangc` at build time for each shader and:
- emits SPIR-V and embeds it, reusing `valo_embed_shaders`' embedding
- emits the C++ for the software backend (if phase 1 said go) and compiles it
  into the target
- registers both under the shader's name, so `createProgram("shaders/x.slang")`
  finds the right one on any backend

Runtime compilation stays a development convenience only (hot reload). Shipping
builds use embedded output, so an app never needs `slangc` or `glslc` on the
user's machine. That also fixes the current dependence on the working directory
and the `VALO_SOURCE_DIR` path baked in at build time.

## Phase 4 — the software backend on Slang

Only if phase 1 said go.
- **Adapter:** generated per shader, mapping the rasterizer's call (vertex in,
  uniforms, varyings out) onto Slang's generated function.
- **Textures:** VALO's sampler behind Slang's CPU texture interface, with the
  existing analytic LOD for varying uvs and mip 0 otherwise.
- **Threading:** the rasterizer runs shaders on a thread pool. Generated code
  must not share mutable state between threads. Today's `valo_FragColor` etc.
  are `thread_local`, and the generated equivalent has to be as well.
- **Performance budget:** no more than 10% slower than today's C++ shaders on
  seascape and sdf. If it's slower, look at the generated code before
  accepting it.

## Phase 5 — port and retire

- Port the five examples (minimal, pbr, sdf, particles, seascape) and the
  quaternions demo to Slang. Golden-image tests must pass on both existing
  backends before each old shader is deleted.
- Remove the GLSL files and `valo.glsl`.
- **Decide the C++ shader path's future.** Either keep
  `createProgram(vsFn, fsFn)` with C++ callbacks as a software-only escape
  hatch, or remove it along with `ShaderRegistry`. Keeping it costs little and
  preserves stepping through C++ in a debugger for anyone who wants it.
- **valoc:** archive it, or keep it as a one-off C++ to Slang porting aid. It
  is no longer part of any workflow.

## Phase 6 — audit the backend interface for Vulkan assumptions

Before the first new backend, list every place the interface or the contract
assumes Vulkan, and decide how each maps to the other APIs. Known so far:

| Assumption | Metal | DX12 | WebGPU |
|---|---|---|---|
| Push descriptors | argument buffers / direct binding | root descriptors | bind groups, created per draw or cached |
| Bindless textures | argument buffers (tier 2) | descriptor heap | not in core; needs a texture atlas, a capped binding array, or per-draw bind groups |
| Per-draw push constants (128 B) | `setVertexBytes` (4 KB) | root constants | not in core; use a dynamic-offset uniform buffer |
| Scalar layout | close to C layout | HLSL packing rules differ | WGSL alignment rules; structs may need padding |
| Reversed Z, depth 0 to 1 | native | native | native |
| Framebuffer y direction | y-down: check the flip | y-down: check the flip | y-down: check the flip |
| Storage size header | works | works | works (`arrayLength` is fine there) |

WebGPU is the most constrained target. Designing the contract so it works there
keeps the others easy.

## Phase 7+ — new backends

Each backend is a new set of `RenderBackend` functions. It's done when every
golden-image test passes within its threshold, and each example runs.

**Order** (to be confirmed):
1. **Metal.** The friendliest modern API, and the closest to Vulkan in spirit.
   Needs a Mac to develop. macOS already runs VALO through MoltenVK, so the
   main gains are learning, a lighter dependency, and iOS if wanted.
2. **DX12.** Windows already runs VALO through Vulkan, so this is mainly for
   the experience and for Xbox. The descriptor heap model maps well onto
   bindless textures.
3. **WebGPU.** The only backend that reaches a new platform (the browser, via
   Emscripten). It's also the most constrained (see phase 6). Natively, Dawn or
   wgpu run it on Metal, DX12 and Vulkan, so it can double as a
   portability layer.

**Out of scope:**
- **DX11:** no bindless textures (128 texture slots per stage), so it would
  force a second binding model. It also reaches nothing that DX12 and Vulkan
  don't.
- **OpenGL:** bindless only through extensions, deprecated on macOS, and
  replaced everywhere it matters.

Revisit either only if a concrete platform needs it.

---

## Open questions

- Does Slang's CPU target support vertex and fragment entry points? (Phase 1
  answers this.)
- Should Slang's compiler be linked as a library, for runtime hot reload in
  development, or only run as `slangc` at build time?
- Should the bindless texture model become optional, so WebGPU can use a
  simpler path, or should WebGPU emulate it?
- Does the C++ callback path stay after phase 5?
