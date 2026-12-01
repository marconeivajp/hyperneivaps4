// dirent do Windows com d_type (o do MinGW não tem) e caminhos do PS4 traduzidos (plat_win_dirent.c).
#pragma once
#include <sys/types.h>
#ifdef __cplusplus
extern "C" {
#endif
#define DT_UNKNOWN 0
#define DT_FIFO 1
#define DT_CHR 2
#define DT_DIR 4
#define DT_BLK 6
#define DT_REG 8
#define DT_LNK 10
#define DT_SOCK 12
struct dirent {
    long d_ino;
    unsigned short d_reclen;
    unsigned short d_namlen;
    unsigned char d_type;
    char d_name[260];
};
typedef struct hn_win_dir DIR;
DIR* opendir(const char* caminho);
struct dirent* readdir(DIR* d);
int closedir(DIR* d);
void rewinddir(DIR* d);
int dirfd(DIR* d);
int scandir(const char* caminho, struct dirent*** lista, int (*filtro)(const struct dirent*),
            int (*ordem)(const struct dirent**, const struct dirent**));
int alphasort(const struct dirent** a, const struct dirent** b);
#ifdef __cplusplus
}
#endif
