#!/bin/sh
# Build the FFmpeg libraries for the browser's video decoder. Only LGPL parts are enabled.
# Emscripten must be on PATH, or EMXX must name its em++.
# Usage: sh wasm/build_ffmpeg.sh build/ffmpeg-wasm
set -eu

version=ffmpeg-7.1.1
hash=733984395e0dbbe5c046abda2dc49a5544e7e0e1e2366bba849222ae9e3a03b1
if [ -x "${EMXX:-}" ]; then
    PATH=$(cd "$(dirname "$EMXX")" && pwd):$PATH
fi
verify() {
    if command -v sha256sum >/dev/null; then
        echo "$hash  $version.tar.xz" | sha256sum -c -
    else
        echo "$hash  $version.tar.xz" | shasum -a 256 -c -
    fi
}
mkdir -p "$1"
cd "$1"
rm -f .built
# Releases attach this archive, so keep it beside the libraries.
if ! verify >/dev/null 2>&1; then
    curl --retry 3 -fsSL "https://ffmpeg.org/releases/$version.tar.xz" -o "$version.tar.xz"
    verify
fi
rm -rf "$version"
tar -xJf "$version.tar.xz"
cd "$version"
./configure --cc=emcc --cxx=em++ --ar=emar --ranlib=emranlib --nm=emnm \
    --enable-cross-compile --target-os=none --arch=x86_32 --cpu=generic \
    --disable-everything --disable-autodetect --disable-asm --disable-inline-asm --disable-x86asm \
    --disable-stripping --disable-programs --disable-doc --disable-debug --disable-network \
    --disable-pthreads --disable-avdevice --disable-avfilter --disable-swresample --disable-postproc \
    --disable-runtime-cpudetect \
    --enable-demuxer=mov,matroska,avi,flv,asf,mpegps,mpegts,mpegvideo,ogg,m4v \
    --enable-decoder=h264,mpeg4,msmpeg4v1,msmpeg4v2,msmpeg4v3,flv,vp6,vp6f,vp6a,vp8,vp9,wmv1,wmv2,wmv3,vc1,mpeg1video,mpeg2video,h263,theora \
    --enable-parser=h264,mpeg4video,mpegvideo,vp8,vp9,vc1,h263 --enable-bsf=vp9_superframe_split \
    --extra-cflags="-O3 -msimd128" --optflags=-O3
# H.264 needs the film grain helper, which this configuration leaves out of the library.
make -j"${JOBS:-4}" libavformat/libavformat.a libavcodec/libavcodec.a libswscale/libswscale.a \
    libavutil/libavutil.a libavcodec/aom_film_grain.o
touch ../.built
