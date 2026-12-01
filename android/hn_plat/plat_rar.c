// Leitura de RAR (hn_rar, libarchive). No PS4 ela vai no fim do kernelrw.c, que é só do console
// (acesso ao kernel); no Android entra por aqui, com o mesmo código.
// Arquivos acima de 2 GB no armv7: off_t de 64 bits só neste arquivo (a API hnrar_* não usa off_t).
#define _FILE_OFFSET_BITS 64
#include "../../hn_rar/hn_rar_impl.h"
