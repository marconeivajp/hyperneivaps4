#!/bin/bash
# libcurl 8.11.0 para Windows (estática, MinGW 64 bits) com o Schannel: o TLS do próprio Windows, que
# confia nos certificados do sistema. O CMake e o Ninja são os do Android SDK.
# Rodar no MSYS2 MINGW64: bash windows/libs/compilar_curl.sh
set -e
LIBS=/c/Users/Marco/source/repos/teste3/windows_libs
FONTE=/c/Users/Marco/source/repos/teste3/android_libs/src/curl-8.11.0
CMAKE=/c/Android/Sdk/cmake/3.22.1/bin/cmake.exe; NINJA=C:/Android/Sdk/cmake/3.22.1/bin/ninja.exe
export PATH=/mingw64/bin:/usr/bin:$PATH
B=$LIBS/build/curl
rm -rf $B && mkdir -p $B
"$CMAKE" -S "$(cygpath -m $FONTE)" -B "$(cygpath -m $B)" -G Ninja -DCMAKE_MAKE_PROGRAM=$NINJA \
  -DCMAKE_C_COMPILER=C:/msys64/mingw64/bin/gcc.exe -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$(cygpath -m $LIBS)" \
  -DBUILD_SHARED_LIBS=OFF -DBUILD_STATIC_LIBS=ON -DBUILD_CURL_EXE=OFF -DBUILD_TESTING=OFF -DBUILD_LIBCURL_DOCS=OFF -DBUILD_MISC_DOCS=OFF -DENABLE_CURL_MANUAL=OFF \
  -DCURL_USE_SCHANNEL=ON -DCURL_USE_OPENSSL=OFF -DCURL_USE_LIBPSL=OFF -DUSE_LIBIDN2=OFF -DUSE_WIN32_IDN=ON -DCURL_USE_LIBSSH2=OFF \
  -DCURL_BROTLI=OFF -DCURL_ZSTD=OFF -DUSE_NGHTTP2=OFF -DCURL_DISABLE_LDAP=ON -DCURL_ZLIB=ON > $B/configurar.log 2>&1 || { tail -20 $B/configurar.log; exit 1; }
"$CMAKE" --build "$(cygpath -m $B)" --parallel 4 > $B/compilar.log 2>&1 || { grep -m5 -B3 error $B/compilar.log; exit 1; }
"$CMAKE" --install "$(cygpath -m $B)" > $B/instalar.log 2>&1
echo "curl windows: $(ls -la $LIBS/lib/libcurl.a)"
