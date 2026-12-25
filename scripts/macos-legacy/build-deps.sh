#!/bin/bash
# Builds Pheme's native dependencies for the legacy macOS target:
# x86_64 only, macOS 10.13 High Sierra or later (e.g. MacBook Air 2010).
# Homebrew bottles target the runner's macOS and would not load on 10.13,
# so everything that ships inside the app is compiled here.
#
# Usage: build-deps.sh PREFIX
set -euo pipefail

PREFIX="$1"
export MACOSX_DEPLOYMENT_TARGET=10.13
ARCH=x86_64
JOBS=$(sysctl -n hw.ncpu)
SRC="$PREFIX/src"
mkdir -p "$SRC"

export CFLAGS="-arch $ARCH -mmacosx-version-min=$MACOSX_DEPLOYMENT_TARGET -O2"
export CXXFLAGS="$CFLAGS"
export LDFLAGS="-arch $ARCH -mmacosx-version-min=$MACOSX_DEPLOYMENT_TARGET"
export PKG_CONFIG_PATH="$PREFIX/lib/pkgconfig"

OPENSSL_VER=3.0.15
OPUS_VER=1.5.2
SDL2_VER=2.30.9
SDL2_TTF_VER=2.22.0
FREETYPE_VER=2.13.3
FFMPEG_VER=7.1

fetch() { # url dir
    local url="$1" dir="$2"
    if [ ! -d "$SRC/$dir" ]; then
        curl -fsSL "$url" | tar -xz -C "$SRC"
    fi
    cd "$SRC/$dir"
}

# Absolute install names, like FFmpeg's: CMake's default is @rpath/..., which
# macdeployqt can't find in PREFIX, so the library would be left out of the app.
cmake_build() { # extra cmake args...
    cmake -S . -B build -G "Unix Makefiles" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$PREFIX" \
        -DCMAKE_INSTALL_NAME_DIR="$PREFIX/lib" \
        -DCMAKE_OSX_ARCHITECTURES=$ARCH \
        -DCMAKE_OSX_DEPLOYMENT_TARGET=$MACOSX_DEPLOYMENT_TARGET \
        -DCMAKE_PREFIX_PATH="$PREFIX" \
        "$@"
    cmake --build build -j "$JOBS"
    cmake --install build
}

echo "::group::OpenSSL $OPENSSL_VER"
fetch "https://github.com/openssl/openssl/releases/download/openssl-$OPENSSL_VER/openssl-$OPENSSL_VER.tar.gz" "openssl-$OPENSSL_VER"
# Static: linked into the app, nothing extra to bundle
./Configure darwin64-x86_64-cc no-shared no-tests --prefix="$PREFIX" --libdir=lib \
    -mmacosx-version-min=$MACOSX_DEPLOYMENT_TARGET
make -j "$JOBS"
make install_sw
echo "::endgroup::"

echo "::group::Opus $OPUS_VER"
fetch "https://downloads.xiph.org/releases/opus/opus-$OPUS_VER.tar.gz" "opus-$OPUS_VER"
cmake_build -DBUILD_SHARED_LIBS=OFF -DOPUS_BUILD_PROGRAMS=OFF -DOPUS_BUILD_TESTING=OFF
echo "::endgroup::"

echo "::group::SDL2 $SDL2_VER"
fetch "https://github.com/libsdl-org/SDL/releases/download/release-$SDL2_VER/SDL2-$SDL2_VER.tar.gz" "SDL2-$SDL2_VER"
cmake_build -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST=OFF
echo "::endgroup::"

echo "::group::FreeType $FREETYPE_VER"
fetch "https://download.savannah.gnu.org/releases/freetype/freetype-$FREETYPE_VER.tar.gz" "freetype-$FREETYPE_VER"
cmake_build -DBUILD_SHARED_LIBS=OFF -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
    -DFT_DISABLE_ZLIB=ON -DFT_DISABLE_BZIP2=ON -DFT_DISABLE_PNG=ON \
    -DFT_DISABLE_HARFBUZZ=ON -DFT_DISABLE_BROTLI=ON
echo "::endgroup::"

echo "::group::SDL2_ttf $SDL2_TTF_VER"
fetch "https://github.com/libsdl-org/SDL_ttf/releases/download/release-$SDL2_TTF_VER/SDL2_ttf-$SDL2_TTF_VER.tar.gz" "SDL2_ttf-$SDL2_TTF_VER"
cmake_build -DBUILD_SHARED_LIBS=ON -DSDL2TTF_VENDORED=OFF -DSDL2TTF_HARFBUZZ=OFF -DSDL2TTF_SAMPLES=OFF
echo "::endgroup::"

echo "::group::FFmpeg $FFMPEG_VER"
fetch "https://ffmpeg.org/releases/ffmpeg-$FFMPEG_VER.tar.gz" "ffmpeg-$FFMPEG_VER"
# Only what streaming needs: H.264/HEVC decoding, with VideoToolbox hardware decode.
# Software decoders stay in as the fallback when VideoToolbox can't decode.
./configure --prefix="$PREFIX" \
    --arch=$ARCH --cc=clang \
    --extra-cflags="-mmacosx-version-min=$MACOSX_DEPLOYMENT_TARGET" \
    --extra-ldflags="-mmacosx-version-min=$MACOSX_DEPLOYMENT_TARGET" \
    --enable-shared --disable-static \
    --disable-programs --disable-doc --disable-debug \
    --disable-avdevice --disable-avfilter --disable-swresample --disable-network \
    --disable-everything \
    --enable-decoder=h264,hevc \
    --enable-parser=h264,hevc \
    --enable-videotoolbox \
    --enable-hwaccel=h264_videotoolbox,hevc_videotoolbox \
    --disable-securetransport --disable-iconv --disable-lzma --disable-bzlib \
    --disable-sdl2 --disable-xlib --disable-libxcb
make -j "$JOBS"
make install
echo "::endgroup::"

rm -rf "$SRC"
echo "Dependencies installed in $PREFIX"
