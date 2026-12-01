// Funções que o app chama e que no PS4 vêm de módulos só do console (jailbreak.c, kernel FreeBSD,
// assembly x86 do 7z). No Android elas não fazem sentido, mas o código do app continua igual.
#include "hn_plat.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>

// jailbreak.c (só PS4): o app Android já tem acesso às próprias pastas e às liberadas pelo usuário.
struct jbc_cred;
int jbc_get_cred(struct jbc_cred* c) { (void)c; return 0; }
int jbc_jailbreak_cred(struct jbc_cred* c) { (void)c; return 0; }
int jbc_set_cred(const struct jbc_cred* c) { (void)c; return 0; }

// sysctl do FreeBSD: o app só usa CTL_KERN/KERN_ARND (aleatório) como reserva do /dev/urandom.
int sysctl(const int* nome, unsigned int tamanhoNome, void* saida, size_t* tamanhoSaida, const void* novo, size_t tamanhoNovo) {
    (void)novo; (void)tamanhoNovo;
    if (nome && tamanhoNome == 2 && nome[0] == 1 && nome[1] == 37 && saida && tamanhoSaida) {
        arc4random_buf(saida, *tamanhoSaida);
        return 0;
    }
    errno = ENOSYS;
    return -1;
}

// SDK do 7z: no x86 a detecção vem do CpuArch.c; aqui o CRC32 por hardware fica desligado
// (o 7z usa a tabela em software, que é o caminho comum).
int CPU_IsSupported_CRC32(void) { return 0; }
