// statvfs sobre GetDiskFreeSpaceEx (plat_win_arquivos.c).
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
struct statvfs {
    unsigned long f_bsize, f_frsize;
    unsigned long long f_blocks, f_bfree, f_bavail, f_files, f_ffree, f_favail;
    unsigned long f_fsid, f_flag, f_namemax;
};
int statvfs(const char* caminho, struct statvfs* s);
#ifdef __cplusplus
}
#endif
