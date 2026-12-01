// hn_plat: tradução dos caminhos do PS4 para o Android.
// O app (e as bibliotecas: FFmpeg, TDLib, libtorrent...) usa caminhos fixos do PS4 em centenas de
// lugares: /data/HyperNeiva, /data/pkg, /data/retroarch, /user/data, /mnt/usb0, /app0. O link do Android
// passa --wrap para as funções de arquivo da libc (lista em android/build_apk.ps1) e cada uma traduz o
// caminho antes de chamar a original.
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "hn_plat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <fcntl.h>
#include <dirent.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/types.h>
#ifndef _WIN32
#include <sys/statvfs.h>
#include <utime.h>
#endif

static char hnDados[512] = ".";          // onde fica a pasta HyperNeiva (memória interna ou pasta do app)
static char hnInterno[512] = ".";        // armazenamento interno inteiro (/storage/emulated/0)
static char hnApp0[512] = "./app0";      // arquivos do APK copiados (fontes, imagens, áudio)
#define HN_MAX_REMOVIVEIS 4
static char hnRemoviveis[HN_MAX_REMOVIVEIS][256];   // cartão SD e pendrives
static int hnTotalRemoviveis = 0;

void hnPlatDefinirPastas(const char* dados, const char* interno, const char* app0, const char* removiveis) {
    if (dados && dados[0]) snprintf(hnDados, sizeof(hnDados), "%s", dados);
    if (interno && interno[0]) snprintf(hnInterno, sizeof(hnInterno), "%s", interno);
    if (app0 && app0[0]) snprintf(hnApp0, sizeof(hnApp0), "%s", app0);
    hnTotalRemoviveis = 0;
    // removiveis: caminhos separados por ';'
    const char* p = removiveis;
    while (p && *p && hnTotalRemoviveis < HN_MAX_REMOVIVEIS) {
        const char* fim = strchr(p, ';');
        size_t n = fim ? (size_t)(fim - p) : strlen(p);
        if (n && n < sizeof(hnRemoviveis[0])) { memcpy(hnRemoviveis[hnTotalRemoviveis], p, n); hnRemoviveis[hnTotalRemoviveis][n] = 0; hnTotalRemoviveis++; }
        p = fim ? fim + 1 : NULL;
    }
}
const char* hnPlatPastaDados(void) { return hnDados; }

// Pastas do próprio Android em /data: nunca são traduzidas (filesDir do app é /data/user/0/<pacote>).
static const char* hnReservados[] = { "user", "user_de", "data", "app", "local", "media", "misc", "system", "system_ce", "system_de",
                                      "vendor", "dalvik-cache", "adb", "anr", "tombstones", "property", "ota", "cache", "backup", "apex", "resource-cache", NULL };
static bool hnReservado(const char* resto) {
    for (int i = 0; hnReservados[i]; i++) {
        size_t n = strlen(hnReservados[i]);
        if (!strncmp(resto, hnReservados[i], n) && (resto[n] == 0 || resto[n] == '/')) return true;
    }
    return false;
}

const char* hnPlatTraduzir(const char* c, char* saida, size_t tam) {
    if (!c || c[0] != '/') return c;
    if (!strncmp(c, "/user/data/", 11) || !strcmp(c, "/user/data")) c += 5;          // /user/data/x = /data/x (BGFT)
    if (!strncmp(c, "/data/", 6) || !strcmp(c, "/data")) {
        const char* resto = c[5] ? c + 6 : "";
        if (hnReservado(resto)) return c;
        snprintf(saida, tam, "%s%s%s", hnDados, resto[0] ? "/" : "", resto);
        return saida;
    }
    if (!strncmp(c, "/app0/", 6) || !strcmp(c, "/app0")) { snprintf(saida, tam, "%s%s", hnApp0, c + 5); return saida; }
    // /mnt/interno = memória interna do aparelho (a "Raiz" do Explorar: "/" do Android não pode ser lida).
    if (!strncmp(c, "/mnt/interno", 12) && (c[12] == 0 || c[12] == '/')) { snprintf(saida, tam, "%s%s", hnInterno, c + 12); return saida; }
    if (!strncmp(c, "/mnt/usb", 8) && c[8] >= '0' && c[8] <= '9' && (c[9] == 0 || c[9] == '/')) {
        int k = c[8] - '0';
        if (k < hnTotalRemoviveis) snprintf(saida, tam, "%s%s", hnRemoviveis[k], c + 9);
        else snprintf(saida, tam, "%s/usb%d%s", hnDados, k, c + 9);   // sem pendrive: pasta comum
        return saida;
    }
    if (!strncmp(c, "/mnt/sandbox/pfsmnt/", 20)) {   // /mnt/sandbox/pfsmnt/<titulo>-app0/... = /app0
        const char* app0 = strstr(c, "-app0");
        if (app0) { snprintf(saida, tam, "%s%s", hnApp0, app0 + 5); return saida; }
    }
    return c;
}

int hnPlatTotalRemoviveis(void) { return hnTotalRemoviveis; }
// Raízes do Explorar no Android: memória interna, cartão e pendrives.
int hnPlatArmazenamentos(char nomes[][64], char caminhos[][256], int max) {
    int n = 0;
    if (n < max) { snprintf(nomes[n], 64, "Memoria interna"); snprintf(caminhos[n], 256, "%s", hnInterno); n++; }
    for (int i = 0; i < hnTotalRemoviveis && n < max; i++) { snprintf(nomes[n], 64, i == 0 ? "Cartao / USB" : "USB %d", i); snprintf(caminhos[n], 256, "%s", hnRemoviveis[i]); n++; }
    return n;
}

// ---------------------------------------------------------------- wraps da libc
// Cada __wrap_X traduz e chama __real_X. No Windows (teste no PC) os wraps não são usados.
#if !defined(_WIN32) && !defined(HN_PLAT_SEM_WRAP)   // teste no PC: sem --wrap no link
#define TR(c) char _t[1024]; const char* r = hnPlatTraduzir(c, _t, sizeof(_t))
#define TR2(a, b) char _ta[1024], _tb[1024]; const char* ra = hnPlatTraduzir(a, _ta, sizeof(_ta)); const char* rb = hnPlatTraduzir(b, _tb, sizeof(_tb))

FILE* __real_fopen(const char*, const char*);
FILE* __wrap_fopen(const char* c, const char* m) { TR(c); return __real_fopen(r, m); }
FILE* __real_freopen(const char*, const char*, FILE*);
FILE* __wrap_freopen(const char* c, const char* m, FILE* f) { if (!c) return __real_freopen(c, m, f); TR(c); return __real_freopen(r, m, f); }

int __real_open(const char*, int, ...);
int __wrap_open(const char* c, int flags, ...) {
    mode_t modo = 0;
    if (flags & (O_CREAT
#ifdef O_TMPFILE
                 | O_TMPFILE
#endif
        )) { va_list a; va_start(a, flags); modo = (mode_t)va_arg(a, int); va_end(a); }
    TR(c); return __real_open(r, flags, modo);
}
int __real_openat(int, const char*, int, ...);
int __wrap_openat(int dir, const char* c, int flags, ...) {
    mode_t modo = 0;
    if (flags & O_CREAT) { va_list a; va_start(a, flags); modo = (mode_t)va_arg(a, int); va_end(a); }
    TR(c); return __real_openat(dir, r, flags, modo);
}
// Versões "fortificadas" que o NDK usa quando _FORTIFY_SOURCE está ligado.
int __real___open_2(const char*, int);
int __wrap___open_2(const char* c, int flags) { TR(c); return __real___open_2(r, flags); }
int __real___openat_2(int, const char*, int);
int __wrap___openat_2(int dir, const char* c, int flags) { TR(c); return __real___openat_2(dir, r, flags); }
int __real_creat(const char*, mode_t);
int __wrap_creat(const char* c, mode_t m) { TR(c); return __real_creat(r, m); }

DIR* __real_opendir(const char*);
DIR* __wrap_opendir(const char* c) { TR(c); return __real_opendir(r); }
int __real_stat(const char*, struct stat*);
int __wrap_stat(const char* c, struct stat* s) { TR(c); return __real_stat(r, s); }
int __real_lstat(const char*, struct stat*);
int __wrap_lstat(const char* c, struct stat* s) { TR(c); return __real_lstat(r, s); }
int __real_fstatat(int, const char*, struct stat*, int);
int __wrap_fstatat(int d, const char* c, struct stat* s, int f) { TR(c); return __real_fstatat(d, r, s, f); }
int __real_access(const char*, int);
int __wrap_access(const char* c, int m) { TR(c); return __real_access(r, m); }
int __real_faccessat(int, const char*, int, int);
int __wrap_faccessat(int d, const char* c, int m, int f) { TR(c); return __real_faccessat(d, r, m, f); }
int __real_mkdir(const char*, mode_t);
int __wrap_mkdir(const char* c, mode_t m) { TR(c); return __real_mkdir(r, m); }
int __real_mkdirat(int, const char*, mode_t);
int __wrap_mkdirat(int d, const char* c, mode_t m) { TR(c); return __real_mkdirat(d, r, m); }
int __real_rmdir(const char*);
int __wrap_rmdir(const char* c) { TR(c); return __real_rmdir(r); }
int __real_unlink(const char*);
int __wrap_unlink(const char* c) { TR(c); return __real_unlink(r); }
int __real_unlinkat(int, const char*, int);
int __wrap_unlinkat(int d, const char* c, int f) { TR(c); return __real_unlinkat(d, r, f); }
int __real_remove(const char*);
int __wrap_remove(const char* c) { TR(c); return __real_remove(r); }
int __real_rename(const char*, const char*);
int __wrap_rename(const char* a, const char* b) { TR2(a, b); return __real_rename(ra, rb); }
int __real_renameat(int, const char*, int, const char*);
int __wrap_renameat(int da, const char* a, int db, const char* b) { TR2(a, b); return __real_renameat(da, ra, db, rb); }
int __real_chdir(const char*);
int __wrap_chdir(const char* c) { TR(c); return __real_chdir(r); }
int __real_chmod(const char*, mode_t);
int __wrap_chmod(const char* c, mode_t m) { TR(c); return __real_chmod(r, m); }
int __real_truncate(const char*, off_t);
int __wrap_truncate(const char* c, off_t t) { TR(c); return __real_truncate(r, t); }
int __real_statvfs(const char*, struct statvfs*);
int __wrap_statvfs(const char* c, struct statvfs* s) { TR(c); return __real_statvfs(r, s); }
char* __real_realpath(const char*, char*);
char* __wrap_realpath(const char* c, char* s) { TR(c); return __real_realpath(r, s); }
ssize_t __real_readlink(const char*, char*, size_t);
ssize_t __wrap_readlink(const char* c, char* b, size_t n) { TR(c); return __real_readlink(r, b, n); }
int __real_symlink(const char*, const char*);
int __wrap_symlink(const char* a, const char* b) { TR2(a, b); return __real_symlink(ra, rb); }
int __real_link(const char*, const char*);
int __wrap_link(const char* a, const char* b) { TR2(a, b); return __real_link(ra, rb); }
int __real_utime(const char*, const struct utimbuf*);
int __wrap_utime(const char* c, const struct utimbuf* t) { TR(c); return __real_utime(r, t); }
int __real_utimensat(int, const char*, const struct timespec*, int);
int __wrap_utimensat(int d, const char* c, const struct timespec* t, int f) { if (!c) return __real_utimensat(d, c, t, f); TR(c); return __real_utimensat(d, r, t, f); }
int __real_scandir(const char*, struct dirent***, int (*)(const struct dirent*), int (*)(const struct dirent**, const struct dirent**));
int __wrap_scandir(const char* c, struct dirent*** l, int (*f)(const struct dirent*), int (*o)(const struct dirent**, const struct dirent**)) { TR(c); return __real_scandir(r, l, f, o); }
#endif
