// hn_plat: som (sceAudioOut* e sceAudioIn*).
// Saída: cada porta do PS4 (blocos de N amostras, 48 kHz) vira uma fila; o callback do SDL mistura as
// filas. sceAudioOutOutput bloqueia enquanto a fila tem mais de ~4 blocos, como no PS4: é isso que dá
// o ritmo das threads de som do app (música, vídeo, emulador, efeitos).
// Entrada: microfone pelo SDL (permissão RECORD_AUDIO pedida pelo Java), com o mesmo formato pedido.
#include "hn_plat.h"
#include <SDL.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <pthread.h>

#define HN_TAXA 48000
#define HN_PORTAS 16
#define HN_FILA (HN_TAXA / 2)   // 0,5 s por porta (quadros estéreo)

typedef struct {
    bool aberta; int blocos; int formato;   // 0 S16 mono, 1 S16 estéreo, 3 float mono, 4 float estéreo
    int16_t fila[HN_FILA * 2]; int ini, qtd; int volE, volD;
    uint64_t medEntregue, medChamadas, medEsperaUs, medQtdSoma;   // medição (5 s)
} HnPorta;
static HnPorta* hnPortas[HN_PORTAS];
static SDL_AudioDeviceID hnSaida = 0;
static pthread_mutex_t hnSomTrava = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t hnSomSinal = PTHREAD_COND_INITIALIZER;

// Rajadas: em alguns aparelhos (TV TCL/Realtek) o AudioTrack pede o som de 64 em 64 ms, 6 callbacks
// seguidos de 512 quadros. Com a fila limitada a 4 blocos (como no PS4) só 1024 dos 3072 saíam e o
// resto era silêncio: o relógio do vídeo (que segue o áudio) andava a 0,4x. A fila de cada porta
// aceita a maior rajada já vista mais um bloco.
static int hnRajadaAtual = 0, hnMaiorRajada = 0; static uint64_t hnRajadaUltimoUs = 0;
// Medição: quadros pedidos pelo Android e entregues pelas portas, por 5 s.
static uint64_t hnSomInicio = 0, hnSomPedidos = 0, hnSomEntregues = 0, hnSomChamadas = 0;
static void hnMisturar(void* u, Uint8* destino, int bytes) {
    (void)u;
    int quadros = bytes / 4;
    uint64_t agora = hnPlatMicros();
    hnRajadaAtual = (agora - hnRajadaUltimoUs < 3000) ? hnRajadaAtual + quadros : quadros;
    hnRajadaUltimoUs = agora;
    if (hnRajadaAtual > hnMaiorRajada && hnRajadaAtual <= HN_FILA / 2) {
        hnMaiorRajada = hnRajadaAtual;
        if (hnMaiorRajada > 1024) hnPlatLog("som: o aparelho pede rajadas de %d quadros", hnMaiorRajada);
    }
    if (!hnSomInicio) hnSomInicio = agora;
    hnSomPedidos += (uint64_t)quadros; hnSomChamadas++;
    if (hnPlatDiag && agora - hnSomInicio >= 5000000) {
        double seg = (agora - hnSomInicio) / 1e6;
        hnPlatLog("som 5s: pedidos %.0f/s, %llu callbacks", hnSomPedidos / seg, (unsigned long long)hnSomChamadas);
        for (int p = 0; p < HN_PORTAS; p++) {
            HnPorta* po = hnPortas[p];
            if (!po || !po->aberta) continue;
            hnPlatLog("  porta %d (blocos %d, fmt %d): entregue %.0f/s, %.0f Output/s, espera media %.2f ms, fila media no callback %.0f",
                p, po->blocos, po->formato, po->medEntregue / seg, po->medChamadas / seg,
                po->medChamadas ? po->medEsperaUs / 1000.0 / po->medChamadas : 0.0, hnSomChamadas ? (double)po->medQtdSoma / hnSomChamadas : 0.0);
            po->medEntregue = po->medChamadas = po->medEsperaUs = po->medQtdSoma = 0;
        }
        hnSomInicio = agora; hnSomPedidos = hnSomEntregues = hnSomChamadas = 0;
    }
    int16_t* d = (int16_t*)destino;
    static int32_t acc[8192 * 2];
    if (quadros > 8192) quadros = 8192;
    memset(acc, 0, (size_t)quadros * 8);
    pthread_mutex_lock(&hnSomTrava);
    for (int p = 0; p < HN_PORTAS; p++) {
        HnPorta* po = hnPortas[p];
        if (!po || !po->aberta) continue;
        po->medQtdSoma += (uint64_t)po->qtd;
        int n = po->qtd < quadros ? po->qtd : quadros;
        for (int i = 0; i < n; i++) {
            int k = (po->ini + i) % HN_FILA;
            acc[i * 2] += po->fila[k * 2] * po->volE / 32768;
            acc[i * 2 + 1] += po->fila[k * 2 + 1] * po->volD / 32768;
        }
        po->ini = (po->ini + n) % HN_FILA; po->qtd -= n;
        po->medEntregue += (uint64_t)n;
    }
    pthread_cond_broadcast(&hnSomSinal);
    pthread_mutex_unlock(&hnSomTrava);
    for (int i = 0; i < quadros * 2; i++) { int32_t v = acc[i]; d[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }
    if (bytes > quadros * 4) memset(destino + quadros * 4, 0, (size_t)(bytes - quadros * 4));
}

bool hnPlatAudioIniciar(void) {
    SDL_AudioSpec quero, obtido;
    memset(&quero, 0, sizeof(quero));
    quero.freq = HN_TAXA; quero.format = AUDIO_S16SYS; quero.channels = 2; quero.samples = 512; quero.callback = hnMisturar;
    hnSaida = SDL_OpenAudioDevice(NULL, 0, &quero, &obtido, 0);
    if (!hnSaida) { hnPlatLog("som falhou: %s", SDL_GetError()); return false; }
    SDL_PauseAudioDevice(hnSaida, 0);
    hnPlatLog("som: %d Hz, bloco %d", obtido.freq, obtido.samples);
    return true;
}

int32_t sceAudioOutInit(void) { return 0; }
int32_t sceAudioOutOpen(int32_t usuario, int32_t tipo, int32_t indice, uint32_t blocos, uint32_t taxa, uint32_t formato) {
    (void)usuario; (void)tipo; (void)indice; (void)taxa;
    pthread_mutex_lock(&hnSomTrava);
    for (int p = 0; p < HN_PORTAS; p++) {
        if (hnPortas[p] && hnPortas[p]->aberta) continue;
        if (!hnPortas[p]) hnPortas[p] = (HnPorta*)calloc(1, sizeof(HnPorta));
        if (!hnPortas[p]) break;
        HnPorta* po = hnPortas[p];
        po->aberta = true; po->blocos = (int)blocos; po->formato = (int)(formato & 0xFF); po->ini = po->qtd = 0;
        po->volE = po->volD = 32768;
        pthread_mutex_unlock(&hnSomTrava);
        return p + 1;
    }
    pthread_mutex_unlock(&hnSomTrava);
    return (int32_t)0x8026000Bu;   // sem porta livre
}
int32_t sceAudioOutClose(int32_t h) {
    if (h < 1 || h > HN_PORTAS) return -1;
    pthread_mutex_lock(&hnSomTrava);
    if (hnPortas[h - 1]) { hnPortas[h - 1]->aberta = false; hnPortas[h - 1]->qtd = 0; }
    pthread_cond_broadcast(&hnSomSinal);
    pthread_mutex_unlock(&hnSomTrava);
    return 0;
}
int32_t sceAudioOutOutput(int32_t h, const void* dados) {
    if (h < 1 || h > HN_PORTAS || !hnPortas[h - 1] || !hnPortas[h - 1]->aberta) return -1;
    if (!dados) return 0;
    HnPorta* po = hnPortas[h - 1];
    int n = po->blocos;
    pthread_mutex_lock(&hnSomTrava);
    // Bloqueia como o PS4: só aceita quando a fila está curta.
    uint64_t inicioEspera = hnPlatMicros(), limite = inicioEspera + 200000;
    int teto = n * 4 > hnMaiorRajada + n ? n * 4 : hnMaiorRajada + n;
    while (po->aberta && po->qtd + n > teto && hnPlatMicros() < limite) {
        struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_nsec += 3000000; if (ts.tv_nsec >= 1000000000) { ts.tv_sec++; ts.tv_nsec -= 1000000000; }
        pthread_cond_timedwait(&hnSomSinal, &hnSomTrava, &ts);
    }
    po->medChamadas++; po->medEsperaUs += hnPlatMicros() - inicioEspera;
    if (po->qtd + n > HN_FILA) { po->ini = (po->ini + (po->qtd + n - HN_FILA)) % HN_FILA; po->qtd = HN_FILA - n; }   // atrasou: descarta o mais velho
    for (int i = 0; i < n; i++) {
        int k = (po->ini + po->qtd + i) % HN_FILA;
        int16_t e, d;
        switch (po->formato) {
        case 0: e = d = ((const int16_t*)dados)[i]; break;
        case 3: { float v = ((const float*)dados)[i]; int x = (int)(v * 32767.0f); e = d = (int16_t)(x > 32767 ? 32767 : x < -32768 ? -32768 : x); break; }
        case 4: { const float* f = (const float*)dados; int x = (int)(f[i * 2] * 32767.0f), y = (int)(f[i * 2 + 1] * 32767.0f);
                  e = (int16_t)(x > 32767 ? 32767 : x < -32768 ? -32768 : x); d = (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y); break; }
        default: e = ((const int16_t*)dados)[i * 2]; d = ((const int16_t*)dados)[i * 2 + 1]; break;
        }
        po->fila[k * 2] = e; po->fila[k * 2 + 1] = d;
    }
    po->qtd += n;
    pthread_mutex_unlock(&hnSomTrava);
    return n;
}
int32_t sceAudioOutSetVolume(int32_t h, int32_t flag, int32_t* vol) {
    if (h < 1 || h > HN_PORTAS || !hnPortas[h - 1] || !vol) return -1;
    if (flag & 1) hnPortas[h - 1]->volE = vol[0];
    if (flag & 2) hnPortas[h - 1]->volD = vol[1];
    return 0;
}
int32_t sceAudioOutSetMixLevelPadSpk(int32_t h, int32_t nivel) { (void)h; (void)nivel; return 0; }
int32_t sceAudioOutGetLastOutputTime(int32_t h, uint64_t* t) { (void)h; if (t) *t = hnPlatMicros(); return 0; }

// ---------------------------------------------------------------- microfone
#define HN_MICS 4
typedef struct { SDL_AudioDeviceID dev; int blocos, taxa; bool estereo; } HnMic;
static HnMic hnMics[HN_MICS];
int sceAudioInInit(void) { return 0; }
int sceAudioInOpen(int usuario, int tipo, int indice, unsigned int blocos, unsigned int taxa, unsigned int formato) {
    (void)usuario; (void)tipo; (void)indice;
    for (int m = 0; m < HN_MICS; m++) {
        if (hnMics[m].dev) continue;
        SDL_AudioSpec quero, obtido; memset(&quero, 0, sizeof(quero));
        quero.freq = (int)taxa; quero.format = AUDIO_S16SYS; quero.channels = (formato & 1) ? 2 : 1; quero.samples = (Uint16)blocos;
        SDL_AudioDeviceID d = SDL_OpenAudioDevice(NULL, 1, &quero, &obtido, 0);
        if (!d) { hnPlatLog("microfone falhou: %s", SDL_GetError()); return (int)0x80260109u; }
        hnMics[m].dev = d; hnMics[m].blocos = (int)blocos; hnMics[m].taxa = (int)taxa; hnMics[m].estereo = quero.channels == 2;
        SDL_PauseAudioDevice(d, 0);
        return m + 1;
    }
    return (int)0x80260109u;
}
// Bloqueia até ter um bloco inteiro, como no PS4.
int sceAudioInInput(int h, void* destino) {
    if (h < 1 || h > HN_MICS || !hnMics[h - 1].dev) return -1;
    HnMic* m = &hnMics[h - 1];
    Uint32 bytes = (Uint32)(m->blocos * (m->estereo ? 4 : 2));
    uint64_t limite = hnPlatMicros() + 500000;
    while (SDL_GetQueuedAudioSize(m->dev) < bytes && hnPlatMicros() < limite) SDL_Delay(2);
    Uint32 lidos = SDL_DequeueAudio(m->dev, destino, bytes);
    if (lidos < bytes) memset((uint8_t*)destino + lidos, 0, bytes - lidos);
    return m->blocos;
}
int sceAudioInClose(int h) {
    if (h < 1 || h > HN_MICS || !hnMics[h - 1].dev) return -1;
    SDL_CloseAudioDevice(hnMics[h - 1].dev);
    hnMics[h - 1].dev = 0;
    return 0;
}
