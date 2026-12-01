#!/bin/bash
# Compila o Hyper Neiva para Windows (64 bits) com o MinGW do MSYS2, no mesmo padrão do Android:
# o código do app é o mesmo do PS4, e a plataforma vem de android/hn_plat (SDL2, POSIX) mais as
# adaptações de windows/hn_win (sockets, caminhos, rede). Uso (no bash do MSYS2 ou Git Bash):
#   windows/compilar.sh [modulo ...]     # sem argumentos, compila o que mudou e liga
#   SO_ERROS=1 windows/compilar.sh       # só lista o primeiro erro de cada módulo
# Saída: windows/saida/HyperNeiva.exe com as DLLs e a pasta app0 (assets).
cd "$(dirname "$0")/.." || exit 1
RAIZ=$(pwd); WIN=$RAIZ/windows; OBJ=$WIN/obj; SAIDA=$WIN/saida
export PATH=/c/msys64/mingw64/bin:$PATH
MINGW=/c/msys64/mingw64
LIBS=${LIBS:-/c/Users/Marco/source/repos/teste3/windows_libs}   # FFmpeg 5.0 e libcurl (windows/libs/compilar_*.sh)
mkdir -p "$OBJ" "$SAIDA"

VERSAO=${VERSAO:-4.24}
NUM=$(awk "BEGIN{printf \"%d\", $VERSAO*100+0.5}")

# Módulos: a mesma lista do build.bat (jailbreak e kernelrw são só do PS4)
C_APP=$(grep '^set "c_files=' build.bat | sed 's/^set "c_files=\(.*\)"/\1/' | tr ' ' '\n' | grep -v -E '^(jailbreak|kernelrw)$' | tr -d '\r')
CPP_APP=$(grep '^set "cpp_files=' build.bat | sed 's/^set "cpp_files=\(.*\)"/\1/' | tr ' ' '\n' | tr -d '\r')
# Plataforma: a hn_plat do Android inteira, mais windows/hn_win
PLAT=$(ls android/hn_plat/*.c | xargs -n1 basename | sed 's/\.c$//')
WINPLAT=$(ls windows/hn_win/*.c 2>/dev/null | xargs -n1 basename | sed 's/\.c$//')

COMUNS="-O2 -DHN_PLAT=1 -DHN_WINDOWS=1 -DHN_VERSAO_NUM=$NUM -D_WIN32_WINNT=0x0A00 -D__USE_MINGW_ANSI_STDIO=1 -D_FILE_OFFSET_BITS=64 -DCURL_STATICLIB -msse4.2 -w \
 -include $WIN/hn_win/hn_win_compat.h -I$WIN/include -I$WIN/hn_win -I$RAIZ/android/hn_plat -I$RAIZ/android/hn_plat/include \
 -I$RAIZ/android/hn_plat/include/orbis -I$RAIZ -I$LIBS/include -I$MINGW/include/SDL2"

compilar() {   # nome arquivo cpp(0/1)
    local o=$OBJ/$1.o
    if [ -z "$FORCAR" ] && [ -f "$o" ] && [ "$o" -nt "$2" ] && [ -z "$SO_ERROS" ]; then return 0; fi
    local extra=""
    [ "$1" = "main" ] && extra="-Dmain=hn_app_main -include $RAIZ/android/hn_plat/hn_main_c.h"
    [ "$1" = "plat_rar" ] && extra="-include $WIN/hn_win/rar_sem_win32.h"   # libarchive (hn_rar) pelo caminho POSIX
    if [ "$3" = 1 ]; then g++ -std=gnu++17 $COMUNS $extra -c "$2" -o "$o" 2> "$OBJ/$1.err"
    else gcc -std=gnu11 $COMUNS $extra -c "$2" -o "$o" 2> "$OBJ/$1.err"; fi
    local r=$?
    if [ $r -ne 0 ]; then echo "ERRO $1: $(grep -m1 -E 'error' "$OBJ/$1.err")"; return 1; fi
    echo "compilado: $1"
}

FALHAS=0
lista() { for m in $PLAT; do echo "$m android/hn_plat/$m.c 0"; done
          for m in $WINPLAT; do echo "$m windows/hn_win/$m.c 0"; done
          for m in $C_APP; do echo "$m $m.c 0"; done
          for m in $CPP_APP; do echo "$m $m.cpp 1"; done; }
while read -r nome arq cpp; do
    if [ $# -gt 0 ]; then case " $* " in *" $nome "*) ;; *) continue ;; esac; FORCAR=1; fi
    compilar "$nome" "$arq" "$cpp" || FALHAS=$((FALHAS + 1))
done < <(lista)
echo "falhas: $FALHAS"
[ $FALHAS -gt 0 ] && exit 1
[ -n "$SO_ERROS" ] && exit 0

# Link: mesma ordem do ld.lld do build.bat, e vale a primeira definição (como no PS4 e no Android)
ORDEM=$(grep 'ld.lld' build.bat | tr ' ' '\n' | grep -E '^[a-z_0-9]+\.o$' | sed 's/\.o$//')
OBJS=""
for m in $PLAT $WINPLAT; do OBJS="$OBJS $OBJ/$m.o"; done
for m in $ORDEM; do [ -f "$OBJ/$m.o" ] && case " $C_APP $CPP_APP " in *" $m "*) OBJS="$OBJS $OBJ/$m.o" ;; esac; done
for m in $C_APP $CPP_APP; do case " $OBJS " in *" $OBJ/$m.o "*) ;; *) OBJS="$OBJS $OBJ/$m.o" ;; esac; done
WRAPS=$(for f in $(cat "$WIN/hn_win/wraps.txt" | tr -d '\r'); do printf -- '-Wl,--wrap=%s ' "$f"; done)
g++ -o "$SAIDA/HyperNeiva.exe" $OBJS -Wl,--allow-multiple-definition $WRAPS \
    -L$LIBS/lib -L$MINGW/lib -lmingw32 -lSDL2main -lSDL2 $LIBS/lib/libavformat.a $LIBS/lib/libavfilter.a $LIBS/lib/libavcodec.a \
    $LIBS/lib/libswscale.a $LIBS/lib/libswresample.a $LIBS/lib/libavutil.a $LIBS/lib/libcurl.a \
    -lva -lva_win32 -lmupdf -lopus -lpng16 -llzma -liconv -lass -lfreetype -lfribidi -lharfbuzz -lssl -lcrypto -lbz2 -lz -lcrypt32 -lsecur32 -lbcrypt -lncrypt \
    -lws2_32 -lwinhttp -liphlpapi -lshlwapi -lole32 -lshell32 -luuid -lwinmm -lgdi32 -luser32 \
    -static-libgcc -static-libstdc++ -mwindows || exit 1
echo "ligado: $SAIDA/HyperNeiva.exe ($(stat -c %s "$SAIDA/HyperNeiva.exe") bytes)"

# DLLs do MinGW que o exe usa (as do Windows ficam de fora)
ldd "$SAIDA/HyperNeiva.exe" | awk '/mingw64/{print $3}' | sort -u | while read -r d; do cp -u "$d" "$SAIDA/"; done
# app0: os mesmos assets do PKG (lista do maior pkg_2_*.gp4, como no build do Android), sem tokens
GP4=$(ls pkg_2_*.gp4 | sort -t_ -k3 -n | tail -1)
grep -o 'targ_path="assets/[^"]*"' "$GP4" | sed 's/targ_path="//;s/"$//' | grep -v -E 'dropbox_token|token|segredo' | while read -r a; do
    [ -f "$a" ] || continue; mkdir -p "$SAIDA/app0/$(dirname "$a")"; cp -u "$a" "$SAIDA/app0/$a"
done
echo "saida: $(ls "$SAIDA"/*.dll | wc -l) DLLs, $(find "$SAIDA/app0" -type f | wc -l) assets"
