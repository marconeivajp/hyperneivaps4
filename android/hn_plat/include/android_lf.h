// O archive.h da libarchive inclui este arquivo no Android (contrib/android/include/android_lf.h,
// que troca open/lseek/stat pelas versões 64). O plat_rar.c já define _FILE_OFFSET_BITS 64 antes
// de tudo, e a bionic faz essa troca sozinha a partir da API 24, então nada é preciso aqui.
#pragma once
