// hn_win: funções POSIX que o MinGW não tem (texto, tempo, memória, dlopen, mmap, fcntl).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdarg.h>
#include <time.h>
#include <io.h>
#include <fcntl.h>
#include <dlfcn.h>
#include <sys/mman.h>
#include "hn_plat.h"

// ---- aleatório (BCrypt: o mesmo gerador do sistema que o arc4random usa nos BSDs)
void arc4random_buf(void* buf, size_t n) {
    if (BCryptGenRandom(NULL, (PUCHAR)buf, (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
        for (size_t i = 0; i < n; i++) ((unsigned char*)buf)[i] = (unsigned char)rand();
}
uint32_t arc4random(void) { uint32_t v; arc4random_buf(&v, sizeof(v)); return v; }
uint32_t arc4random_uniform(uint32_t limite) {
    if (limite < 2) return 0;
    uint32_t minimo = -limite % limite, v;
    do v = arc4random(); while (v < minimo);
    return v % limite;
}

// ---- texto
char* strcasestr(const char* p, const char* a) {
    size_t n = strlen(a);
    if (!n) return (char*)p;
    for (; *p; p++) if (!_strnicmp(p, a, n)) return (char*)p;
    return NULL;
}
void* memmem(const void* p, size_t n, const void* a, size_t m) {
    if (!m) return (void*)p;
    const unsigned char* s = (const unsigned char*)p;
    for (size_t i = 0; i + m <= n; i++) if (s[i] == *(const unsigned char*)a && !memcmp(s + i, a, m)) return (void*)(s + i);
    return NULL;
}
char* strsep(char** s, const char* delim) {
    char* ini = *s;
    if (!ini) return NULL;
    char* fim = ini + strcspn(ini, delim);
    if (*fim) { *fim = 0; *s = fim + 1; } else *s = NULL;
    return ini;
}
size_t strlcpy(char* d, const char* s, size_t tam) {
    size_t n = strlen(s);
    if (tam) { size_t c = n < tam - 1 ? n : tam - 1; memcpy(d, s, c); d[c] = 0; }
    return n;
}
size_t strlcat(char* d, const char* s, size_t tam) {
    size_t a = strnlen(d, tam);
    if (a == tam) return tam + strlen(s);
    return a + strlcpy(d + a, s, tam - a);
}

// ---- tempo e ambiente
time_t timegm(struct tm* t) { return _mkgmtime(t); }
int setenv(const char* nome, const char* valor, int sobrescrever) {
    if (!sobrescrever && getenv(nome)) return 0;
    return _putenv_s(nome, valor ? valor : "");
}
int unsetenv(const char* nome) { return _putenv_s(nome, ""); }
int getpagesize(void) { SYSTEM_INFO s; GetSystemInfo(&s); return (int)s.dwPageSize; }

// ---- arquivos por descritor
ssize_t pread(int fd, void* buf, size_t n, off_t pos) {
    HANDLE h = (HANDLE)_get_osfhandle(fd);
    if (h == INVALID_HANDLE_VALUE) { errno = EBADF; return -1; }
    OVERLAPPED o; memset(&o, 0, sizeof(o));
    o.Offset = (DWORD)((uint64_t)pos & 0xFFFFFFFFu); o.OffsetHigh = (DWORD)((uint64_t)pos >> 32);
    DWORD lidos = 0;
    if (!ReadFile(h, buf, (DWORD)n, &lidos, &o)) { if (GetLastError() == ERROR_HANDLE_EOF) return 0; errno = EIO; return -1; }
    return (ssize_t)lidos;
}
ssize_t pwrite(int fd, const void* buf, size_t n, off_t pos) {
    HANDLE h = (HANDLE)_get_osfhandle(fd);
    if (h == INVALID_HANDLE_VALUE) { errno = EBADF; return -1; }
    OVERLAPPED o; memset(&o, 0, sizeof(o));
    o.Offset = (DWORD)((uint64_t)pos & 0xFFFFFFFFu); o.OffsetHigh = (DWORD)((uint64_t)pos >> 32);
    DWORD gravados = 0;
    if (!WriteFile(h, buf, (DWORD)n, &gravados, &o)) { errno = EIO; return -1; }
    return (ssize_t)gravados;
}
int fsync(int fd) { return _commit(fd); }
void* memalign(size_t alinhamento, size_t tam) { (void)alinhamento; return malloc(tam); }   // o malloc do Windows já alinha em 16
// Alinhamento maior que 16 com free() comum: guarda o ponteiro original não dá (free não saberia).
// O app pede 16 a 64 bytes para SIMD; o malloc do Windows dá 16, e as cópias usam loadu/storeu.
int posix_memalign(void** p, size_t alinhamento, size_t tam) { (void)alinhamento; *p = malloc(tam ? tam : 1); return *p ? 0 : ENOMEM; }

// fcntl: só o que o app usa (O_NONBLOCK de sockets; o resto responde sem erro)
int fcntl(int fd, int cmd, ...) {
    extern int hn_win_eh_socket(int);
    extern int hn_win_nao_bloquear(int, int);
    va_list a; va_start(a, cmd);
    long arg = (cmd == F_SETFL || cmd == F_SETFD) ? va_arg(a, long) : 0;
    va_end(a);
    if (cmd == F_GETFL) return 0;
    if (cmd == F_SETFL && hn_win_eh_socket(fd)) return hn_win_nao_bloquear(fd, (arg & O_NONBLOCK) != 0);
    return 0;
}

// ---- dlopen (núcleos de emulador em .dll)
static char hnDlErro[256] = "";
void* dlopen(const char* arquivo, int modo) {
    (void)modo;
    char t[1024]; const char* c = arquivo ? hnPlatTraduzir(arquivo, t, sizeof(t)) : NULL;
    HMODULE m = c ? LoadLibraryA(c) : GetModuleHandleA(NULL);
    if (!m) snprintf(hnDlErro, sizeof(hnDlErro), "LoadLibrary %s: erro %lu", c ? c : "", GetLastError());
    return (void*)m;
}
void* dlsym(void* lib, const char* nome) {
    void* f = (void*)GetProcAddress((HMODULE)lib, nome);
    if (!f) snprintf(hnDlErro, sizeof(hnDlErro), "simbolo %s nao encontrado", nome);
    return f;
}
int dlclose(void* lib) { return FreeLibrary((HMODULE)lib) ? 0 : -1; }
const char* dlerror(void) { if (!hnDlErro[0]) return NULL; static char e[256]; strcpy(e, hnDlErro); hnDlErro[0] = 0; return e; }

// ---- mmap anônimo
static DWORD hnProt(int p) {
    if (p & PROT_EXEC) return (p & PROT_WRITE) ? PAGE_EXECUTE_READWRITE : PAGE_EXECUTE_READ;
    if (p & PROT_WRITE) return PAGE_READWRITE;
    if (p & PROT_READ) return PAGE_READONLY;
    return PAGE_NOACCESS;
}
void* mmap(void* end, size_t tam, int prot, int flags, int fd, off_t pos) {
    (void)pos;
    if (!(flags & MAP_ANONYMOUS) || fd != -1) { errno = ENOSYS; return MAP_FAILED; }
    void* p = VirtualAlloc((flags & MAP_FIXED) ? end : NULL, tam, MEM_RESERVE | MEM_COMMIT, hnProt(prot));
    if (!p) { errno = ENOMEM; return MAP_FAILED; }
    return p;
}
int munmap(void* end, size_t tam) { (void)tam; return VirtualFree(end, 0, MEM_RELEASE) ? 0 : -1; }
int mprotect(void* end, size_t tam, int prot) { DWORD antes; return VirtualProtect(end, tam, hnProt(prot), &antes) ? 0 : -1; }
