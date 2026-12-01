// Incluído à força em todos os arquivos do build do Windows (windows/compilar.sh).
// O código do app e a hn_plat foram escritos para POSIX (PS4/FreeBSD e Android/Linux). Aqui ficam os
// tipos e funções que o MinGW não tem. Os cabeçalhos de rede (sys/socket.h, netinet/in.h...) estão em
// windows/include e caem no Winsock (hn_win_sock.h); este arquivo não inclui o windows.h, para os
// macros dele (ERROR, DELETE, near...) não chegarem a todo o código.
#pragma once
#ifndef _POSIX_THREAD_SAFE_FUNCTIONS
#define _POSIX_THREAD_SAFE_FUNCTIONS 1   // localtime_r e gmtime_r do MinGW
#endif
// main.cpp redefine __builtin_va_list quando ele "não existe" (#ifndef): com o g++ isso quebra o stdio.h.
#define __builtin_va_list __builtin_va_list

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <fcntl.h>
#include <io.h>
#include <direct.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <pthread.h>

#ifdef __cplusplus
extern "C" {
#endif

// ---- arquivos e pastas (os caminhos do PS4 são traduzidos: hn_win/plat_win_arquivos.c)
int hn_win_mkdir1(const char* caminho);
int hn_win_mkdir2(const char* caminho, int modo);
#define HN_WIN_SEL2(_1, _2, NOME, ...) NOME
#define mkdir(...) HN_WIN_SEL2(__VA_ARGS__, hn_win_mkdir2, hn_win_mkdir1)(__VA_ARGS__)
char* realpath(const char* caminho, char* saida);
int fsync(int fd);
int symlink(const char* alvo, const char* caminho);
int link(const char* alvo, const char* caminho);
ssize_t readlink(const char* caminho, char* saida, size_t tam);
#ifndef lstat
#define lstat(c, s) stat(c, s)
#endif
#ifndef S_ISLNK
#define S_ISLNK(m) 0
#endif
#ifndef S_IRWXU
#define S_IRWXU 0700
#define S_IRWXG 0070
#define S_IRWXO 0007
#endif
#ifndef O_NONBLOCK
#define O_NONBLOCK 0x4000
#endif
#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif
#ifndef O_SYNC
#define O_SYNC 0
#endif
#ifndef O_DIRECTORY
#define O_DIRECTORY 0
#endif
#ifndef O_NOFOLLOW
#define O_NOFOLLOW 0
#endif
#ifndef F_GETFL
#define F_GETFD 1
#define F_SETFD 2
#define F_GETFL 3
#define F_SETFL 4
#define FD_CLOEXEC 1
#endif
int fcntl(int fd, int cmd, ...);

typedef int uid_t;
typedef int gid_t;
ssize_t pread(int fd, void* buf, size_t n, off_t pos);
ssize_t pwrite(int fd, const void* buf, size_t n, off_t pos);
void* memalign(size_t alinhamento, size_t tam);   // memória comum: o app libera com free()
int posix_memalign(void** p, size_t alinhamento, size_t tam);
static inline uid_t getuid(void) { return 0; }
static inline uid_t geteuid(void) { return 0; }

// ---- texto, memória e tempo
void arc4random_buf(void* buf, size_t n);
uint32_t arc4random(void);
uint32_t arc4random_uniform(uint32_t limite);
char* strcasestr(const char* palheiro, const char* agulha);
void* memmem(const void* palheiro, size_t n, const void* agulha, size_t m);
char* strsep(char** s, const char* delim);
size_t strlcpy(char* dst, const char* src, size_t tam);
size_t strlcat(char* dst, const char* src, size_t tam);
time_t timegm(struct tm* t);
int setenv(const char* nome, const char* valor, int sobrescrever);
int unsetenv(const char* nome);
int getpagesize(void);
#ifndef PATH_MAX
#define PATH_MAX 1024
#endif
#ifndef SIGPIPE
#define SIGPIPE 13
#endif
#ifndef SIGKILL
#define SIGKILL 9
#endif
#ifndef SIGUSR1
#define SIGUSR1 10
#endif
#ifndef SIGHUP
#define SIGHUP 1
#endif

#ifdef __cplusplus
}
#endif
