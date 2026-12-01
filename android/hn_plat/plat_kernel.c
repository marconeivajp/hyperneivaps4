// hn_plat: libkernel do PS4 (arquivos, tempo, memória, temperatura, módulos, threads) e Sysmodule.
// Sem incluir <orbis/libkernel.h>: lá muitas funções estão declaradas sem argumentos (void f();) e
// em C isso conflita com a definição real. O app chama com os argumentos verdadeiros (com cast),
// e aqui ficam as assinaturas reais.
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "hn_plat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/types.h>
#ifndef _WIN32
#include <dlfcn.h>
#include <sched.h>
#include <sys/resource.h>
#include <sys/mman.h>
#endif
#ifdef __ANDROID__
#include <android/log.h>
#endif

#define HN_ERRO(e) ((int)(0x80020000u | (unsigned)(e)))   // ORBIS_KERNEL_ERROR_* = 0x80020000 + errno

// ---------------------------------------------------------------- registro
static pthread_mutex_t hnLogTrava = PTHREAD_MUTEX_INITIALIZER;
void hnPlatLog(const char* formato, ...) {
    char texto[1024];
    va_list a; va_start(a, formato); vsnprintf(texto, sizeof(texto), formato, a); va_end(a);
#ifdef __ANDROID__
    __android_log_print(ANDROID_LOG_INFO, "HyperNeiva", "%s", texto);
#else
    fprintf(stderr, "[hn_plat] %s\n", texto);
#endif
    char caminho[600];
    snprintf(caminho, sizeof(caminho), "%s/HyperNeiva/plataforma_log.txt", hnPlatPastaDados());
    pthread_mutex_lock(&hnLogTrava);
    FILE* f = fopen(caminho, "a");   // caminho já é real: o wrap deixa passar
    if (f) {
        time_t agora = time(NULL); struct tm* t = localtime(&agora);
        fprintf(f, "[%02d:%02d:%02d] %s\n", t ? t->tm_hour : 0, t ? t->tm_min : 0, t ? t->tm_sec : 0, texto);
        fclose(f);
    }
    pthread_mutex_unlock(&hnLogTrava);
}

// ---------------------------------------------------------------- tempo
uint64_t hnPlatMicros(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ull + (uint64_t)ts.tv_nsec / 1000ull;
}
uint64_t sceKernelGetProcessTime(void) {
    static uint64_t inicio = 0;
    uint64_t agora = hnPlatMicros();
    if (!inicio) inicio = agora - 1;
    return agora - inicio;
}
int sceKernelUsleep(unsigned int micros) {
    struct timespec ts = { micros / 1000000u, (long)(micros % 1000000u) * 1000L };
    while (nanosleep(&ts, &ts) != 0 && errno == EINTR) {}
    return 0;
}

// ---------------------------------------------------------------- arquivos (caminhos traduzidos)
#define TR(c) char _tr[1024]; const char* real = hnPlatTraduzir(c, _tr, sizeof(_tr))
int sceKernelMkdir(const char* caminho, int modo) { TR(caminho); return mkdir(real, (mode_t)modo) == 0 ? 0 : HN_ERRO(errno); }
int sceKernelRmdir(const char* caminho) { TR(caminho); return rmdir(real) == 0 ? 0 : HN_ERRO(errno); }
int sceKernelChmod(const char* caminho, int modo) { TR(caminho); return chmod(real, (mode_t)modo) == 0 ? 0 : HN_ERRO(errno); }
int sceKernelOpen(const char* caminho, int flags, int modo) { TR(caminho); int fd = open(real, flags, modo); return fd >= 0 ? fd : HN_ERRO(errno); }
int sceKernelClose(int fd) { return close(fd) == 0 ? 0 : HN_ERRO(errno); }
size_t sceKernelRead(int fd, void* buf, size_t n) { ssize_t r = read(fd, buf, n); return (size_t)(r >= 0 ? r : (ssize_t)HN_ERRO(errno)); }
size_t sceKernelWrite(int fd, const void* buf, size_t n) { ssize_t r = write(fd, buf, n); return (size_t)(r >= 0 ? r : (ssize_t)HN_ERRO(errno)); }
size_t sceKernelPread(int fd, void* buf, size_t n, off_t pos) { ssize_t r = pread(fd, buf, n, pos); return (size_t)(r >= 0 ? r : (ssize_t)HN_ERRO(errno)); }
size_t sceKernelPwrite(int fd, const void* buf, size_t n, off_t pos) { ssize_t r = pwrite(fd, buf, n, pos); return (size_t)(r >= 0 ? r : (ssize_t)HN_ERRO(errno)); }
off_t sceKernelLseek(int fd, off_t pos, int origem) { off_t r = lseek(fd, pos, origem); return r >= 0 ? r : (off_t)HN_ERRO(errno); }
int sceKernelUnlink(const char* caminho) { TR(caminho); return unlink(real) == 0 ? 0 : HN_ERRO(errno); }
int sceKernelRename(const char* de, const char* para) {
    char a[1024], b[1024];
    return rename(hnPlatTraduzir(de, a, sizeof(a)), hnPlatTraduzir(para, b, sizeof(b))) == 0 ? 0 : HN_ERRO(errno);
}
int sceKernelStat(const char* caminho, struct stat* st) { TR(caminho); return stat(real, st) == 0 ? 0 : HN_ERRO(errno); }
int sceKernelFstat(int fd, struct stat* st) { return fstat(fd, st) == 0 ? 0 : HN_ERRO(errno); }

// ---------------------------------------------------------------- memória
// O app usa a memória livre para decidir qualidade (threads do vídeo, imagens do Telegram...).
// Os limites dele foram pensados para o PS4 (~180 MB livres no menu); aqui informa o que o Android
// deixa usar, sem passar de 1 GB para os limites continuarem fazendo sentido.
int32_t sceKernelAvailableFlexibleMemorySize(size_t* livre) {
    uint64_t b = hnPlatMemoriaLivre();
    if (b > (1ull << 30)) b = 1ull << 30;
    if (livre) *livre = (size_t)b;
    return 0;
}
size_t sceKernelGetDirectMemorySize(void) { return (size_t)1 << 30; }

#define HN_MAX_DIRETA 64
static struct { void* p; size_t tam; } hnDireta[HN_MAX_DIRETA];
static pthread_mutex_t hnDiretaTrava = PTHREAD_MUTEX_INITIALIZER;
// Memória "direta" do PS4 (buffers de tela): aqui é memória comum alinhada. 'fisico' é um índice.
int sceKernelAllocateDirectMemory(off_t ini, off_t fim, size_t tam, size_t alinhamento, int tipo, off_t* fisico) {
    (void)ini; (void)fim; (void)tipo;
    if (alinhamento < 64) alinhamento = 64;
    void* p = NULL;
    if (posix_memalign(&p, alinhamento, tam) != 0 || !p) return HN_ERRO(ENOMEM);
    memset(p, 0, tam);
    pthread_mutex_lock(&hnDiretaTrava);
    for (int i = 0; i < HN_MAX_DIRETA; i++) if (!hnDireta[i].p) {
        hnDireta[i].p = p; hnDireta[i].tam = tam;
        pthread_mutex_unlock(&hnDiretaTrava);
        if (fisico) *fisico = (off_t)(i + 1) << 24;
        return 0;
    }
    pthread_mutex_unlock(&hnDiretaTrava);
    free(p);
    return HN_ERRO(ENOMEM);
}
int32_t sceKernelMapDirectMemory(void** endereco, size_t tam, int prot, int flags, off_t fisico, size_t alinhamento) {
    (void)tam; (void)prot; (void)flags; (void)alinhamento;
    int i = (int)(fisico >> 24) - 1;
    if (i < 0 || i >= HN_MAX_DIRETA || !hnDireta[i].p) return HN_ERRO(EINVAL);
    if (endereco) *endereco = hnDireta[i].p;
    return 0;
}
int32_t sceKernelMapNamedDirectMemory(void** endereco, size_t tam, int prot, int flags, off_t fisico, size_t alinhamento, const char* nome) {
    (void)nome; return sceKernelMapDirectMemory(endereco, tam, prot, flags, fisico, alinhamento);
}
int32_t sceKernelReleaseDirectMemory(off_t fisico, size_t tam) {
    (void)tam;
    int i = (int)(fisico >> 24) - 1;
    if (i < 0 || i >= HN_MAX_DIRETA) return HN_ERRO(EINVAL);
    pthread_mutex_lock(&hnDiretaTrava);
    free(hnDireta[i].p); hnDireta[i].p = NULL;
    pthread_mutex_unlock(&hnDiretaTrava);
    return 0;
}
int sceKernelMunmap(void* p, size_t tam) { (void)p; (void)tam; return 0; }
int sceKernelMprotect(const void* p, size_t tam, int prot) {
#ifndef _WIN32
    long pagina = sysconf(_SC_PAGESIZE);
    uintptr_t ini = (uintptr_t)p & ~(uintptr_t)(pagina - 1);
    return mprotect((void*)ini, tam + ((uintptr_t)p - ini), prot) == 0 ? 0 : HN_ERRO(errno);
#else
    (void)p; (void)tam; (void)prot; return 0;
#endif
}

// ---------------------------------------------------------------- temperatura
static int hnLerTemperatura(int zona) {
    char caminho[128];
    snprintf(caminho, sizeof(caminho), "/sys/class/thermal/thermal_zone%d/temp", zona);
    FILE* f = fopen(caminho, "r");
    if (!f) return -1;
    long v = -1;
    if (fscanf(f, "%ld", &v) != 1) v = -1;
    fclose(f);
    if (v > 1000) v /= 1000;   // a maioria informa em milésimos de grau
    return (int)v;
}
int sceKernelGetCpuTemperature(uint32_t* temperatura) {
    int t = -1;
    for (int z = 0; z < 8 && t <= 0; z++) t = hnLerTemperatura(z);
    if (t <= 0) return HN_ERRO(ENOENT);
    if (temperatura) *temperatura = (uint32_t)t;
    return 0;
}
int sceKernelGetSocSensorTemperature(int sensor, uint32_t* temperatura) {
    int t = hnLerTemperatura(sensor + 1);
    if (t <= 0) return sceKernelGetCpuTemperature(temperatura);
    if (temperatura) *temperatura = (uint32_t)t;
    return 0;
}

// ---------------------------------------------------------------- módulos (.prx -> .so)
// Núcleos de emulador: no PS4 são .prx em /data/HyperNeiva/nucleos; no Android são .so dentro do APK
// (lib/<abi>/libNOME_libretro.so). O caminho pedido é trocado pelo nome da biblioteca.
#define HN_MAX_MOD 32
static void* hnModulos[HN_MAX_MOD];
static void hnNomeSo(const char* caminho, char* saida, size_t tam) {
    const char* base = strrchr(caminho, '/'); base = base ? base + 1 : caminho;
    char nome[200]; snprintf(nome, sizeof(nome), "%s", base);
    char* ponto = strrchr(nome, '.'); if (ponto) *ponto = 0;
    snprintf(saida, tam, "lib%s.so", nome);
}
uint32_t sceKernelLoadStartModule(const char* caminho, size_t argc, const void* argv, uint32_t flags, void* opcao, int* resultado) {
    (void)argc; (void)argv; (void)flags; (void)opcao;
    if (resultado) *resultado = 0;
    if (!caminho) return HN_ERRO(EINVAL);
    // Módulos do sistema do PS4 (libkernel, libSceSystemService): não existem aqui.
    if (strstr(caminho, ".sprx") || !strncmp(caminho, "lib", 3)) return HN_ERRO(ENOENT);
#ifndef _WIN32
    char so[256]; hnNomeSo(caminho, so, sizeof(so));
    void* h = dlopen(so, RTLD_NOW | RTLD_LOCAL);
    if (!h) { char tr[1024]; h = dlopen(hnPlatTraduzir(caminho, tr, sizeof(tr)), RTLD_NOW | RTLD_LOCAL); }
    if (!h) { hnPlatLog("dlopen %s falhou: %s", so, dlerror()); return HN_ERRO(ENOENT); }
    for (int i = 0; i < HN_MAX_MOD; i++) if (!hnModulos[i]) { hnModulos[i] = h; return i + 1; }
    dlclose(h);
#endif
    return HN_ERRO(ENOMEM);
}
int sceKernelDlsym(int modulo, const char* nome, void** endereco) {
    if (modulo < 1 || modulo > HN_MAX_MOD || !hnModulos[modulo - 1]) return HN_ERRO(EINVAL);
#ifndef _WIN32
    void* p = dlsym(hnModulos[modulo - 1], nome);
    if (endereco) *endereco = p;
    return p ? 0 : HN_ERRO(ENOENT);
#else
    (void)nome; (void)endereco; return HN_ERRO(ENOENT);
#endif
}
int sceKernelStopUnloadModule(int modulo, size_t argc, const void* argv, uint32_t flags, void* opcao, int* resultado) {
    (void)argc; (void)argv; (void)flags; (void)opcao;
    if (resultado) *resultado = 0;
    if (modulo < 1 || modulo > HN_MAX_MOD || !hnModulos[modulo - 1]) return HN_ERRO(EINVAL);
#ifndef _WIN32
    dlclose(hnModulos[modulo - 1]);
#endif
    hnModulos[modulo - 1] = NULL;
    return 0;
}
int sceKernelGetModuleList(int* lista, size_t max, size_t* total) { (void)lista; (void)max; if (total) *total = 0; return 0; }
int sceKernelGetModuleInfo(int modulo, void* info) { (void)modulo; (void)info; return HN_ERRO(ENOENT); }
void sceKernelExitProcess(int codigo) { exit(codigo); }

// ---------------------------------------------------------------- threads
// Prioridade do PS4: 256 (mais alta) a 767; o app usa 300 (som), 380 (emulador) e 400 (vídeo).
#define HN_MAX_PRIO 64
static struct { pthread_t t; int prio; } hnPrio[HN_MAX_PRIO];
static pthread_mutex_t hnPrioTrava = PTHREAD_MUTEX_INITIALIZER;
pthread_t scePthreadSelf(void) { return pthread_self(); }
int scePthreadSetprio(pthread_t t, int prio) {
    pthread_mutex_lock(&hnPrioTrava);
    int livre = -1, achou = -1;
    for (int i = 0; i < HN_MAX_PRIO; i++) {
        if (hnPrio[i].prio && pthread_equal(hnPrio[i].t, t)) achou = i;
        else if (!hnPrio[i].prio && livre < 0) livre = i;
    }
    int k = achou >= 0 ? achou : livre;
    if (k >= 0) { hnPrio[k].t = t; hnPrio[k].prio = prio; }
    pthread_mutex_unlock(&hnPrioTrava);
#ifdef __ANDROID__
    // nice: som -16 (THREAD_PRIORITY_URGENT_AUDIO é -19), vídeo/emulador -8, resto 0.
    int nice = prio <= 320 ? -16 : prio <= 420 ? -8 : prio >= 700 ? 10 : 0;
    if (pthread_equal(t, pthread_self())) setpriority(PRIO_PROCESS, 0, nice);
    else setpriority(PRIO_PROCESS, pthread_gettid_np(t), nice);
#endif
    return 0;
}
int scePthreadGetprio(pthread_t t, int* prio) {
    int p = 700;
    pthread_mutex_lock(&hnPrioTrava);
    for (int i = 0; i < HN_MAX_PRIO; i++) if (hnPrio[i].prio && pthread_equal(hnPrio[i].t, t)) p = hnPrio[i].prio;
    pthread_mutex_unlock(&hnPrioTrava);
    if (prio) *prio = p;
    return 0;
}
int scePthreadSetaffinity(pthread_t t, uint64_t mascara) { (void)t; (void)mascara; return 0; }   // o Android escolhe os núcleos
int scePthreadGetaffinity(pthread_t t, uint64_t* mascara) { (void)t; if (mascara) *mascara = 0x7F; return 0; }

// ---------------------------------------------------------------- Sysmodule
int sceSysmoduleLoadModule(uint16_t id) { (void)id; return 0; }
int sceSysmoduleUnloadModule(uint16_t id) { (void)id; return 0; }
int sceSysmoduleIsLoaded(uint16_t id) { (void)id; return 0; }
uint32_t sceSysmoduleLoadModuleInternal(uint32_t id) { (void)id; return 0; }
int sceSysmoduleUnloadModuleInternal(uint32_t id) { (void)id; return 0; }
