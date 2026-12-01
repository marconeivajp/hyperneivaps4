// hn_win: pastas e arquivos com os caminhos do PS4 traduzidos (hnPlatTraduzir, android/hn_plat/plat_paths.c).
// /data/HyperNeiva -> <pasta do exe>/dados/HyperNeiva, /app0 -> <pasta do exe>/app0,
// /mnt/interno -> pasta do usuário, /mnt/usbN -> outras unidades (D:, E:...).
// As funções de arquivo da libc passam por --wrap (lista em windows/hn_win/wraps.txt).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <errno.h>
#include <fcntl.h>
#include <io.h>
#include <direct.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include "hn_plat.h"

#undef mkdir
#define TR(c) char _t[1024]; const char* r = hnPlatTraduzir(c, _t, sizeof(_t))
#define TR2(a, b) char _ta[1024], _tb[1024]; const char* ra = hnPlatTraduzir(a, _ta, sizeof(_ta)); const char* rb = hnPlatTraduzir(b, _tb, sizeof(_tb))

int hn_win_mkdir1(const char* c) { TR(c); return _mkdir(r); }
int hn_win_mkdir2(const char* c, int modo) { (void)modo; return hn_win_mkdir1(c); }

int statvfs(const char* c, struct statvfs* s) {
    TR(c);
    ULARGE_INTEGER livre, total, livreTotal;
    if (!GetDiskFreeSpaceExA(r, &livre, &total, &livreTotal)) { errno = ENOENT; return -1; }
    memset(s, 0, sizeof(*s));
    s->f_bsize = s->f_frsize = 4096;
    s->f_blocks = total.QuadPart / 4096;
    s->f_bfree = livreTotal.QuadPart / 4096;
    s->f_bavail = livre.QuadPart / 4096;
    s->f_namemax = 255;
    return 0;
}
char* realpath(const char* c, char* saida) {
    TR(c);
    char* res = _fullpath(saida, r, saida ? PATH_MAX : 0);
    if (res) for (char* p = res; *p; p++) if (*p == '\\') *p = '/';
    return res;
}
int symlink(const char* a, const char* b) { (void)a; (void)b; errno = EPERM; return -1; }
int link(const char* a, const char* b) { TR2(a, b); return CreateHardLinkA(rb, ra, NULL) ? 0 : (errno = EPERM, -1); }
ssize_t readlink(const char* c, char* s, size_t n) { (void)c; (void)s; (void)n; errno = EINVAL; return -1; }

// ---- wraps: traduzem o caminho e chamam a função do CRT
FILE* __real_fopen(const char*, const char*);
FILE* __wrap_fopen(const char* c, const char* m) { if (!c) return __real_fopen(c, m); TR(c); return __real_fopen(r, m); }
FILE* __real_fopen64(const char*, const char*);
FILE* __wrap_fopen64(const char* c, const char* m) { if (!c) return __real_fopen64(c, m); TR(c); return __real_fopen64(r, m); }
FILE* __real_freopen(const char*, const char*, FILE*);
FILE* __wrap_freopen(const char* c, const char* m, FILE* f) { if (!c) return __real_freopen(c, m, f); TR(c); return __real_freopen(r, m, f); }
int __real_open(const char*, int, ...);
int __wrap_open(const char* c, int flags, ...) {
    int modo = 0;
    if (flags & O_CREAT) { va_list a; va_start(a, flags); modo = va_arg(a, int); va_end(a); }
    TR(c); return __real_open(r, flags | O_BINARY, modo ? modo : (_S_IREAD | _S_IWRITE));
}
int __real__open(const char*, int, ...);
int __wrap__open(const char* c, int flags, ...) {
    int modo = 0;
    if (flags & O_CREAT) { va_list a; va_start(a, flags); modo = va_arg(a, int); va_end(a); }
    TR(c); return __real__open(r, flags | O_BINARY, modo ? modo : (_S_IREAD | _S_IWRITE));
}
int __real_stat64(const char*, struct _stat64*);
int __wrap_stat64(const char* c, struct _stat64* s) { TR(c); return __real_stat64(r, s); }
int __real__stat64(const char*, struct _stat64*);
int __wrap__stat64(const char* c, struct _stat64* s) { TR(c); return __real__stat64(r, s); }
int __real_stat(const char*, void*);
int __wrap_stat(const char* c, void* s) { TR(c); return __real_stat(r, s); }
int __real__stat(const char*, void*);
int __wrap__stat(const char* c, void* s) { TR(c); return __real__stat(r, s); }
int __real__stat64i32(const char*, void*);
int __wrap__stat64i32(const char* c, void* s) { TR(c); return __real__stat64i32(r, s); }
int __real_access(const char*, int);
int __wrap_access(const char* c, int m) { TR(c); return __real_access(r, m & ~1); }   // X_OK não existe no Windows
int __real__access(const char*, int);
int __wrap__access(const char* c, int m) { TR(c); return __real__access(r, m & ~1); }
int __real_rmdir(const char*);
int __wrap_rmdir(const char* c) { TR(c); return __real_rmdir(r); }
int __real__rmdir(const char*);
int __wrap__rmdir(const char* c) { TR(c); return __real__rmdir(r); }
int __real_unlink(const char*);
int __wrap_unlink(const char* c) { TR(c); return __real_unlink(r); }
int __real__unlink(const char*);
int __wrap__unlink(const char* c) { TR(c); return __real__unlink(r); }
int __real_remove(const char*);
int __wrap_remove(const char* c) { TR(c); return __real_remove(r); }
int __real_rename(const char*, const char*);
int __wrap_rename(const char* a, const char* b) {
    TR2(a, b);
    // POSIX substitui o destino; o rename do Windows falha se ele existe
    return MoveFileExA(ra, rb, MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED) ? 0 : __real_rename(ra, rb);
}
int __real_chdir(const char*);
int __wrap_chdir(const char* c) { TR(c); return __real_chdir(r); }
int __real__chdir(const char*);
int __wrap__chdir(const char* c) { TR(c); return __real__chdir(r); }
int __real_chmod(const char*, int);
int __wrap_chmod(const char* c, int m) { TR(c); return __real_chmod(r, m); }
int __real_truncate(const char*, off_t);
int __wrap_truncate(const char* c, off_t t) { TR(c); return __real_truncate(r, t); }
int __real_truncate64(const char*, long long);
int __wrap_truncate64(const char* c, long long t) { TR(c); return __real_truncate64(r, t); }
int __real_utime(const char*, void*);
int __wrap_utime(const char* c, void* t) { TR(c); return __real_utime(r, t); }
int __real__utime64(const char*, void*);
int __wrap__utime64(const char* c, void* t) { TR(c); return __real__utime64(r, t); }
