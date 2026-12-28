#!/bin/bash
# The macOS port's libraries built from their upstream sources (docs/macos-port.md#ci), for a Mac whose Homebrew has
# no bottles: Homebrew stopped building them for Intel macOS (Tier 3 since September 2026), so on macos-15-intel a
# `brew install` of them builds 23 formulae from source (cmake, python, and FFmpeg's encoders among them) and never
# finished in CI after 2026-12-11. The same libraries the .app bundles from Homebrew on arm64, at Homebrew's versions
# and from the tarballs its formulas name (each checked against its sha256):
#
# - SDL3 and sdl2-compat (SDL2's API on SDL3, what Homebrew's `sdl2` is);
# - OpenAL Soft;
# - libogg and libvorbis;
# - FFmpeg, LGPL (Homebrew's is a GPL build with external encoders): every native decoder, demuxer and parser, no
#   encoders, muxers, filters, devices, network or programs; avformat, avcodec, avutil, swscale and swresample, the
#   five the movies and the user tracks load. nasm (built here, not installed) for its x86 assembly;
# - shaderc (with glslang, SPIRV-Tools and SPIRV-Headers at the revisions of its DEPS file) and SPIRV-Cross (static,
#   as Homebrew's), the Metal renderer's shader compilers.
#
# Each library's install name is its absolute path in PREFIX, as Homebrew's are, so that tools/bundle-dylibs.py finds
# and copies them into the .app as it does Homebrew's. Then port/linux's CMake finds them by PKG_CONFIG_PATH.
#
# usage: build-deps.sh PREFIX  (for the machine's own architecture)
# Needs Xcode's command line tools, cmake, pkg-config (pkgconf) and python3; all are on GitHub's macOS runners.
set -euo pipefail

prefix=$1
arch=$(uname -m)
mkdir -p "$prefix"
prefix=$(cd "$prefix" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
jobs=$(sysctl -n hw.ncpu)

# the build machine's macOS, as port/macos/bundle.cmake's LSMinimumSystemVersion (and Homebrew's bottles)
MACOSX_DEPLOYMENT_TARGET=$(sw_vers -productVersion | sed -E 's/^([0-9]+).*/\1.0/')
export MACOSX_DEPLOYMENT_TARGET
# only this prefix's packages: none of Homebrew's in /usr/local or /opt/homebrew
export PKG_CONFIG_LIBDIR="$prefix/lib/pkgconfig"
unset PKG_CONFIG_PATH
export PATH="$work/tools/bin:$PATH"

# fetch NAME URL SHA256: the tarball, checked, unpacked into $work/NAME
fetch() {
  local name=$1 url=$2 sum=$3 file="$work/$1.tar"
  echo "== $name: $url"
  curl -fsSL --retry 3 --retry-delay 5 -o "$file" "$url"
  echo "$sum  $file" | shasum -a 256 -c -
  mkdir -p "$work/$name"
  tar -xf "$file" -C "$work/$name" --strip-components 1
  rm "$file"
}

# cmake_build NAME ARGS...: $work/NAME configured, built and installed into the prefix
cmake_build() {
  local name=$1
  shift
  cmake -S "$work/$name" -B "$work/$name/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" \
    -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_INSTALL_NAME_DIR="$prefix/lib" -DCMAKE_BUILD_WITH_INSTALL_NAME_DIR=ON \
    -DCMAKE_OSX_ARCHITECTURES="$arch" -DCMAKE_PREFIX_PATH="$prefix" -DCMAKE_IGNORE_PREFIX_PATH="/usr/local;/opt/homebrew" \
    -DCMAKE_FIND_FRAMEWORK=LAST -Wno-dev "$@" > "$work/$name.configure.log" || { cat "$work/$name.configure.log"; exit 1; }
  cmake --build "$work/$name/build" -j "$jobs" > "$work/$name.build.log" 2>&1 || { tail -100 "$work/$name.build.log"; exit 1; }
  cmake --install "$work/$name/build" > /dev/null
}

# autotools_build NAME CONFIGURE-ARGS...
autotools_build() {
  local name=$1
  shift
  (cd "$work/$name" && ./configure --prefix="$prefix" "$@" > "$work/$name.configure.log" 2>&1) \
    || { tail -100 "$work/$name.configure.log"; exit 1; }
  make -C "$work/$name" -j "$jobs" > "$work/$name.build.log" 2>&1 || { tail -100 "$work/$name.build.log"; exit 1; }
  make -C "$work/$name" install > /dev/null
}

SECONDS=0
step() { echo "== $1 ($SECONDS s)"; }

step libogg
fetch libogg https://ftp.osuosl.org/pub/xiph/releases/ogg/libogg-1.3.6.tar.gz \
  83e6704730683d004d20e21b8f7f55dcb3383cdf84c0daedf30bde175f774638
cmake_build libogg -DBUILD_SHARED_LIBS=ON -DBUILD_TESTING=OFF -DINSTALL_DOCS=OFF

step libvorbis
fetch libvorbis https://ftp.osuosl.org/pub/xiph/releases/vorbis/libvorbis-1.3.7.tar.xz \
  b33cc4934322bcbf6efcbacf49e3ca01aadbea4114ec9589d1b1e9d20f72954b
# Apple's linker no longer takes -force_cpusubtype_ALL (Homebrew's formula takes it out the same way)
sed -i '' 's/ -force_cpusubtype_ALL//' "$work/libvorbis/configure"
autotools_build libvorbis --disable-static --disable-docs --disable-examples \
  --disable-oggtest --with-ogg="$prefix"

step "OpenAL Soft"
fetch openal-soft https://openal-soft.org/openal-releases/openal-soft-1.25.2.tar.bz2 \
  1dbaac44e7579d5bc8847ca8db4b2e8b9fd3961041f35ee20def4958301e1089
cmake_build openal-soft -DALSOFT_EXAMPLES=OFF -DALSOFT_UTILS=OFF -DALSOFT_NO_CONFIG_UTIL=ON -DALSOFT_TESTS=OFF \
  -DALSOFT_BACKEND_PORTAUDIO=OFF -DALSOFT_BACKEND_PULSEAUDIO=OFF -DALSOFT_BACKEND_JACK=OFF \
  -DALSOFT_BACKEND_PIPEWIRE=OFF -DALSOFT_BACKEND_SNDIO=OFF -DALSOFT_BACKEND_SDL2=OFF -DALSOFT_BACKEND_SDL3=OFF

step SDL3
fetch sdl3 https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz \
  60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
cmake_build sdl3 -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF

step sdl2-compat
fetch sdl2-compat https://github.com/libsdl-org/sdl2-compat/releases/download/release-2.32.76/sdl2-compat-2.32.76.tar.gz \
  36494b2094f0db24abdc8881c00ac584dc2e2b610d32cb2ffcd6aeac61eea936
# it finds SDL3 by dlopen, by this rpath when it isn't bundled (Homebrew's sets the same)
cmake_build sdl2-compat -DSDL2COMPAT_TESTS=OFF -DSDL2COMPAT_STATIC=OFF -DCMAKE_INSTALL_RPATH="$prefix/lib"
[ -e "$prefix/lib/pkgconfig/sdl2.pc" ] || ln -s sdl2-compat.pc "$prefix/lib/pkgconfig/sdl2.pc"

if [ "$arch" = x86_64 ]; then
  step nasm
  fetch nasm https://www.nasm.us/pub/nasm/releasebuilds/3.02/nasm-3.02.tar.xz \
    87336eba53b4acfe917424ab5d500d2b0054d9f5148d35c2273ccf2cfb712f0d
  (cd "$work/nasm" && ./configure --prefix="$work/tools" > "$work/nasm.configure.log" 2>&1) \
    || { tail -100 "$work/nasm.configure.log"; exit 1; }
  make -C "$work/nasm" -j "$jobs" install > "$work/nasm.build.log" 2>&1 || { tail -100 "$work/nasm.build.log"; exit 1; }
fi

step FFmpeg
fetch ffmpeg https://ffmpeg.org/releases/ffmpeg-9.1.tar.xz \
  1a4d394ae63d190a526cd052eb4415c156b5c5e2df37efab41a7de0b8fde2433
# nothing found on its own (--disable-autodetect): the system's zlib and bzip2 (compressed QuickTime headers, some
# demuxers) asked for by name; not iconv (only subtitles' character sets: macOS's libiconv didn't link)
autotools_build ffmpeg --cc=clang --cxx=clang++ --enable-shared --disable-static --disable-programs --disable-doc \
  --disable-avdevice --disable-avfilter --disable-network --disable-encoders --disable-muxers --disable-autodetect \
  --enable-pthreads --enable-zlib --enable-bzlib

step shaderc
fetch shaderc https://github.com/google/shaderc/archive/refs/tags/v2026.5.tar.gz \
  3fc77a44b18ab866009575675fb0cfd0c2953677d78d78e99b787f898c8b0d4b
# its DEPS file's revisions, where its third_party/CMakeLists.txt looks for them
fetch shaderc/third_party/glslang \
  https://github.com/KhronosGroup/glslang/archive/d1af4663be4afac702c852479b233a93272165b9.tar.gz \
  74806a9792383a064bff66be49fa205aaef241a13b4fb517ccb3a41b0a089413
fetch shaderc/third_party/spirv-tools \
  https://github.com/KhronosGroup/SPIRV-Tools/archive/bae21b0eccf2959ae63addd37723403a30eb1070.tar.gz \
  a8dc95612d2d8f75b3b5a71030043f3bfb72e5038c446d6ca49a997b50482521
fetch shaderc/third_party/spirv-headers \
  https://github.com/KhronosGroup/SPIRV-Headers/archive/fb1379425b16e58dcbdda7be0f8604a7f5cdce78.tar.gz \
  392a1bdee677e72186fa1bebca50231bc66a3c266ea3288a8aec5f2ff61e0074
# as Homebrew's formula: glslang's and SPIRV-Tools' own files aren't installed (shaderc_shared has them inside), and
# the line that breaks that (google/shaderc#1413) goes
sed -i '' -e 's/\${SHADERC_SKIP_INSTALL}/ON/' -e '/set(GLSLANG_ENABLE_INSTALL \$<NOT:\${SKIP_GLSLANG_INSTALL}>)/d' \
  "$work/shaderc/third_party/CMakeLists.txt"
cmake_build shaderc -DSHADERC_SKIP_TESTS=ON -DSHADERC_SKIP_EXAMPLES=ON -DSHADERC_SKIP_COPYRIGHT_CHECK=ON \
  -DSKIP_GLSLANG_INSTALL=ON -DSKIP_SPIRV_TOOLS_INSTALL=ON -DSKIP_GOOGLETEST_INSTALL=ON -DSPIRV_SKIP_TESTS=ON \
  -DSPIRV_SKIP_EXECUTABLES=ON -DENABLE_GLSLANG_BINARIES=OFF -DSPIRV_TOOLS_BUILD_STATIC=ON \
  -DPython3_EXECUTABLE="$(command -v python3)"

step SPIRV-Cross
fetch spirv-cross https://github.com/KhronosGroup/SPIRV-Cross/archive/refs/tags/vulkan-sdk-1.4.370.0.tar.gz \
  b18cbcbc564ba21853e2d77956de949157cf70cf50928a7f97a5287e70494093
cmake_build spirv-cross -DSPIRV_CROSS_CLI=OFF -DSPIRV_CROSS_ENABLE_TESTS=OFF -DSPIRV_CROSS_SHARED=OFF \
  -DSPIRV_CROSS_STATIC=ON

step done
for pc in sdl2 sdl3 openal vorbisfile ogg libavformat libavcodec libavutil libswscale libswresample shaderc \
  spirv-cross-c; do
  printf '%-14s %s\n' "$pc" "$(pkg-config --modversion "$pc")"
done
for lib in "$prefix"/lib/*.dylib; do
  [ -L "$lib" ] || { echo "-- $lib"; otool -L "$lib" | tail -n +2; }
done
