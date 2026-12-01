// mmap anônimo sobre VirtualAlloc (plat_win_posix.c).
#pragma once
#include <sys/types.h>
#ifdef __cplusplus
extern "C" {
#endif
#define PROT_NONE 0
#define PROT_READ 1
#define PROT_WRITE 2
#define PROT_EXEC 4
#define MAP_SHARED 1
#define MAP_PRIVATE 2
#define MAP_FIXED 0x10
#define MAP_ANONYMOUS 0x20
#define MAP_ANON MAP_ANONYMOUS
#define MAP_FAILED ((void*)-1)
void* mmap(void* end, size_t tam, int prot, int flags, int fd, off_t pos);
int munmap(void* end, size_t tam);
int mprotect(void* end, size_t tam, int prot);
#ifdef __cplusplus
}
#endif
