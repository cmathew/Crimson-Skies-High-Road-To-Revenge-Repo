#!/usr/bin/env bash
# Builds the Linux player download: dist/CrimsonSkiesRecomp-<version>-Linux-x64.tar.gz
#
# Contents (one top folder CrimsonSkiesRecomp-<version>-Linux-x64/): crimsonskies (the first-start driver), xbe_recomp,
# recipe/ (compile and link recipe, runtime objects, headers, config, xdk), recomplauncher.json, LICENSE,
# THIRD_PARTY_NOTICES.txt, README-linux.txt, licenses/. Never game data or generated code: the game's program is built
# on the player's computer at first start. The version is CMakeLists.txt's project(VERSION).
#
# Usage: tools/make_release_linux.sh [--no-build]
# Environment (defaults suit the development WSL, see work notes):
#   CS_CXX / CS_CC      the clang to build with   (default ~/tools/llvm-19.1.7/bin/clang++ and clang, else PATH)
#   CS_GEN_DIR          a folder with the recompiler's output for the retail xbe (only its image_symbols.h and
#                       hook_exports.h are read, for the recipe's hashes; nothing from it is shipped)
#   CS_XBE_FILE         the retail default.xbe (only its SHA-1 is read, to know which releases to accept)
#   CS_DXC_ROOT         an unpacked linux_dxc_2025_07_14 (headers only; not shipped)
#   CS_DEPS_SDL3, CS_DEPS_VULKAN_HEADERS, CS_DEPS_ZYDIS, CS_DEPS_TOMLPLUSPLUS   local source copies of the
#                       FetchContent dependencies (else CMake downloads them)
#   CS_BUILD_DIR        (default out/build/linux-dist)
#   CS_STRICT_GLIBC=1   fail when a program needs a glibc newer than 2.35 (build on an old image for that)
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT=$(pwd)
NO_BUILD=0
[ "${1:-}" = "--no-build" ] && NO_BUILD=1

VERSION=$(sed -n 's/^project(crimsonskies VERSION \([0-9][0-9.]*\).*/\1/p' CMakeLists.txt | head -1)
[ -n "$VERSION" ] || { echo "no project(crimsonskies VERSION x.y.z) in CMakeLists.txt" >&2; exit 1; }
NAME="CrimsonSkiesRecomp-$VERSION-Linux-x64"
BUILD=${CS_BUILD_DIR:-$ROOT/out/build/linux-dist}
DIST=$ROOT/dist
STAGE=$DIST/$NAME
TGZ=$DIST/$NAME.tar.gz

for t in cmake ninja tar sha256sum nm objdump strip; do command -v $t >/dev/null || { echo "$t not found" >&2; exit 1; }; done
CXXBIN=${CS_CXX:-}; CCBIN=${CS_CC:-}
[ -n "$CXXBIN" ] || { [ -x "$HOME/tools/llvm-19.1.7/bin/clang++" ] && CXXBIN=$HOME/tools/llvm-19.1.7/bin/clang++ || CXXBIN=$(command -v clang++); }
[ -n "$CCBIN" ] || { [ -x "$HOME/tools/llvm-19.1.7/bin/clang" ] && CCBIN=$HOME/tools/llvm-19.1.7/bin/clang || CCBIN=$(command -v clang); }
[ -n "$CXXBIN" ] && [ -n "$CCBIN" ] || { echo "clang not found: install clang 16 or newer or set CS_CXX and CS_CC" >&2; exit 1; }

if [ $NO_BUILD = 0 ]; then
    GEN=${CS_GEN_DIR:-$HOME/cs-linux/gen-fresh}
    XBE=${CS_XBE_FILE:-$HOME/cs-linux/work/default.xbe}
    DXC=${CS_DXC_ROOT:-$HOME/tools/dxc-2025_07_14}
    SDLD=${CS_DEPS_SDL3:-$ROOT/out/build/linux-release/_deps/sdl3-src}
    VKD=${CS_DEPS_VULKAN_HEADERS:-$ROOT/out/build/linux-release/_deps/vulkan_headers-src}
    ZYD=${CS_DEPS_ZYDIS:-$HOME/cs-linux/work/deps/zydis-src}
    TOMLD=${CS_DEPS_TOMLPLUSPLUS:-$HOME/cs-linux/work/deps/tomlplusplus-src}
    args=(-DXBE_BUILD_RECOMP=ON -DXBE_DXC_NO_BAKE=ON -DCMAKE_BUILD_TYPE=Release
          "-DCMAKE_C_COMPILER=$CCBIN" "-DCMAKE_CXX_COMPILER=$CXXBIN"
          "-DXBE_GEN_DIR=$GEN" "-DXBE_FILE=$XBE" "-DXBE_DXC_ROOT=$DXC")
    [ -d "$SDLD" ] && args+=("-DFETCHCONTENT_SOURCE_DIR_SDL3=$SDLD")
    [ -d "$VKD" ] && args+=("-DFETCHCONTENT_SOURCE_DIR_VULKAN_HEADERS=$VKD")
    [ -d "$ZYD" ] && args+=("-DFETCHCONTENT_SOURCE_DIR_ZYDIS=$ZYD")
    [ -d "$TOMLD" ] && args+=("-DFETCHCONTENT_SOURCE_DIR_TOMLPLUSPLUS=$TOMLD")
    cmake --preset linux-release -B "$BUILD" "${args[@]}"
    cmake --build "$BUILD" --target CrimsonSkies_dist
fi
[ -x "$BUILD/dist/crimsonskies" ] && [ -f "$BUILD/dist/recipe/recipe.txt" ] || { echo "no dist folder in $BUILD (build it first)" >&2; exit 1; }
grep -q "^version $VERSION\$" "$BUILD/dist/recipe/recipe.txt" || { echo "the build's recipe is not version $VERSION: rebuild" >&2; exit 1; }

# ---- assemble
rm -rf "$STAGE" "$TGZ"
mkdir -p "$STAGE/licenses"
cp -a "$BUILD/dist/crimsonskies" "$BUILD/dist/xbe_recomp" "$BUILD/dist/recipe" "$STAGE/"
strip --strip-unneeded "$STAGE/crimsonskies" "$STAGE/xbe_recomp"
cp packaging/linux/recomplauncher.json packaging/linux/README-linux.txt "$STAGE/"
cp LICENSE "$STAGE/LICENSE"
{ cat THIRD_PARTY_NOTICES.md; cat packaging/linux/NOTICES-linux.md; } > "$STAGE/THIRD_PARTY_NOTICES.txt"
SDLSRC=$(sed -n 's/^SDL3_SOURCE_DIR:STATIC=//p' "$BUILD/CMakeCache.txt")
[ -f "$SDLSRC/LICENSE.txt" ] || { echo "SDL3's LICENSE.txt not found (SDL3_SOURCE_DIR in the build cache)" >&2; exit 1; }
cp "$SDLSRC/LICENSE.txt" "$STAGE/licenses/SDL3-LICENSE.txt"
find "$STAGE" -type f -name '*.md' -delete   # the xdk's notes stay out

# ---- content check over what will be packed: no game data, no generated code, nothing of the builder's
fail=0
bad=$(cd "$STAGE" && find . -type f | grep -E -i '\.(xbe|iso|xiso|bik|xpr|xwb|xsb|wma|dll|exe)$|x86_recomp\.[0-9]|x86_func_mapping|exports\.def|imports\.def|image_symbols|/generated/|default\.xbe' || true)
[ -z "$bad" ] || { echo "CONTENT-CHECK: forbidden file names:"; echo "$bad"; fail=1; }
big=$(find "$STAGE" -type f -size +40M || true)
[ -z "$big" ] || { echo "CONTENT-CHECK: unexpectedly large files: $big"; fail=1; }
# generated code defines the mapping tables and thousands of __imp__sub_* functions; the runtime's objects (and the
# game's hooks, which define a few dozen sub_* of their own) only reference them
gen=$(cd "$STAGE" && for o in recipe/objs/*.o; do
    nm --defined-only "$o" 2>/dev/null | grep -E ' [A-Za-z] (X86FuncMappings|X86Continuations|X86CodeBase|X86CodeEnd|X86EntryPoint)$' | sed "s|^|$o: |"
    n=$(nm --defined-only "$o" 2>/dev/null | grep -cE ' [A-Za-z] __imp__sub_[0-9A-Fa-f]{8}$' || true)
    [ "${n:-0}" -le 50 ] || echo "$o: $n __imp__sub_ functions defined"
done)
[ -z "$gen" ] || { echo "CONTENT-CHECK: generated code defined in the runtime objects:"; echo "$gen" | head; fail=1; }
leak=$(grep -rlaF -e "$HOME" "$STAGE" || true)
[ -z "$leak" ] || { echo "CONTENT-CHECK: the builder's home folder ($HOME) appears in:"; echo "$leak"; fail=1; }
for f in crimsonskies xbe_recomp; do file "$STAGE/$f" 2>/dev/null | grep -q 'ELF 64-bit' || { echo "$f is not a 64-bit ELF"; fail=1; }; done
[ $fail = 0 ] || { echo "CONTENT-CHECK: FAILED, nothing packed"; exit 1; }
echo "CONTENT-CHECK: clean ($(cd "$STAGE" && find . -type f | wc -l) files)"

# ---- glibc ceiling of the programs (the objects are linked on the player's machine, against its own libc)
maxg=$(for f in crimsonskies xbe_recomp; do objdump -T "$STAGE/$f" | grep -o 'GLIBC_[0-9.]*' ; done | sed 's/GLIBC_//' | sort -V | tail -1)
echo "glibc needed by the programs: ${maxg:-none} (baseline 2.35)"
if [ -n "$maxg" ] && [ "$(printf '%s\n2.35\n' "$maxg" | sort -V | tail -1)" != "2.35" ]; then
    if [ "${CS_STRICT_GLIBC:-0}" = 1 ]; then echo "needs glibc $maxg > 2.35: build on ubuntu:22.04" >&2; exit 1; fi
    echo "WARNING: needs glibc $maxg, newer than the 2.35 baseline; the release build must be made on an old image (ubuntu:22.04)"
fi

# ---- pack, then check the archive itself
SRC_EPOCH=$(git log -1 --format=%ct 2>/dev/null || date +%s)
(cd "$DIST" && tar --owner=0 --group=0 --numeric-owner --sort=name --mtime="@$SRC_EPOCH" -czf "$TGZ" "$NAME")
listing=$(tar -tzf "$TGZ")
echo "$listing" | grep -E '^/|(^|/)\.\.(/|$)' && { echo "archive has absolute or .. paths" >&2; exit 1; }
tops=$(echo "$listing" | cut -d/ -f1 | sort -u)
[ "$tops" = "$NAME" ] || { echo "archive has more than one top folder: $tops" >&2; exit 1; }
echo "$listing" | grep -q "^$NAME/recomplauncher.json\$" || { echo "recomplauncher.json missing at the top" >&2; exit 1; }
python3 -c "import json,sys; json.load(open('$STAGE/recomplauncher.json'))" || { echo "recomplauncher.json is not valid JSON" >&2; exit 1; }
echo "$(echo "$listing" | wc -l) entries, $(du -h "$TGZ" | cut -f1)"
sha256sum "$TGZ"
