// hn_win: opendir/readdir com d_type (FindFirstFile) e caminhos do PS4 traduzidos.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <dirent.h>
#include "hn_plat.h"

struct hn_win_dir {
    HANDLE h;
    WIN32_FIND_DATAW achado;
    int primeiro;        // achado já tem a primeira entrada
    int fim;
    char padrao[1100];
    struct dirent atual;
};

static void hnPadrao(struct hn_win_dir* d) {
    wchar_t w[1100];
    MultiByteToWideChar(CP_UTF8, 0, d->padrao, -1, w, 1100);
    d->h = FindFirstFileW(w, &d->achado);
    d->primeiro = d->h != INVALID_HANDLE_VALUE;
    d->fim = !d->primeiro;
}

DIR* opendir(const char* caminho) {
    if (!caminho || !caminho[0]) { errno = ENOENT; return NULL; }
    char t[1024]; const char* c = hnPlatTraduzir(caminho, t, sizeof(t));
    DWORD a = GetFileAttributesA(c);
    if (a == INVALID_FILE_ATTRIBUTES) {
        // GetFileAttributesA usa a página de código do sistema: confere de novo em UTF-8
        wchar_t w[1024]; MultiByteToWideChar(CP_UTF8, 0, c, -1, w, 1024); a = GetFileAttributesW(w);
    }
    if (a == INVALID_FILE_ATTRIBUTES) { errno = ENOENT; return NULL; }
    if (!(a & FILE_ATTRIBUTE_DIRECTORY)) { errno = ENOTDIR; return NULL; }
    struct hn_win_dir* d = (struct hn_win_dir*)calloc(1, sizeof(*d));
    if (!d) { errno = ENOMEM; return NULL; }
    size_t n = strlen(c);
    snprintf(d->padrao, sizeof(d->padrao), "%s%s*", c, (n && (c[n - 1] == '/' || c[n - 1] == '\\')) ? "" : "/");
    hnPadrao(d);
    if (d->h == INVALID_HANDLE_VALUE && GetLastError() != ERROR_FILE_NOT_FOUND) { free(d); errno = EACCES; return NULL; }
    return d;
}

struct dirent* readdir(DIR* d) {
    if (!d || d->fim) return NULL;
    if (!d->primeiro) {
        if (!FindNextFileW(d->h, &d->achado)) { d->fim = 1; return NULL; }
    }
    d->primeiro = 0;
    WideCharToMultiByte(CP_UTF8, 0, d->achado.cFileName, -1, d->atual.d_name, sizeof(d->atual.d_name), NULL, NULL);
    d->atual.d_namlen = (unsigned short)strlen(d->atual.d_name);
    d->atual.d_reclen = sizeof(struct dirent);
    d->atual.d_ino = 1;
    DWORD a = d->achado.dwFileAttributes;
    d->atual.d_type = (a & FILE_ATTRIBUTE_DIRECTORY) ? DT_DIR : (a & FILE_ATTRIBUTE_REPARSE_POINT) ? DT_LNK : DT_REG;
    if ((a & FILE_ATTRIBUTE_REPARSE_POINT) && (a & FILE_ATTRIBUTE_DIRECTORY)) d->atual.d_type = DT_DIR;
    return &d->atual;
}

int closedir(DIR* d) {
    if (!d) return -1;
    if (d->h != INVALID_HANDLE_VALUE) FindClose(d->h);
    free(d);
    return 0;
}
void rewinddir(DIR* d) {
    if (!d) return;
    if (d->h != INVALID_HANDLE_VALUE) FindClose(d->h);
    hnPadrao(d);
}
int dirfd(DIR* d) { (void)d; return -1; }

int alphasort(const struct dirent** a, const struct dirent** b) { return strcoll((*a)->d_name, (*b)->d_name); }
int scandir(const char* caminho, struct dirent*** lista, int (*filtro)(const struct dirent*),
            int (*ordem)(const struct dirent**, const struct dirent**)) {
    DIR* d = opendir(caminho);
    if (!d) return -1;
    int n = 0, cap = 64;
    struct dirent** v = (struct dirent**)malloc(cap * sizeof(*v));
    struct dirent* e;
    while (v && (e = readdir(d))) {
        if (filtro && !filtro(e)) continue;
        if (n == cap) { cap *= 2; struct dirent** nv = (struct dirent**)realloc(v, cap * sizeof(*v)); if (!nv) break; v = nv; }
        v[n] = (struct dirent*)malloc(sizeof(struct dirent));
        if (!v[n]) break;
        memcpy(v[n++], e, sizeof(struct dirent));
    }
    closedir(d);
    if (!v) return -1;
    if (ordem) qsort(v, n, sizeof(*v), (int (*)(const void*, const void*))ordem);
    *lista = v;
    return n;
}
