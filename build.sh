#!/usr/bin/env bash
# Usage: ./build.sh [release | debug | rdbi] [static | dynamic] [clean]
#                   [rebuild-sdl] [no-vulkan | rebuild-vulkan | vulkan-full]
#                   [deps]
#        ./build.sh valoc [release | debug | rdbi] [clean]
#
# Everything is vendored: a fresh clone needs only a compiler, cmake and curl.
# Nothing is installed system-wide and nothing is read from outside the repo.
#
#   release        -> CMAKE_BUILD_TYPE=Release          (default)
#   debug          -> CMAKE_BUILD_TYPE=Debug
#   rdbi           -> CMAKE_BUILD_TYPE=RelWithDebInfo
#   static         -> lib/libVALO.a                     (default)
#   dynamic        -> lib/libVALO.dylib
#   clean          -> wipe this config's VALO build dir before building
#   rebuild-sdl    -> force SDL3 to be rebuilt (normally built once and cached)
#   no-vulkan      -> skip the Vulkan SDK entirely (software renderer only)
#   rebuild-vulkan -> wipe ext/vulkan and re-download the SDK
#   vulkan-full    -> keep the whole SDK instead of pruning it to ~520 MB
#   deps           -> only fetch SDL3's source, the header-only libraries, the
#                     Vulkan SDK and Slang, then stop: nothing is built. For a parent
#                     project that add_subdirectory()s VALO and builds SDL3
#                     from ext/SDL3 itself
#   valoc          -> build only valoc, the C++ to GLSL shader translator, into
#                     bin/ (needs libclang). Never built otherwise, and VALO
#                     does not use it: it is a tool for writing the GLSL beside
#                     a C++ shader
#
# SDL3 handling (vendored):
#   1. ext/SDL3 missing            -> git clone SDL_TAG from SDL_REPO into ext/SDL3
#   2. ext/SDL3-install missing    -> build SDL3 (static, PIC, Release) once
#                                     into build/sdl3, install to ext/SDL3-install,
#                                     copy libSDL3.a to lib/
#   3. otherwise                   -> SDL3 step is skipped entirely
#
# Vulkan handling (vendored, prebuilt - no source build):
#   ext/vulkan missing -> download the LunarG SDK for the host platform. macOS
#                         and Linux install/untar it into ext/vulkan; Windows
#                         unpacks the 7z payload straight out of the installer
#                         binary (its "core" component demands admin otherwise)
#                         and pulls headers from the matching Khronos tag. Then
#                         prune the
#                         tooling VALO never calls (2.6 GB -> ~520 MB).
#                         Gives loader + validation layers + glslc +
#                         glslangValidator + headers, and MoltenVK on macOS.
#   otherwise          -> skipped. Re-run with rebuild-vulkan to force.
#   Also writes ext/vulkan/env.sh: source it to point the loader at the
#   vendored ICD and layers, which are not in any system search path.
#
# Slang handling (vendored, prebuilt):
#   ext/slang missing, or a different version -> download the pinned
#                         SLANG_VERSION release for the host platform and prune
#                         what shader compilation never uses (~177 MB -> ~60 MB).
#                         Gives slangc, its standard modules and the headers,
#                         including the preludes its C++ output includes.
#   otherwise          -> skipped.
#
# header-only libs (vendored):
#   ext/stb/stb_image.h missing               -> download (pinned STB_COMMIT) into ext/stb
#   ext/tinyobjloader/tiny_obj_loader.h missing -> download (pinned TINYOBJ_TAG)
#   ext/cgltf/cgltf.h missing                 -> download (pinned CGLTF_TAG)
#   ext/vma/vk_mem_alloc.h missing            -> download (pinned VMA_TAG)
#   otherwise                                 -> skipped
#
# Outputs:
#   lib/                      libSDL3.a + libVALO.{a,dylib}
#   examples/bin/             one executable per examples/*.cpp
#   build/<type>-<linkage>/   VALO cmake cache + objects (one dir per config)
#   build/sdl3/               SDL3 cmake cache + objects
#   ext/SDL3-install/         SDL3 headers, lib, cmake config (consumed by find_package)
#   ext/vulkan/               Vulkan SDK (loader, layers, MoltenVK, glslc, headers)
#   ext/vulkan/env.sh         runtime env for the vendored loader/ICD/layers
#   ext/slang/                Slang (slangc, standard modules, headers)

set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"

SDL_REPO="${SDL_REPO:-https://github.com/libsdl-org/SDL.git}"
SDL_TAG="${SDL_TAG:-release-3.2.10}"

SDL_SRC_DIR="ext/SDL3"
SDL_BUILD_DIR="build/sdl3"
SDL_INSTALL_DIR="ext/SDL3-install"
SDL_CONFIG_FILE="$SDL_INSTALL_DIR/lib/cmake/SDL3/SDL3Config.cmake"

# stb: header-only, so we just fetch the single file (pinned commit)
STB_COMMIT="${STB_COMMIT:-2c980bb59875b0d32144a71867fbdebb2f77cd20}"
STB_BASE_URL="https://raw.githubusercontent.com/nothings/stb/$STB_COMMIT"
STB_DIR="ext/stb"
STB_HEADERS=(stb_image.h)

# tinyobjloader: same deal, single header at a pinned release tag
TINYOBJ_TAG="${TINYOBJ_TAG:-v1.0.6}"
TINYOBJ_URL="https://raw.githubusercontent.com/tinyobjloader/tinyobjloader/$TINYOBJ_TAG/tiny_obj_loader.h"
TINYOBJ_DIR="ext/tinyobjloader"

# cgltf: single-header glTF 2.0 loader, pinned release tag
CGLTF_TAG="${CGLTF_TAG:-v1.15}"
CGLTF_URL="https://raw.githubusercontent.com/jkuhlmann/cgltf/$CGLTF_TAG/cgltf.h"
CGLTF_DIR="ext/cgltf"

# Vulkan SDK (LunarG, prebuilt). Vendored whole into ext/vulkan so a clone needs
# nothing installed system-wide: loader, MoltenVK (macOS ICD), validation layers,
# glslc/glslangValidator and the headers all come from here.
VULKAN_VERSION="${VULKAN_VERSION:-1.4.363.0}"
# Windows takes its headers straight from Khronos: only Bin/ is embedded in
# the LunarG installer binary, the rest is fetched by the installer at runtime.
VULKAN_HEADERS_TAG="${VULKAN_HEADERS_TAG:-vulkan-sdk-$VULKAN_VERSION}"
VULKAN_DIR="ext/vulkan"

# VMA is not in the SDK; single header, pinned tag
VMA_TAG="${VMA_TAG:-v3.3.0}"
VMA_URL="https://raw.githubusercontent.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator/$VMA_TAG/include/vk_mem_alloc.h"
VMA_DIR="ext/vma"

# Slang: the shader compiler. Its own release rather than the SDK's copy, which
# lags behind and is pruned with the rest of the SDK's tooling.
SLANG_VERSION="${SLANG_VERSION:-2026.22.1}"
SLANG_DIR="ext/slang"

BUILD_TYPE="Release"
LINKAGE="static"
CLEAN=0
REBUILD_SDL=0
REBUILD_VULKAN=0
WITH_VULKAN=1
PRUNE_VULKAN=1
DEPS_ONLY=0
VALOC_ONLY=0

for arg in "$@"; do
    case "$(echo "$arg" | tr '[:upper:]' '[:lower:]')" in
        release)        BUILD_TYPE="Release" ;;
        debug)          BUILD_TYPE="Debug" ;;
        rdbi)           BUILD_TYPE="RelWithDebInfo" ;;
        static)         LINKAGE="static" ;;
        dynamic|shared) LINKAGE="dynamic" ;;
        clean)          CLEAN=1 ;;
        rebuild-sdl)    REBUILD_SDL=1 ;;
        no-vulkan)      WITH_VULKAN=0 ;;
        rebuild-vulkan) REBUILD_VULKAN=1 ;;
        vulkan-full)    PRUNE_VULKAN=0 ;;
        deps)           DEPS_ONLY=1 ;;
        valoc)          VALOC_ONLY=1 ;;
        -h|--help)
            sed -n '2,35p' "$0"
            exit 0
            ;;
        *)
            echo "error: unknown argument '$arg'" >&2
            echo "usage: ./build.sh [release | debug | rdbi] [static | dynamic] [clean]" >&2
            echo "                  [rebuild-sdl] [no-vulkan | rebuild-vulkan | vulkan-full] [deps]" >&2
            echo "       ./build.sh valoc [release | debug | rdbi] [clean]" >&2
            exit 1
            ;;
    esac
done

GENERATOR_ARGS=()
if command -v ninja >/dev/null 2>&1; then
    GENERATOR_ARGS=(-G Ninja)
fi

JOBS="$(sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 4)"

# ---------------------------------------------------------------------------
# valoc: its own CMake project, needing none of SDL3 or the Vulkan SDK
# ---------------------------------------------------------------------------
if [[ "$VALOC_ONLY" == "1" ]]; then
    VALOC_BUILD_DIR="build/valoc-$(echo "$BUILD_TYPE" | tr '[:upper:]' '[:lower:]')"

    if [[ "$CLEAN" == "1" ]]; then
        echo "==> cleaning $VALOC_BUILD_DIR"
        rm -rf "$VALOC_BUILD_DIR"
    fi

    echo "==> configuring valoc  type=$BUILD_TYPE  dir=$VALOC_BUILD_DIR"
    cmake -S tools/valoc -B "$VALOC_BUILD_DIR" "${GENERATOR_ARGS[@]}" -DCMAKE_BUILD_TYPE="$BUILD_TYPE"
    cmake --build "$VALOC_BUILD_DIR" --parallel "$JOBS"

    echo
    echo "==> done: bin/valoc"
    exit 0
fi

# ---------------------------------------------------------------------------
# 1. Vendor SDL3 source
# ---------------------------------------------------------------------------
if [[ ! -f "$SDL_SRC_DIR/CMakeLists.txt" ]]; then
    echo "==> SDL3 not found in $SDL_SRC_DIR, cloning $SDL_TAG from $SDL_REPO"
    git clone --depth 1 --branch "$SDL_TAG" "$SDL_REPO" "$SDL_SRC_DIR"
else
    echo "==> SDL3 source present in $SDL_SRC_DIR"
fi

# ---------------------------------------------------------------------------
# 1b. Vendor stb headers
# ---------------------------------------------------------------------------
mkdir -p "$STB_DIR"
for hdr in "${STB_HEADERS[@]}"; do
    if [[ ! -f "$STB_DIR/$hdr" ]]; then
        echo "==> $hdr not found in $STB_DIR, downloading (stb @ ${STB_COMMIT:0:12})"
        curl -fsSL "$STB_BASE_URL/$hdr" -o "$STB_DIR/$hdr"
    else
        echo "==> $hdr present in $STB_DIR"
    fi
done

mkdir -p "$TINYOBJ_DIR"
if [[ ! -f "$TINYOBJ_DIR/tiny_obj_loader.h" ]]; then
    echo "==> tiny_obj_loader.h not found in $TINYOBJ_DIR, downloading ($TINYOBJ_TAG)"
    curl -fsSL "$TINYOBJ_URL" -o "$TINYOBJ_DIR/tiny_obj_loader.h"
else
    echo "==> tiny_obj_loader.h present in $TINYOBJ_DIR"
fi

mkdir -p "$CGLTF_DIR"
if [[ ! -f "$CGLTF_DIR/cgltf.h" ]]; then
    echo "==> cgltf.h not found in $CGLTF_DIR, downloading ($CGLTF_TAG)"
    curl -fsSL "$CGLTF_URL" -o "$CGLTF_DIR/cgltf.h"
else
    echo "==> cgltf.h present in $CGLTF_DIR"
fi

# ---------------------------------------------------------------------------
# 1c. Vendor the Vulkan SDK (prebuilt, ~520 MB installed after pruning)
# ---------------------------------------------------------------------------
# The SDK is the only practical source of desktop validation layers: Khronos
# publishes prebuilt layers for Android only, and building them from source
# pulls SPIRV-Tools + glslang and takes 15+ minutes. Everything lands under
# ext/vulkan so nothing has to be installed system-wide.
#
# macOS/Windows ship a Qt Installer Framework binary, which installs headlessly
# into an arbitrary --root. Linux is a plain tarball.

# A progress bar is useful at a terminal and megabytes of carriage returns in a
# redirected log, so only ask for one when stderr is a tty.
if [[ -t 2 ]]; then VK_CURL_PROGRESS=(--progress-bar); else VK_CURL_PROGRESS=(-sS); fi

vulkan_platform_paths() {
    # sets VK_SDK_ROOT (the dir holding bin/lib/include/share) for the host
    case "$(uname -s)" in
        Darwin)              VK_SDK_ROOT="$VULKAN_DIR/macOS" ;;
        Linux)               VK_SDK_ROOT="$VULKAN_DIR/$VULKAN_VERSION/x86_64" ;;
        MINGW*|MSYS*|CYGWIN*)VK_SDK_ROOT="$VULKAN_DIR" ;;
        *)                   VK_SDK_ROOT="" ;;
    esac
}

vulkan_need_7z() {
    # The payload is a plain 7z stream appended to the installer .exe. The msys
    # p7zip package ships wrappers pointing at binaries it does not install, so
    # probe for one that actually runs before falling back to installing 7zip.
    local c
    for c in "${MSYSTEM_PREFIX:-/ucrt64}/bin/7z.exe" 7z 7za 7zz; do
        if command -v "$c" >/dev/null 2>&1 && "$c" i >/dev/null 2>&1; then
            VK_7Z="$c"; return
        fi
    done
    echo "==> no working 7z found, installing mingw-w64-ucrt-x86_64-7zip"
    # no -Sy: refreshing the db without a full -Syu is the partial-upgrade trap
    pacman -S --needed --noconfirm mingw-w64-ucrt-x86_64-7zip >/dev/null 2>&1 || true
    VK_7Z="${MSYSTEM_PREFIX:-/ucrt64}/bin/7z.exe"
    if ! "$VK_7Z" i >/dev/null 2>&1; then
        echo "error: need 7z to unpack the Vulkan SDK; run 'pacman -Syu' then retry" >&2
        exit 1
    fi
}

# Removes a download scratch directory. Windows can briefly hold freshly
# unpacked files open (Defender scanning them, an editor's file watcher), which
# makes rm fail with "Device or resource busy", so retry for a few seconds and
# never fail the build over it: nothing reads the scratch directory afterwards.
remove_scratch() {
    local dir="$1" i
    for i in 1 2 3 4 5; do
        rm -rf "$dir" 2>/dev/null && return 0
        sleep 1
    done
    echo "==> note: could not remove $dir (files in use); it is safe to delete later" >&2
}

vulkan_prune() {
    # Roughly 2.6 GB as installed; the bulk is tooling VALO never calls.
    # libshaderc_combined.a alone is 1.4 GB and only matters if you statically
    # link shaderc into your app instead of shelling out to glslc.
    local root="$1"
    rm -rf "$VULKAN_DIR/Applications" "$VULKAN_DIR/MaintenanceTool.app" \
           "$VULKAN_DIR/installerResources" "$VULKAN_DIR/tmpMaintenanceToolApp" \
           "$VULKAN_DIR/Demos"
    rm -f  "$root/lib/libshaderc_combined.a" \
           "$root/lib/libspirv-cross-"*.a \
           "$root/lib/libVulkanSafeStruct.a" \
           "$root/lib/libVulkanLayerSettings.a" \
           "$root/lib/libslang"* \
           "$root/lib/libdxcompiler."* "$root/lib/libdxil."* 2>/dev/null || true
    rm -rf "$root/lib/slang-standard-module-"* 2>/dev/null || true
    rm -f  "$root/bin/gfxrecon-"* "$root/bin/slangc" "$root/bin/vkconfig" 2>/dev/null || true

    # Windows unpack lands in Bin/ with different casing and a lot of ballast
    rm -rf "$root/Bin/slang-standard-module-"* 2>/dev/null || true
    rm -f  "$root/Bin/"*.pdb "$root/Bin/dxc.exe" "$root/Bin/dxcompiler.dll" \
           "$root/Bin/dxil.dll" "$root/Bin/slangc.exe" "$root/Bin/slang"*.dll \
           "$root/Bin/gfxrecon"* "$root/Bin/vkconfig"* 2>/dev/null || true
}

if [[ "$WITH_VULKAN" == "1" ]]; then
    if [[ "$REBUILD_VULKAN" == "1" ]]; then
        echo "==> rebuild-vulkan requested, removing $VULKAN_DIR"
        rm -rf "$VULKAN_DIR"
    fi

    vulkan_platform_paths
    if [[ -z "$VK_SDK_ROOT" ]]; then
        echo "==> WARNING: unrecognised platform $(uname -s), skipping the Vulkan SDK" >&2
    elif [[ -d "$VK_SDK_ROOT/include/vulkan" ]]; then
        echo "==> Vulkan SDK present in $VK_SDK_ROOT"
    else
        VK_TMP="build/vulkan-download"
        mkdir -p "$VK_TMP"
        echo "==> Vulkan SDK $VULKAN_VERSION not found, downloading (this is a few hundred MB, once)"

        case "$(uname -s)" in
            Darwin)
                VK_ARCHIVE="$VK_TMP/vulkan_sdk.zip"
                [[ -f "$VK_ARCHIVE" ]] || curl -fL "${VK_CURL_PROGRESS[@]}" \
                    "https://sdk.lunarg.com/sdk/download/$VULKAN_VERSION/mac/vulkan_sdk.zip" -o "$VK_ARCHIVE"
                rm -rf "$VK_TMP/unpacked"
                unzip -q -o "$VK_ARCHIVE" -d "$VK_TMP/unpacked"
                # unpacked/<name>.app/Contents/MacOS/<binary> is 4 levels down
                VK_INSTALLER="$(find "$VK_TMP/unpacked" -maxdepth 5 -type f -perm -u+x -path '*.app/Contents/MacOS/*' | head -1)"
                if [[ -z "$VK_INSTALLER" ]]; then
                    echo "error: no installer binary inside vulkan_sdk.zip" >&2; exit 1
                fi
                echo "==> installing headlessly into $VULKAN_DIR"
                "$VK_INSTALLER" --root "$PWD/$VULKAN_DIR" \
                    --accept-licenses --default-answer --confirm-command install >/dev/null
                ;;
            Linux)
                VK_ARCHIVE="$VK_TMP/vulkan_sdk.tar.xz"
                [[ -f "$VK_ARCHIVE" ]] || curl -fL "${VK_CURL_PROGRESS[@]}" \
                    "https://sdk.lunarg.com/sdk/download/$VULKAN_VERSION/linux/vulkan_sdk.tar.xz" -o "$VK_ARCHIVE"
                mkdir -p "$VULKAN_DIR"
                tar -xf "$VK_ARCHIVE" -C "$VULKAN_DIR"
                ;;
            MINGW*|MSYS*|CYGWIN*)
                # The Windows SDK is a Qt Installer Framework bundle whose
                # "core" component is flagged Always Installed and demands
                # elevation regardless of --root, so it cannot be driven into a
                # local prefix the way the macOS one can - it extracts fine and
                # then rolls the whole thing back with "Cannot elevate access
                # rights while running from command line".
                #
                # Nothing about that is needed here: the payload is a 7z stream
                # appended to the binary, so unpack it directly. No installer,
                # no elevation, nothing touched outside ext/.
                VK_ARCHIVE="$VK_TMP/vulkan_sdk.exe"
                [[ -f "$VK_ARCHIVE" ]] || curl -fL "${VK_CURL_PROGRESS[@]}" \
                    "https://sdk.lunarg.com/sdk/download/$VULKAN_VERSION/windows/vulkan_sdk.exe" -o "$VK_ARCHIVE"

                vulkan_need_7z
                echo "==> unpacking the SDK payload into $VULKAN_DIR (no installer, no admin)"
                mkdir -p "$VULKAN_DIR"
                "$VK_7Z" x -y -o"$VULKAN_DIR" "$VK_ARCHIVE" >/dev/null

                if [[ ! -d "$VULKAN_DIR/Bin" ]]; then
                    echo "error: unpacking $VK_ARCHIVE produced no Bin/" >&2; exit 1
                fi

                # Only Bin/ rides inside the binary (glslc, glslangValidator,
                # spirv-*, and every layer .dll beside its .json manifest). The
                # headers are a separate component the installer would have
                # fetched, so take them from the matching Khronos tag instead.
                echo "==> downloading Vulkan headers ($VULKAN_HEADERS_TAG)"
                VK_HDR="$VK_TMP/vulkan-headers.tar.gz"
                [[ -f "$VK_HDR" ]] || curl -fL "${VK_CURL_PROGRESS[@]}" \
                    "https://github.com/KhronosGroup/Vulkan-Headers/archive/refs/tags/$VULKAN_HEADERS_TAG.tar.gz" \
                    -o "$VK_HDR"
                # A fresh directory per run, so a previous run's copy that is
                # still held open can never block this one.
                VK_HDR_DIR="$VK_TMP/headers-$$"
                mkdir -p "$VK_HDR_DIR"
                tar -xf "$VK_HDR" -C "$VK_HDR_DIR" --strip-components=1
                mkdir -p "$VULKAN_DIR/Include"
                cp -r "$VK_HDR_DIR/include/." "$VULKAN_DIR/Include/"

                # The loader itself ships with the GPU driver rather than the
                # SDK, so copy it in to keep ext/ self-contained. mingw links
                # against a bare .dll directly, no import library needed.
                mkdir -p "$VULKAN_DIR/Lib"
                for VK_LOADER in /c/Windows/System32/vulkan-1.dll "$SYSTEMROOT/System32/vulkan-1.dll"; do
                    if [[ -f "$VK_LOADER" ]]; then
                        cp -f "$VK_LOADER" "$VULKAN_DIR/Lib/vulkan-1.dll"
                        echo "==> vendored the loader from $VK_LOADER"
                        break
                    fi
                done
                if [[ ! -f "$VULKAN_DIR/Lib/vulkan-1.dll" ]]; then
                    echo "==> WARNING: no vulkan-1.dll found; install a GPU driver with Vulkan support" >&2
                fi
                ;;
        esac

        vulkan_platform_paths
        if [[ ! -d "$VK_SDK_ROOT/include/vulkan" ]]; then
            echo "error: Vulkan SDK install did not produce $VK_SDK_ROOT/include/vulkan" >&2
            exit 1
        fi

        [[ "$PRUNE_VULKAN" == "1" ]] && vulkan_prune "$VK_SDK_ROOT"
        remove_scratch "$VK_TMP"
        echo "==> Vulkan SDK installed to $VK_SDK_ROOT ($(du -sh "$VULKAN_DIR" | cut -f1))"
    fi

    # VMA: single header, not shipped with the SDK
    mkdir -p "$VMA_DIR"
    if [[ ! -f "$VMA_DIR/vk_mem_alloc.h" ]]; then
        echo "==> vk_mem_alloc.h not found in $VMA_DIR, downloading ($VMA_TAG)"
        curl -fsSL "$VMA_URL" -o "$VMA_DIR/vk_mem_alloc.h"
    else
        echo "==> vk_mem_alloc.h present in $VMA_DIR"
    fi

    # env.sh: the loader only finds a vendored ICD and vendored layers through
    # these, since they are not in any system search path.
    if [[ -n "$VK_SDK_ROOT" && -d "$VK_SDK_ROOT/include/vulkan" ]]; then
        VK_ABS="$PWD/$VK_SDK_ROOT"
        cat > "$VULKAN_DIR/env.sh" <<ENVEOF
# Generated by build.sh - source this before running anything that uses Vulkan.
export VULKAN_SDK="$VK_ABS"
ENVEOF
        case "$(uname -s)" in
            MINGW*|MSYS*|CYGWIN*)
                # unpacked layout: tools and layer manifests both live in Bin/
                cat >> "$VULKAN_DIR/env.sh" <<'ENVEOF'
export PATH="$VULKAN_SDK/Bin:$PATH"
export VK_ADD_LAYER_PATH="$VULKAN_SDK/Bin"
export VK_LAYER_PATH="$VULKAN_SDK/Bin"
ENVEOF
                ;;
            *)
                cat >> "$VULKAN_DIR/env.sh" <<'ENVEOF'
export PATH="$VULKAN_SDK/bin:$PATH"
export VK_ADD_LAYER_PATH="$VULKAN_SDK/share/vulkan/explicit_layer.d"
export VK_LAYER_PATH="$VULKAN_SDK/share/vulkan/explicit_layer.d"
ENVEOF
                ;;
        esac
        if [[ "$(uname -s)" == "Darwin" ]]; then
            cat >> "$VULKAN_DIR/env.sh" <<'ENVEOF'
export VK_ICD_FILENAMES="$VULKAN_SDK/share/vulkan/icd.d/MoltenVK_icd.json"
export DYLD_LIBRARY_PATH="$VULKAN_SDK/lib:${DYLD_LIBRARY_PATH:-}"
ENVEOF
        elif [[ "$(uname -s)" == "Linux" ]]; then
            # SDK 1.4.3xx keeps the loader in lib/VulkanLoader/lib, older ones in
            # lib/; without the first the vendored loader is never picked up and
            # the system one is used instead.
            cat >> "$VULKAN_DIR/env.sh" <<'ENVEOF'
export LD_LIBRARY_PATH="$VULKAN_SDK/lib/VulkanLoader/lib:$VULKAN_SDK/lib:${LD_LIBRARY_PATH:-}"
ENVEOF
        fi
        echo "==> wrote $VULKAN_DIR/env.sh"
    fi
else
    echo "==> no-vulkan requested, skipping the Vulkan SDK"
fi

# ---------------------------------------------------------------------------
# 1d. Vendor Slang (prebuilt, ~60 MB after pruning)
# ---------------------------------------------------------------------------
# Independent of Vulkan: it compiles shaders for every backend, the software
# one included. A VERSION file records what is installed, so bumping
# SLANG_VERSION replaces it on the next run.
slang_asset() {
    case "$(uname -s)-$(uname -m)" in
        MINGW*-x86_64|MSYS*-x86_64|CYGWIN*-x86_64) echo "windows-x86_64" ;;
        Linux-x86_64)                              echo "linux-x86_64" ;;
        Linux-aarch64)                             echo "linux-aarch64" ;;
        Darwin-arm64)                              echo "macos-aarch64" ;;
        Darwin-x86_64)                             echo "macos-x86_64" ;;
        *)                                         echo "" ;;
    esac
}

SLANG_INSTALLED="$(cat "$SLANG_DIR/VERSION" 2>/dev/null || true)"
SLANG_PLATFORM="$(slang_asset)"

if [[ -z "$SLANG_PLATFORM" ]]; then
    echo "==> WARNING: no Slang release for $(uname -s)-$(uname -m), skipping" >&2
elif [[ "$SLANG_INSTALLED" == "$SLANG_VERSION" ]]; then
    echo "==> Slang $SLANG_VERSION present in $SLANG_DIR"
else
    SLANG_TMP="build/slang-download"
    SLANG_ARCHIVE="$SLANG_TMP/slang-$SLANG_VERSION-$SLANG_PLATFORM.tar.gz"
    mkdir -p "$SLANG_TMP"

    echo "==> Slang $SLANG_VERSION not found${SLANG_INSTALLED:+ (have $SLANG_INSTALLED)}, downloading"
    [[ -f "$SLANG_ARCHIVE" ]] || curl -fL "${VK_CURL_PROGRESS[@]}" \
        "https://github.com/shader-slang/slang/releases/download/v$SLANG_VERSION/slang-$SLANG_VERSION-$SLANG_PLATFORM.tar.gz" \
        -o "$SLANG_ARCHIVE"

    rm -rf "$SLANG_DIR"
    mkdir -p "$SLANG_DIR"
    tar -xzf "$SLANG_ARCHIVE" -C "$SLANG_DIR"

    # releases have shipped both with and without a top-level folder
    if [[ ! -d "$SLANG_DIR/bin" ]]; then
        SLANG_INNER="$(find "$SLANG_DIR" -mindepth 1 -maxdepth 1 -type d | head -1)"
        if [[ -n "$SLANG_INNER" && -d "$SLANG_INNER/bin" ]]; then
            mv "$SLANG_INNER"/* "$SLANG_DIR"/
            rmdir "$SLANG_INNER"
        fi
    fi

    if ! ls "$SLANG_DIR"/bin/slangc* >/dev/null 2>&1; then
        echo "error: unpacking $SLANG_ARCHIVE produced no bin/slangc" >&2
        exit 1
    fi

    # slang-llvm is a JIT (~85 MB) - VALO compiles Slang's C++ output with the
    # normal toolchain instead. gfx is Slang's own graphics test layer, and
    # slangi / slangd / the driver are an interpreter, a language server and a
    # front end nothing here calls.
    rm -f  "$SLANG_DIR"/bin/slang-llvm.* "$SLANG_DIR"/lib/libslang-llvm.* \
           "$SLANG_DIR"/bin/gfx.* "$SLANG_DIR"/lib/gfx.* "$SLANG_DIR"/lib/libgfx.* \
           "$SLANG_DIR"/bin/slangi* "$SLANG_DIR"/bin/slangd* \
           "$SLANG_DIR"/bin/slang.exe "$SLANG_DIR"/bin/slang 2>/dev/null || true
    rm -rf "$SLANG_DIR/share" "$SLANG_DIR/docs" 2>/dev/null || true

    echo "$SLANG_VERSION" > "$SLANG_DIR/VERSION"
    remove_scratch "$SLANG_TMP"
    echo "==> Slang $SLANG_VERSION installed to $SLANG_DIR ($(du -sh "$SLANG_DIR" | cut -f1))"
fi

if [[ "$DEPS_ONLY" == "1" ]]; then
    echo "==> deps: dependencies ready, SDL3 and VALO are built by the parent project"
    exit 0
fi

# ---------------------------------------------------------------------------
# 2. Build SDL3 once (static, PIC so a dynamic VALO can link it)
# ---------------------------------------------------------------------------
if [[ "$REBUILD_SDL" == "1" ]]; then
    echo "==> rebuild-sdl requested, removing $SDL_BUILD_DIR and $SDL_INSTALL_DIR"
    rm -rf "$SDL_BUILD_DIR" "$SDL_INSTALL_DIR"
fi

if [[ ! -f "$SDL_CONFIG_FILE" || ! -f "lib/libSDL3.a" ]]; then
    echo "==> building SDL3 (this only happens once)"
    cmake -S "$SDL_SRC_DIR" -B "$SDL_BUILD_DIR" \
        "${GENERATOR_ARGS[@]}" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$PWD/$SDL_INSTALL_DIR" \
        -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
        -DSDL_SHARED=OFF \
        -DSDL_STATIC=ON \
        -DSDL_TEST_LIBRARY=OFF \
        -DSDL_TESTS=OFF \
        -DSDL_EXAMPLES=OFF \
        -DSDL_INSTALL_DOCS=OFF
    cmake --build "$SDL_BUILD_DIR" --parallel "$JOBS"
    cmake --install "$SDL_BUILD_DIR"
    mkdir -p lib
    cp -f "$SDL_INSTALL_DIR/lib/libSDL3.a" lib/libSDL3.a
    echo "==> SDL3 installed to $SDL_INSTALL_DIR, static lib copied to lib/libSDL3.a"
else
    echo "==> SDL3 already built ($SDL_INSTALL_DIR), skipping"
fi

# ---------------------------------------------------------------------------
# 3. Build VALO + examples
# ---------------------------------------------------------------------------
VALO_SHARED="OFF"
[[ "$LINKAGE" == "dynamic" ]] && VALO_SHARED="ON"

BUILD_DIR="build/$(echo "$BUILD_TYPE" | tr '[:upper:]' '[:lower:]')-$LINKAGE"

if [[ "$CLEAN" == "1" ]]; then
    echo "==> cleaning $BUILD_DIR"
    rm -rf "$BUILD_DIR"
fi

echo "==> configuring VALO  type=$BUILD_TYPE  linkage=$LINKAGE  dir=$BUILD_DIR"
VALO_VULKAN_OPT="ON"
[[ "$WITH_VULKAN" == "0" ]] && VALO_VULKAN_OPT="OFF"

cmake -S . -B "$BUILD_DIR" \
    "${GENERATOR_ARGS[@]}" \
    -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
    -DVALO_SHARED="$VALO_SHARED" \
    -DVALO_VULKAN="$VALO_VULKAN_OPT"

echo "==> building VALO"
cmake --build "$BUILD_DIR" --parallel "$JOBS"

# Keep a stable compile_commands.json at the root for clangd / IDEs.
# cp, not ln -s: MSYS2 without developer mode turns ln -s into a copy anyway,
# and a half-working symlink is worse than an honest copy. Note this only
# refreshes when build.sh runs - .vscode/c_cpp_properties.json points straight
# at the build dir so IntelliSense never sees a stale database.
rm -f compile_commands.json   # may be a symlink from the ln -s era, which cp -f cannot overwrite
cp -f "$BUILD_DIR/compile_commands.json" compile_commands.json

echo
echo "==> done"
echo "    libs:     $(ls lib 2>/dev/null | grep -v '^\.' | tr '\n' ' ')"
echo "    examples: $(ls examples/bin 2>/dev/null | grep -v '^\.' | tr '\n' ' ')"
