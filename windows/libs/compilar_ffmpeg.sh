#!/bin/bash
# FFmpeg 5.0 para Windows (MinGW 64 bits): a mesma API do PS4 e do Android, com a configuração do
# Android (codificadores do editor de vídeo, HTTPS/HLS) e o que o MSYS2 já tem (OpenSSL, libass...).
# Rodar no MSYS2 MINGW64: bash windows/libs/compilar_ffmpeg.sh
set -e
LIBS=/c/Users/Marco/source/repos/teste3/windows_libs
FONTE=/c/Users/Marco/source/repos/teste3/windows_libs/src/ffmpeg-5.0   # cópia com o mathops.h corrigido (binutils novo)
B=$LIBS/build/ffmpeg
export PATH=/mingw64/bin:/usr/bin:$PATH
rm -rf $B && mkdir -p $B && cd $B
# GCC 14+ trata como erro o que o FFmpeg 5.0 só avisava
CF="-O2 -Wno-error=incompatible-pointer-types -Wno-error=int-conversion -Wno-error=implicit-function-declaration"
$FONTE/configure --prefix=$LIBS --target-os=mingw32 --arch=x86_64 \
  --extra-cflags="$CF" --pkg-config-flags=--static \
  --disable-shared --enable-static \
  --disable-programs --disable-debug --disable-doc --disable-avdevice --disable-vulkan \
  --disable-encoders --enable-encoder=mpeg4,aac,mjpeg,png,pcm_s16le \
  --disable-muxers --enable-muxer=mp4,mov,matroska,ipod,adts,wav \
  --enable-swscale --enable-swresample --enable-network \
  --disable-protocols --enable-protocol=file,http,https,ftp,tcp,udp,rtmp,tls,hls,crypto,data,pipe,httpproxy \
  --enable-openssl --enable-zlib --enable-bzlib --enable-libass --enable-libfreetype --enable-libfribidi \
  --enable-d3d11va --enable-dxva2 > configurar.log 2>&1 || { tail -20 configurar.log; exit 1; }
make -j4 > compilar.log 2>&1 || { grep -m5 -B3 -E 'error|Error' compilar.log; exit 1; }
make install > instalar.log 2>&1
echo "ffmpeg windows: $(ls $LIBS/lib/libav*.a | wc -l) bibliotecas"
