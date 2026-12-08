#!/usr/bin/env bash
set -euo pipefail

cd -- "$(dirname -- "${BASH_SOURCE[0]}")"

# Edit this section when changing libraries.
use_raylib=false
use_vma=true
c_standard=c99
vendor_include_dirs=(vendor/cglm/include vendor/cglm/include/cglm vendor/volk vendor/vulkan-headers/include)
vendor_sources=(vendor/volk/volk.c)
extra_cflags=(-DVK_NO_PROTOTYPES -Wall)
libs=(-ldl)

# Example: prebuilt library
# vendor_include_dirs+=(vendor/foo/include)
# libs+=(vendor/foo/lib/libfoo.a)

# Optional Vulkan loader via volk (do not also link -lvulkan):
# vendor_include_dirs+=(vendor/volk vendor/vulkan-headers/include)
# vendor_sources+=(vendor/volk/volk.c)
# extra_cflags+=(-DVK_NO_PROTOTYPES)
# libs+=(-ldl)
# Alternatively, for direct Vulkan loader linkage:
# vendor_include_dirs+=(vendor/vulkan-headers/include)
# libs+=(-lvulkan)

mode=${1:-debug}
mode=${mode,,}
if (( $# > 1 )) || [[ $mode != debug && $mode != release ]]; then
    printf 'Usage: %s [debug|release]\n' "${0##*/}" >&2
    exit 1
fi

compiler=${CC:-gcc}
flags=("-std=$c_standard" -Wpedantic)
if [[ $mode == debug ]]; then
    # Instrument the game in debug only; the same flags also reach the linker.
    flags+=(-O0 -g3 -fno-omit-frame-pointer -fsanitize=address,undefined)
else
    flags+=(-O2 -DNDEBUG)
fi
flags+=("${extra_cflags[@]}")

default_system_libs=()
if [[ $use_raylib == true ]]; then
    vendor_include_dirs+=(vendor/raylib/src vendor/raylib/src/external/glfw/include)
    default_system_libs=(-lGL -lm -pthread -ldl -lrt -lX11)
else
    vendor_include_dirs+=(vendor/glfw/include)
fi
if [[ $use_vma == true ]]; then
    vendor_include_dirs+=(vendor/vma/include vendor/vulkan-headers/include)
fi
system_libs=("${default_system_libs[@]}")
if [[ -n ${BUILD_LINK_FLAGS:-} ]]; then
    read -r -a system_libs <<< "$BUILD_LINK_FLAGS"
fi

includes=()
for dir in "${vendor_include_dirs[@]}"; do
    includes+=("-I$dir")
done
sources=()
while IFS= read -r -d '' path; do
    if [[ -d $path ]]; then
        includes+=("-I$path")
    else
        sources+=("$path")
    fi
done < <(
    find . \( -name vendor -o -name build -o -name .git \) -prune -o \
        \( -type d -o -type f -name '*.c' \) -print0
)
if (( ${#sources[@]} == 0 )); then
    printf 'No C source files found\n' >&2
    exit 1
fi

mkdir -p build
exec 9>build/.build.lock
flock 9

if [[ $use_raylib == true ]]; then
    # The bundled archive targets x86-64 Linux. Build raylib from source for other targets.
    raylib=vendor/raylib/src/libraylib.a
    target=$("$compiler" -dumpmachine)
    if [[ $target != x86_64*-linux* || ! -f $raylib ]]; then
        cmake -S vendor/raylib -B build/raylib-linux \
            -DCMAKE_C_COMPILER="$compiler" -DCMAKE_BUILD_TYPE=Release \
            -DBUILD_EXAMPLES=OFF -DBUILD_SHARED_LIBS=OFF \
            -DUSE_EXTERNAL_GLFW=OFF \
            -DGLFW_BUILD_X11=ON -DGLFW_BUILD_WAYLAND=OFF
        cmake --build build/raylib-linux --target raylib --parallel
        raylib=build/raylib-linux/raylib/libraylib.a
    fi
    window_libs=("$raylib")
else
    glfw_dir=build/vendor/glfw
    cmake -S vendor/glfw -B "$glfw_dir" \
        -DCMAKE_C_COMPILER="$compiler" -DCMAKE_BUILD_TYPE=Release \
        -DGLFW_LIBRARY_TYPE=STATIC -DGLFW_BUILD_EXAMPLES=OFF \
        -DGLFW_BUILD_TESTS=OFF -DGLFW_BUILD_DOCS=OFF -DGLFW_INSTALL=OFF
    cmake --build "$glfw_dir" --target glfw --parallel
    window_libs=("$glfw_dir/src/libglfw3.a" -lm -pthread -lrt)
fi

vma_libs=()
if [[ $use_vma == true ]]; then
    vma_dir=build/vendor/vma
    vma_archive=$vma_dir/libvma.a
    mkdir -p "$vma_dir"
    if [[ ! -f $vma_archive ]] ||
       [[ -n $(find vendor/vma/include vendor/vulkan-headers/include vendor/vma_impl.cpp -type f -newer "$vma_archive" -print -quit) ]]; then
        rm -f -- "$vma_dir/libvma.tmp.a"
        "${CXX:-g++}" -std=c++17 -O2 -Ivendor/vma/include -Ivendor/vulkan-headers/include \
            -c vendor/vma_impl.cpp -o "$vma_dir/vma_impl.o"
        "${AR:-ar}" rcs "$vma_dir/libvma.tmp.a" "$vma_dir/vma_impl.o"
        mv -f -- "$vma_dir/libvma.tmp.a" "$vma_archive"
    fi
    vma_libs+=("$vma_archive" -lstdc++)
fi

trap 'rm -f -- build/.app.tmp build/.compile_flags.tmp build/.compile_commands.tmp' EXIT
"$compiler" "${flags[@]}" "${includes[@]}" "${sources[@]}" "${vendor_sources[@]}" \
    "${window_libs[@]}" "${libs[@]}" "${vma_libs[@]}" "${system_libs[@]}" -o build/.app.tmp
printf '%s\n' "${flags[@]}" "${includes[@]}" > build/.compile_flags.tmp
mv -f -- build/.compile_flags.tmp compile_flags.txt
# Tell clangd which .c files belong to this project, not just their flags.
python3 - "$compiler" "${flags[@]}" "${includes[@]}" -- "${sources[@]}" > build/.compile_commands.tmp <<'PYTHON'
import json
import os
import sys

compiler, *args = sys.argv[1:]
split = args.index("--")
flags, sources = args[:split], args[split + 1:]
directory = os.getcwd()
json.dump([
    {
        "directory": directory,
        "file": os.path.abspath(source),
        "arguments": [compiler, *flags, "-c", source],
    }
    for source in sources
], sys.stdout, indent=2)
print()
PYTHON
mv -f -- build/.compile_commands.tmp compile_commands.json
mv -f -- build/.app.tmp build/app
glslc --target-env=vulkan1.3 shaders/triangle.vert -o shaders/triangle.vert.spv
glslc --target-env=vulkan1.3 shaders/triangle.frag -o shaders/triangle.frag.spv
printf 'Built build/app (%s)\n' "$mode"
