// Só para o plat_rar.c (hn_rar, libarchive): a libarchive troca tudo por arquivos do Windows quando vê
// _WIN32. Os cabeçalhos do sistema entram primeiro (com _WIN32) e depois o símbolo sai, para ela seguir
// o caminho POSIX, o mesmo do PS4 e do Android.
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <inttypes.h>
#include <limits.h>
#include <errno.h>
#include <fcntl.h>
#include <time.h>
#include <wchar.h>
#include <wctype.h>
#include <ctype.h>
#include <locale.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <io.h>
#include <pthread.h>
#undef _WIN32
#undef __WIN32
#undef __WIN32__
#undef WIN32
