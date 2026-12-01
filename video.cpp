#ifdef __INTELLISENSE__
#ifndef __builtin_va_list
#define __builtin_va_list void*
#endif
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <sys/stat.h>
#include <time.h>
#include <stdarg.h>
#include <pthread.h>
#if defined(__x86_64__)
#include <emmintrin.h>
#endif
#include <orbis/libkernel.h>
#include <orbis/AudioOut.h>
#include <orbis/UserService.h>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswscale/swscale.h>
#include <libswresample/swresample.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libavutil/error.h>
#ifdef HN_ANDROID
#include <libavcodec/mediacodec.h>
#endif
}

#include "video.h"
#include "graphics.h"
#include "audio.h"

extern int32_t global_uId;
extern char msgStatus[128];
extern int msgTimer;
extern void desenharTexto(uint32_t* buffer, const char* texto, int tamanho, int x, int y, uint32_t corCorpo);
extern void desenharMenuPlayerVideo(uint32_t* p);
extern bool menu_video_aberto, pip_selecionado;

// ==========================================
// VARIÁVEIS GLOBAIS DO VÍDEO (Declaradas cedo para a IA enxergar)
// ==========================================
bool videoRodando = false, video_pausado = false, video_minimizado = false;
static bool video_pausado_por_tela = false;
bool bloqueio_audio_nativo = false;
extern void retomarMusicaAposVideo();
bool video_repetir = true, video_telegram = false, video_repetir_telegram = false;
// Mensagem que veio com o vídeo, já desenhada pelo Telegram: aqui só é copiada para a tela.
uint32_t* video_legenda_pixels = NULL;
volatile int video_legenda_altura = 0;
volatile bool video_legenda_visivel = false;
static volatile bool video_terminou = false;
char ultimo_video_tocado[512] = "";

// Legendas (menu_video.cpp).
void legendaAbrirVideo(AVFormatContext* fc, const char* caminho, double base, bool remoto);
void legendaFecharVideo();
bool legendaQuerStream(int indice);
void legendaPacote(AVStream* st, AVPacket* pkt);
unsigned legendaIdEm(double t);
void legendaDesenhar(uint32_t* tela, double t, bool controles);
static unsigned ultimaLegenda = 0;
char path_pasta_video[512] = "";
double video_time_current = 0;
double audio_time_current = 0;
double video_time_total = 0;
double video_fps_multiplier = 1.0;

// ==========================================
// SISTEMA DE LOG DE PERFORMANCE (V2)
// ==========================================
#define LOG_VERSION "v2"
#define LOG_PATH "/data/HyperNeiva/video_debug_log.txt"
#define LOG_PATH_ANTIGO "/data/HyperNeiva/video_debug_log.old.txt"
#define LOG_TAMANHO_MAXIMO (4 * 1024 * 1024)

void logVideoInfo(const char* formato, ...) {
    FILE* f = fopen(LOG_PATH, "a");
    if (!f) return;

    time_t now = time(NULL);
    struct tm* t = localtime(&now);
    char time_str[32];
    strftime(time_str, sizeof(time_str), "[%Y-%m-%d %H:%M:%S]", t);

    fprintf(f, "[%s] %s ", LOG_VERSION, time_str);

    va_list args;
    va_start(args, formato);
    vfprintf(f, formato, args);
    va_end(args);

    fprintf(f, "\n");
    fclose(f);
}

static void rotacionarLogVideo() {
    struct stat info;
    if (stat(LOG_PATH, &info) == 0 && info.st_size > LOG_TAMANHO_MAXIMO) {
        remove(LOG_PATH_ANTIGO);
        rename(LOG_PATH, LOG_PATH_ANTIGO);
    }
}

// ==========================================
// VARIÁVEIS DE INTERFACE (Para o main.cpp não dar erro)
// ==========================================
bool exibir_botao_pular = false;
char info_nome_arquivo[256] = "", info_resolucao[64] = "", info_datas[128] = "";
char info_nome[128] = "", info_ext[16] = "", info_res[32] = "", info_aspect[32] = "";
char info_fps[16] = "", info_data_cria[32] = "", info_data_mod[32] = "";
float smoothSelEsq = 0.0f;
float smoothSelDir = 0.0f;

// ==========================================
// VARIÁVEIS GLOBAIS DO VÍDEO
// ==========================================
bool mostrar_hud_perf = false;
int frame_skip = 0, video_volume = 100, comando_trocar_video = 0;
int pip_x = 110, pip_y = 90, pip_w = 768, pip_h = 432;
int total_audios = 0, total_legendas = 0;
double fps_video = 24.0, tempo_pulo_alvo = 0;

bool mostrar_timeline = false;
uint32_t thumb_cache[10][192 * 108];
bool thumb_ready[10];

bool bloqueio_fechar_video = false;

struct TrackInfo { char nome[64]; };
TrackInfo audios_encontrados[10], legendas_encontradas[10];

struct VideoMarker { char nome[128]; double inicio; double fim; };
VideoMarker markers[50];
int total_markers = 0;

void pularParaTempo(double tempo);

// ==========================================
// MOTOR DE VÍDEO: VISÃO GERAL
// ------------------------------------------
// Cada etapa roda na sua própria thread, para uma etapa lenta nunca travar as outras:
//
//   demux --> filaVideo --> decodificação (N threads do FFmpeg) --> filaFrames --> apresentador
//         --> filaAudio --> áudio --> anel --> misturarAudioVideo (thread de som do app)
//
// O áudio é o relógio mestre. Se o vídeo atrasar ele descarta quadros em vez de andar em
// câmera lenta. O apresentador é sincronizado com o vsync e desenha sem depender do loop
// principal, então um menu pesado no PiP não atrasa o vídeo. Tela cheia nem desenha o menu.
// ==========================================
#define AUDIO_TAXA 48000
#define VIDEO_RING_BUFFER_SIZE (AUDIO_TAXA * 2 * 4)
#define AUDIO_RING_ALVO (AUDIO_TAXA * 2)            // ~1 s de áudio à frente, no máximo
#define AUDIO_BUFFER_FRAMES AUDIO_TAXA

#define FILA_VIDEO_CAP 1024
#define FILA_AUDIO_CAP 2048
#define FILA_VIDEO_MAX_BYTES (32 * 1024 * 1024)
// Vídeo do Telegram/celular/PC: o app já está perto do limite de memória (log: 0 MB livres com
// 1080p do Telegram e quedas). 12 MB ainda são uns 20 s de 1080p adiantados.
#define FILA_VIDEO_MAX_BYTES_REDE (12 * 1024 * 1024)
static bool filaVideoLeve = false;
// IPTV define o tamanho do "cache" antes de abrir o canal (iptv.h); vale só para esse vídeo,
// depois volta ao padrão. 0 = usa o padrão (nenhum pedido pendente).
static size_t filaVideoLimiteRedePendente = 0;
static size_t filaVideoLimiteRedeAtual = FILA_VIDEO_MAX_BYTES_REDE;
void videoDefinirCacheRedeIptv(size_t bytes) { filaVideoLimiteRedePendente = bytes ? bytes : 1; }
// Codec preferido ao abrir um canal com mais de uma faixa de vídeo (raro: HLS multi-variante).
// -1 = nenhuma preferência (primeira faixa de vídeo encontrada, como sempre foi).
static int videoCodecPreferidoPendente = -1;
void videoDefinirCodecPreferidoIptv(int pref) { videoCodecPreferidoPendente = pref; }   // 0 HEVC, 1 AVC, 2 AV1
// User-Agent/timeout/proxy para abrir o próximo vídeo por HTTP puro (sem TLS: iptv.h cuida do https/HLS).
static char videoHttpUserAgentPendente[160] = ""; static bool videoHttpTimeoutPendente = true; static char videoHttpProxyPendente[128] = "";
void videoDefinirOpcoesHttpIptv(const char* userAgent, bool timeoutOn, const char* proxy) {
    snprintf(videoHttpUserAgentPendente, sizeof(videoHttpUserAgentPendente), "%s", userAgent ? userAgent : "");
    videoHttpTimeoutPendente = timeoutOn;
    snprintf(videoHttpProxyPendente, sizeof(videoHttpProxyPendente), "%s", proxy ? proxy : "");
}
// Prazo para ABRIR um vídeo de rede (IPTV): a abertura roda na thread da tela, então um canal
// fora do ar, bloqueado ou num formato que o leitor não entende travava o app sem mensagem.
// Vale só durante avformat_open_input/find_stream_info; depois volta a 0 (sem prazo), para não
// interferir na reprodução. Vídeo local e do Telegram não usam prazo.
#define PRAZO_ABERTURA_REDE_US 20000000ULL
static volatile uint64_t prazoAberturaUs = 0;
static int interromperAberturaRede(void*) { return prazoAberturaUs && sceKernelGetProcessTime() > prazoAberturaUs; }
bool videoAberturaEstourou() { return prazoAberturaUs && sceKernelGetProcessTime() > prazoAberturaUs; }
#define FILA_FRAMES_CAP 8

#define PILHA_THREAD (2 * 1024 * 1024)
#define PRIORIDADE_APRESENTADOR 400                  // 256 = máxima, 767 = mínima, 700 = padrão
#define THREADS_CONVERSAO 3

#define ESPERA_REDUCAO_INICIAL_US 4000000ULL
#define ESPERA_REDUCAO_MAXIMA_US 64000000ULL

// Variáveis escritas pelo loop principal e lidas aqui nas outras threads: a leitura precisa ir
// mesmo à memória, senão o otimizador (LTO) pode mantê-las fixas dentro do laço da thread.
template <typename T>
static inline T lerCompartilhado(const T& valor) { return *(const volatile T*)&valor; }
// Quando as threads do último vídeo terminaram (pararVideo). O Telegram consulta para a troca.
uint64_t videoFimUs = 0;

#if !defined(_WIN32) && !defined(HN_ANDROID)   // só no PS4 (o crash ao criar threads é do console): o link do build_pkg passa --wrap para estas quatro funções
// ==========================================
// THREADS REAPROVEITADAS (ld.lld --wrap=pthread_create,pthread_join,pthread_detach,pthread_cancel)
// ==========================================
// Logs de 18/11: o app caía sem passar pelo registrador de crash sempre que um vídeo abria poucos
// segundos depois de outro fechar (troca de episódio do Telegram, Stremio, IPTV), ao criar threads
// (as do FFmpeg ou as do player). A sonda da 4.18 (criar e juntar 5 threads) e a abertura em thread
// auxiliar da 4.11 caíram do mesmo jeito; minutos depois, abria normal. Esperar 6 s não bastou.
// Aqui nenhuma thread morre: a função terminou, a thread fica parada esperando a próxima tarefa, e
// um pthread_create seguinte reaproveita. pthread_self() dentro da tarefa devolve o mesmo valor que
// o pthread_create entregou.
#include <pthread.h>
#include <string.h>
#include <stdint.h>

extern "C" {
int __real_pthread_create(pthread_t*, const pthread_attr_t*, void* (*)(void*), void*);
int __real_pthread_join(pthread_t, void**);
int __real_pthread_detach(pthread_t);
int __real_pthread_cancel(pthread_t);
}
#ifndef HN_POOL_PC
extern "C" int hnPoolGetprio(pthread_t, int*) __asm__("scePthreadGetprio");
extern "C" int hnPoolSetprio(pthread_t, int) __asm__("scePthreadSetprio");
extern "C" int hnPoolGetafin(pthread_t, uint64_t*) __asm__("scePthreadGetaffinity");
extern "C" int hnPoolSetafin(pthread_t, uint64_t) __asm__("scePthreadSetaffinity");
#endif

enum { HN_T_LIVRE = 0, HN_T_OCUPADA, HN_T_ACABOU, HN_T_MORTA };
struct HnTrabalhadora {
    pthread_t real;
    pthread_mutex_t m;
    pthread_cond_t c;
    void* (*funcao)(void*);
    void* arg;
    void* retorno;
    volatile int estado;
    bool solta;        // detach: ninguém vai juntar, volta a ficar livre sozinha
    bool cancelada;    // pthread_cancel: a thread morre de verdade (só o UDP do FFmpeg faz isso)
    size_t pilha;
};
#define HN_MAX_TRABALHADORAS 160
static HnTrabalhadora hnTrab[HN_MAX_TRABALHADORAS];
static volatile int hnTotalTrab = 0;
static pthread_mutex_t hnPoolTrava = PTHREAD_MUTEX_INITIALIZER;
static volatile unsigned hnPoolCriadas = 0, hnPoolReusos = 0, hnPoolDiretas = 0;

static void* hnTrabLaco(void* p) {
    HnTrabalhadora* t = (HnTrabalhadora*)p;
#ifndef HN_POOL_PC
    int prio = -1; uint64_t afin = 0;
    bool temPrio = hnPoolGetprio(pthread_self(), &prio) == 0;
    bool temAfin = hnPoolGetafin(pthread_self(), &afin) == 0;
#endif
    int velho;
    pthread_mutex_lock(&t->m);
    for (;;) {
        // Parada, ninguém pode cancelar (cond_wait é ponto de cancelamento).
        pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &velho);
        while (t->estado != HN_T_OCUPADA) pthread_cond_wait(&t->c, &t->m);
        void* (*funcao)(void*) = t->funcao;
        void* arg = t->arg;
        pthread_mutex_unlock(&t->m);
        pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, &velho);
        void* r = funcao(arg);
        pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &velho);
#ifndef HN_POOL_PC
        // A tarefa pode ter mudado a prioridade (apresentador 400, som 300) ou os núcleos.
        if (temPrio) hnPoolSetprio(pthread_self(), prio);
        if (temAfin) hnPoolSetafin(pthread_self(), afin);
#endif
        pthread_mutex_lock(&t->m);
        t->retorno = r;
        if (t->solta) { t->solta = false; t->estado = HN_T_LIVRE; }
        else t->estado = HN_T_ACABOU;
        pthread_cond_broadcast(&t->c);
    }
    return NULL;
}

static HnTrabalhadora* hnAcharTrab(pthread_t h) {
    int n = hnTotalTrab;
    for (int i = 0; i < n; i++) if (hnTrab[i].estado != HN_T_MORTA && pthread_equal(hnTrab[i].real, h)) return &hnTrab[i];
    return NULL;
}

static size_t hnPilhaPadrao() {
    static size_t padrao = 0;
    if (!padrao) {
        pthread_attr_t a; pthread_attr_init(&a);
        if (pthread_attr_getstacksize(&a, &padrao) != 0 || padrao == 0) padrao = 64 * 1024;
        pthread_attr_destroy(&a);
    }
    return padrao;
}

extern "C" int __wrap_pthread_create(pthread_t* thr, const pthread_attr_t* attr, void* (*funcao)(void*), void* arg) {
    size_t pilha = hnPilhaPadrao();
    int desligada = PTHREAD_CREATE_JOINABLE;
    if (attr) {
        size_t s = 0;
        if (pthread_attr_getstacksize(attr, &s) == 0 && s > 0) pilha = s;
        pthread_attr_getdetachstate(attr, &desligada);
    }
    pthread_mutex_lock(&hnPoolTrava);
    // Reaproveita a parada com a menor pilha que serve.
    HnTrabalhadora* t = NULL;
    for (int i = 0; i < hnTotalTrab; i++) {
        HnTrabalhadora* c = &hnTrab[i];
        if (c->estado != HN_T_LIVRE || c->pilha < pilha) continue;
        if (!t || c->pilha < t->pilha) t = c;
    }
    if (t) {
        pthread_mutex_lock(&t->m);
        t->funcao = funcao; t->arg = arg; t->retorno = NULL;
        t->solta = desligada == PTHREAD_CREATE_DETACHED; t->cancelada = false;
        t->estado = HN_T_OCUPADA;
        *thr = t->real;
        pthread_cond_broadcast(&t->c);
        pthread_mutex_unlock(&t->m);
        hnPoolReusos++;
        pthread_mutex_unlock(&hnPoolTrava);
        return 0;
    }
    // Vaga de uma que morreu (cancelada) ou uma nova.
    for (int i = 0; i < hnTotalTrab && !t; i++) if (hnTrab[i].estado == HN_T_MORTA) t = &hnTrab[i];
    bool nova = !t && hnTotalTrab < HN_MAX_TRABALHADORAS;
    if (nova) t = &hnTrab[hnTotalTrab];
    if (!t) {
        // Tabela cheia: thread comum, como antes.
        pthread_mutex_unlock(&hnPoolTrava);
        hnPoolDiretas++;
        return __real_pthread_create(thr, attr, funcao, arg);
    }
    if (nova) { pthread_mutex_init(&t->m, NULL); pthread_cond_init(&t->c, NULL); }
    t->funcao = funcao; t->arg = arg; t->retorno = NULL;
    t->solta = desligada == PTHREAD_CREATE_DETACHED; t->cancelada = false;
    t->pilha = pilha;
    t->estado = HN_T_OCUPADA;
    pthread_attr_t a; pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, pilha);
    int r = __real_pthread_create(&t->real, &a, hnTrabLaco, t);
    pthread_attr_destroy(&a);
    if (r != 0) {
        t->estado = HN_T_MORTA;
        pthread_mutex_unlock(&hnPoolTrava);
        return r;
    }
    if (nova) hnTotalTrab = hnTotalTrab + 1;
    *thr = t->real;
    hnPoolCriadas++;
    pthread_mutex_unlock(&hnPoolTrava);
    return 0;
}

extern "C" int __wrap_pthread_join(pthread_t h, void** retorno) {
    pthread_mutex_lock(&hnPoolTrava);
    HnTrabalhadora* t = hnAcharTrab(h);
    pthread_mutex_unlock(&hnPoolTrava);
    if (!t) return __real_pthread_join(h, retorno);
    pthread_mutex_lock(&t->m);
    while (t->estado == HN_T_OCUPADA && !t->cancelada) pthread_cond_wait(&t->c, &t->m);
    if (t->cancelada && t->estado == HN_T_OCUPADA) {
        pthread_mutex_unlock(&t->m);
        int r = __real_pthread_join(h, retorno);
        pthread_mutex_lock(&hnPoolTrava);
        t->estado = HN_T_MORTA;
        pthread_mutex_unlock(&hnPoolTrava);
        return r;
    }
    if (retorno) *retorno = t->retorno;
    t->estado = HN_T_LIVRE;
    pthread_mutex_unlock(&t->m);
    return 0;
}

extern "C" int __wrap_pthread_detach(pthread_t h) {
    pthread_mutex_lock(&hnPoolTrava);
    HnTrabalhadora* t = hnAcharTrab(h);
    pthread_mutex_unlock(&hnPoolTrava);
    if (!t) return __real_pthread_detach(h);
    pthread_mutex_lock(&t->m);
    if (t->estado == HN_T_ACABOU) t->estado = HN_T_LIVRE;
    else if (t->estado == HN_T_OCUPADA) t->solta = true;
    pthread_mutex_unlock(&t->m);
    return 0;
}

extern "C" int __wrap_pthread_cancel(pthread_t h) {
    pthread_mutex_lock(&hnPoolTrava);
    HnTrabalhadora* t = hnAcharTrab(h);
    pthread_mutex_unlock(&hnPoolTrava);
    if (t) {
        pthread_mutex_lock(&t->m);
        if (t->estado != HN_T_OCUPADA) { pthread_mutex_unlock(&t->m); return 0; }
        t->cancelada = true;
        pthread_mutex_unlock(&t->m);
    }
    return __real_pthread_cancel(h);
}

// Para o log: quantas threads existem e quantas vezes uma foi reaproveitada.
void hnPoolInfo(int* total, unsigned* criadas, unsigned* reusos, unsigned* diretas) {
    *total = hnTotalTrab; *criadas = hnPoolCriadas; *reusos = hnPoolReusos; *diretas = hnPoolDiretas;
}
#endif

static AVFormatContext* pFormatCtx = NULL;
static AVCodecContext* pCodecCtx = NULL, * aCodecCtx = NULL;
static SwrContext* swr_ctx = NULL;
static uint8_t* audio_out_buffer = NULL;
static int videoStream = -1, audioStream = -1;
static bool temAudio = false;
static AVRational tbVideo = { 1, 1 }, tbAudio = { 1, 1 };
static double tempoBaseArquivo = 0.0;
static double duracaoFrame = 1.0 / 24.0;

// ---- Threads ----
static pthread_t thDemux, thVideo, thAudio, thApresentador;
static bool thDemuxViva = false, thVideoViva = false, thAudioViva = false, thApresentadorViva = false;
static volatile bool pararThreads = false;

// ---- Busca: cada seek/repetição muda o serial, e tudo com serial antigo é jogado fora ----
static volatile int serialAtual = 1;
static volatile bool seekPedido = false;
static volatile double seekAlvo = 0.0;

// ---- Filas de pacotes (um produtor, um consumidor, sem trava) ----
enum { ENTRADA_PACOTE = 0, ENTRADA_FLUSH = 1, ENTRADA_FIM = 2 };
struct EntradaPacote { AVPacket* pkt; int serial; int tipo; double alvo; };
struct FilaPacotes {
    EntradaPacote* itens;
    int capacidade;
    int cabeca;
    int cauda;
    int64_t bytes;
};
static FilaPacotes filaVideo = { NULL, 0, 0, 0, 0 }, filaAudio = { NULL, 0, 0, 0, 0 };

static bool filaPacotesPush(FilaPacotes* f, const EntradaPacote& e) {
    int cauda = __atomic_load_n(&f->cauda, __ATOMIC_RELAXED);
    int proximo = (cauda + 1) % f->capacidade;
    if (proximo == __atomic_load_n(&f->cabeca, __ATOMIC_ACQUIRE)) return false;
    f->itens[cauda] = e;
    if (e.pkt) __atomic_add_fetch(&f->bytes, (int64_t)e.pkt->size, __ATOMIC_RELAXED);
    __atomic_store_n(&f->cauda, proximo, __ATOMIC_RELEASE);
    return true;
}

static bool filaPacotesPop(FilaPacotes* f, EntradaPacote* e) {
    int cabeca = __atomic_load_n(&f->cabeca, __ATOMIC_RELAXED);
    if (cabeca == __atomic_load_n(&f->cauda, __ATOMIC_ACQUIRE)) return false;
    *e = f->itens[cabeca];
    if (e->pkt) __atomic_sub_fetch(&f->bytes, (int64_t)e->pkt->size, __ATOMIC_RELAXED);
    __atomic_store_n(&f->cabeca, (cabeca + 1) % f->capacidade, __ATOMIC_RELEASE);
    return true;
}

static int filaPacotesTamanho(FilaPacotes* f) {
    int tamanho = __atomic_load_n(&f->cauda, __ATOMIC_ACQUIRE) - __atomic_load_n(&f->cabeca, __ATOMIC_ACQUIRE);
    return tamanho < 0 ? tamanho + f->capacidade : tamanho;
}

static bool filaPacotesCheia(FilaPacotes* f) { return filaPacotesTamanho(f) >= f->capacidade - 2; }

static void filaPacotesEsvaziar(FilaPacotes* f) {
    if (!f->itens) return;
    EntradaPacote e;
    while (filaPacotesPop(f, &e)) { if (e.pkt) av_packet_free(&e.pkt); }
}

// ---- Fila de quadros decodificados (ainda em YUV: a conversão só acontece se forem exibidos) ----
struct EntradaFrame { AVFrame* frame; double pts; int serial; uint32_t numero; };
static EntradaFrame filaFrames[FILA_FRAMES_CAP];
static int filaFramesCabeca = 0, filaFramesCauda = 0;
static uint32_t proximoNumeroFrame = 1;

static int filaFramesTamanho() {
    int tamanho = __atomic_load_n(&filaFramesCauda, __ATOMIC_ACQUIRE) - __atomic_load_n(&filaFramesCabeca, __ATOMIC_ACQUIRE);
    return tamanho < 0 ? tamanho + FILA_FRAMES_CAP : tamanho;
}

// ---- Anel de áudio ----
static int16_t video_audio_ring[VIDEO_RING_BUFFER_SIZE];
static volatile int video_ring_write_pos = 0;
static volatile int video_ring_read_pos = 0;
static volatile int64_t audioEscritas = 0;           // amostras por canal gravadas no anel
static volatile int64_t audioTocadas = 0;            // amostras por canal entregues à saída de som
static volatile double audioAncora = 0.0;            // tempo do áudio = audioAncora + audioTocadas / taxa
static volatile bool audioAncoraValida = false;
static volatile bool audioLiberado = false;          // só toca depois do primeiro quadro aparecer
static volatile bool audioFlushPedido = false;

// ---- Relógio ----
static volatile double relogioVideo = 0.0;
static volatile int serialRelogio = 0;               // relógio em uso quando == serialAtual
static uint64_t relogioUltimoUs = 0;
static int64_t relogioTocadasAnterior = -1;
static uint64_t relogioTocadasUs = 0;
static double multiplicadorAnterior = 1.0;
static bool relogioAlinharAudio = false;             // primeiro ajuste depois de abrir ou buscar

// ---- Decodificação ----
static int videoSerial = 1;
static double videoDescartarAte = 0.0;
static double videoUltimoPts = 0.0;
static uint64_t videoUltimaEntregaUs = 0;
static volatile bool videoDrenado = false;
static volatile int nivelQualidade = 0;
static double atrasoSuave = 0.0;
static uint64_t ultimaMudancaNivelUs = 0, ultimaReducaoNivelUs = 0;
static uint64_t esperaReducaoNivelUs = ESPERA_REDUCAO_INICIAL_US;
static volatile bool reiniciarQualidade = false;

// ---- Apresentador ----
static volatile bool apresentadorAtivo = false;
static volatile bool apresentadorSair = false;
static int apresentadorEmPasso = 0;
static AVFrame* frameAtual = NULL;
static double ptsAtual = 0.0;
static uint32_t numeroFrameAtual = 0, numeroFrameAdiantado = 0;
static uint32_t* camadaAtual = NULL;
static uint64_t versaoCamada = 0;
static uint64_t carimboFundo[2] = { 0, 0 };
static uint32_t apresentadorTick = 0;
static int ultimoDw = 0, ultimoDh = 0, ultimoDx = 0, ultimoDy = 0;
static bool ultimoPip = false, ultimoOverlay = false;

struct ConversorVideo {
    struct SwsContext* ctxEscala;   // etapa 1: redimensiona em YUV (só quando precisa)
    struct SwsContext* ctxCor;      // etapa 2: YUV 4:2:0 -> BGRA pelo caminho SIMD do swscale
    AVFrame* intermediario;
    AVFrame* imagens[2];            // uma em exibição e outra já com o próximo quadro convertido
    int imagemAtual;
    int srcW, srcH, srcFmt, srcRange, srcEspaco;
    int dstW, dstH;
    bool valido;
};
static ConversorVideo conversor;
static bool conversorSemThreads = false;

// ---- Estatísticas (cada uma é escrita por uma só thread) ----
static volatile int estatExibidos = 0, estatDecodificados = 0, estatDescartados = 0, estatUnderruns = 0;
static volatile uint64_t estatConverterUs = 0, estatComporUs = 0;
static int logExibidos = 0, logDecodificados = 0, logDescartados = 0, logUnderruns = 0;
static uint64_t logConverterUs = 0, logComporUs = 0, logUltimoUs = 0;

// ==========================================
// FUNÇÕES DE ÁUDIO (SOM DE VOLTA!)
// ==========================================
void misturarAudioVideo(int16_t* out_buffer, int amostras) {
    if (audioFlushPedido) {
        video_ring_read_pos = video_ring_write_pos;
        audioTocadas = audioEscritas;
        audioFlushPedido = false;
    }
    if (!lerCompartilhado(videoRodando) || lerCompartilhado(video_pausado) || !audioLiberado) return;
    int read_pos = video_ring_read_pos;
    int esc_pos = video_ring_write_pos;
    int samples_to_read = amostras * 2;
    int available = esc_pos - read_pos;
    if (available < 0) available += VIDEO_RING_BUFFER_SIZE;
    if (available < samples_to_read) { estatUnderruns = estatUnderruns + 1; return; }
    __atomic_thread_fence(__ATOMIC_ACQUIRE);

    int volume = lerCompartilhado(video_volume);
    for (int i = 0; i < samples_to_read; i++) {
        int val = out_buffer[i] + (video_audio_ring[read_pos] * volume) / 100;
        if (val > 32767) val = 32767;
        if (val < -32768) val = -32768;
        out_buffer[i] = val;
        read_pos++;
        if (read_pos >= VIDEO_RING_BUFFER_SIZE) read_pos = 0;
    }
    video_ring_read_pos = read_pos;
    audioTocadas = audioTocadas + amostras;
}

// ==========================================
// MENUS
// ==========================================
void preencherMenuOpcoesVideo() {
    extern const char* listaOpcoes[150];
    extern int totalOpcoes;
    extern bool showOpcoes;
    extern int mapOpcoes[150];
    extern int selOpcao;

    listaOpcoes[0] = video_pausado ? "Continuar Video" : "Pausar Video"; mapOpcoes[0] = 800;
    listaOpcoes[1] = mostrar_timeline ? "Ocultar Linha do Tempo" : "Mostrar Linha do Tempo"; mapOpcoes[1] = 801;
    listaOpcoes[2] = "Aumentar Volume (+10%)"; mapOpcoes[2] = 802;
    listaOpcoes[3] = "Diminuir Volume (-10%)"; mapOpcoes[3] = 803;
    listaOpcoes[4] = "Avançar 10 Segundos"; mapOpcoes[4] = 804;
    listaOpcoes[5] = "Retroceder 10 Segundos"; mapOpcoes[5] = 805;

    totalOpcoes = 6; showOpcoes = true; selOpcao = 0;
}

void executarAcaoMenuVideo(int id) {
    if (id == 800) video_pausado = !video_pausado;
    if (id == 801) mostrar_timeline = !mostrar_timeline;
    if (id == 802) { video_volume += 10; if(video_volume>100) video_volume=100; }
    if (id == 803) { video_volume -= 10; if(video_volume<0) video_volume=0; }
    if (id == 804) pularParaTempo(video_time_current + 10.0);
    if (id == 805) pularParaTempo(video_time_current - 10.0);
}

void desenharLinhaDoTempo(uint32_t* tela) {
    if (!mostrar_timeline || video_time_total <= 0) return;
    int start_y = 880;
    for (int y = start_y; y < 1080; y++) {
        for (int x = 0; x < 1920; x++) tela[y * 1920 + x] = 0xEE1E1E1E;
    }
    for (int x = 0; x < 1920; x++) tela[start_y * 1920 + x] = 0xFF555555;
    for (int x = 0; x < 1920; x++) tela[(start_y + 80) * 1920 + x] = 0xFF555555;
    for (int i = 0; i < 10; i++) {
        int thumb_x = i * 192;
        if (thumb_ready[i]) {
            for (int y = 0; y < 80; y++) {
                int src_y = y * 108 / 80;
                for (int x = 0; x < 192; x++) tela[(start_y + y) * 1920 + (thumb_x + x)] = thumb_cache[i][src_y * 192 + x];
            }
        }
    }
    int playhead_x = (int)((video_time_current / video_time_total) * 1920.0);
    if(playhead_x < 0) playhead_x = 0; if(playhead_x > 1918) playhead_x = 1918;
    for (int y = start_y - 20; y < 1080; y++) {
        tela[y * 1920 + playhead_x] = 0xFF0000FF; tela[y * 1920 + playhead_x + 1] = 0xFF0000FF;
    }
    char t_buf[64]; sprintf(t_buf, "Tempo: %.2fs / %.2fs", video_time_current, video_time_total);
    desenharTexto(tela, t_buf, 20, 20, start_y - 25, 0xFFFFFFFF);
}

// Dummies para Settings e Markers
void salvarConfiguracaoVideo() {}
void carregarApenasCaminhoUltimoVideo() {}
void restaurarUltimoVideo() {}
void carregarMarkers() {}
void salvarTodosMarkers() {}
void salvarMarker(double inicio, double fim, bool global) {}
void removerMarker(int index) {}

// ==========================================
// DEMUX: lê o arquivo e separa os pacotes
// ==========================================
// Quanto ainda dá para alocar, só na abertura (blocos de 8 MB, até 128 MB): alocar tudo no meio
// do vídeo podia, ele mesmo, faltar memória para as outras threads.
static __attribute__((unused)) int memoriaLivreMB() {
    static void* blocos[16];
    int n = 0;
    while (n < 16 && (blocos[n] = malloc(8u * 1024 * 1024)) != NULL) n++;
    for (int i = 0; i < n; i++) free(blocos[i]);
    return n * 8;
}
// Memória flexível livre segundo o sistema (só consulta). O protótipo do OpenOrbis não tem o ponteiro.
static int memoriaFlexivelMB() {
    size_t livre = 0;
    ((int32_t (*)(size_t*))(void*)sceKernelAvailableFlexibleMemorySize)(&livre);
    return (int)(livre / (1024 * 1024));
}
static uint64_t logInicioVideoUs = 0;
static void registrarEstatisticas() {
    uint64_t agora = sceKernelGetProcessTime();
    if (logUltimoUs == 0) { logUltimoUs = agora; logInicioVideoUs = agora; logVideoInfo("MEMORIA no inicio: flexivel %d MB", memoriaFlexivelMB());   /* sem sonda: alocar para medir derrubava o decodificador */ return; }
    uint64_t passou = agora - logUltimoUs;
    // Nos primeiros 15 s, uma linha por segundo (as quedas do Telegram vinham antes dos 5 s).
    uint64_t intervalo = agora - logInicioVideoUs < 15000000 ? 1000000 : 5000000;
    if (passou < intervalo) return;

    int exibidos = estatExibidos, decodificados = estatDecodificados;
    int descartados = estatDescartados, underruns = estatUnderruns;
    uint64_t converterUs = estatConverterUs, comporUs = estatComporUs;
    int exibidosPeriodo = exibidos - logExibidos;
    double segundos = (double)passou / 1000000.0;
    double fps = (double)exibidosPeriodo / segundos;
    double divisor = exibidosPeriodo > 0 ? (double)exibidosPeriodo * 1000.0 : 1000.0;
    double vTime = lerCompartilhado(video_time_current), aTime = lerCompartilhado(audio_time_current);
    double diferenca = temAudio ? vTime - aTime : 0.0;

    logVideoInfo("PLAYBACK: FPS:%.1f | Dec:%.1f | Drop:%d | V_Time:%.2fs | A_Time:%.2fs | Diff:%.3fs | Filas V:%d A:%d Q:%d | Nivel:%d | Conv:%.1fms | Compor:%.1fms | Underrun:%d | Mult:%.2fx | Flex:%dMB",
        fps, (double)(decodificados - logDecodificados) / segundos, descartados - logDescartados, vTime, aTime, diferenca,
        filaPacotesTamanho(&filaVideo), filaPacotesTamanho(&filaAudio), filaFramesTamanho(), nivelQualidade,
        (double)(converterUs - logConverterUs) / divisor, (double)(comporUs - logComporUs) / divisor,
        underruns - logUnderruns, lerCompartilhado(video_fps_multiplier), memoriaFlexivelMB());

    if (!lerCompartilhado(video_pausado)) fps_video = fps;
    logExibidos = exibidos; logDecodificados = decodificados; logDescartados = descartados; logUnderruns = underruns;
    logConverterUs = converterUs; logComporUs = comporUs; logUltimoUs = agora;
}

static bool empurrarFila(FilaPacotes* f, const EntradaPacote& e) {
    while (!filaPacotesPush(f, e)) {
        if (pararThreads) return false;
        sceKernelUsleep(1000);
    }
    return true;
}

static void executarSeek(double alvo) {
    int serial = __atomic_add_fetch(&serialAtual, 1, __ATOMIC_SEQ_CST);
    audioLiberado = false;

    int64_t destino = (int64_t)((alvo + tempoBaseArquivo) * AV_TIME_BASE);
    if (destino < 0) destino = 0;
    int resultado = av_seek_frame(pFormatCtx, -1, destino, AVSEEK_FLAG_BACKWARD);
    if (resultado < 0) logVideoInfo("SEEK FALHOU: alvo %.2fs erro %d", alvo, resultado);

    videoDrenado = false;
    EntradaPacote marcador = { NULL, serial, ENTRADA_FLUSH, alvo };
    empurrarFila(&filaVideo, marcador);
    if (temAudio) empurrarFila(&filaAudio, marcador);
}

// Fim do arquivo: deixa tudo acabar de tocar e recomeça do início (o player sempre repetiu).
static void tratarFimDoArquivo() {
    EntradaPacote fim = { NULL, serialAtual, ENTRADA_FIM, 0.0 };
    videoDrenado = false;
    if (!empurrarFila(&filaVideo, fim)) return;

    // A leitura anda muito à frente da imagem: aqui ainda podem faltar dezenas de segundos de
    // vídeo. Só desiste de esperar se a reprodução parar de avançar.
    uint64_t ultimoAvanco = sceKernelGetProcessTime();
    double ultimoTempo = -1.0;
    while (!pararThreads && !seekPedido) {
        registrarEstatisticas();
        uint64_t agora = sceKernelGetProcessTime();
        double tempo = lerCompartilhado(video_time_current);
        if (tempo != ultimoTempo || lerCompartilhado(video_pausado)) { ultimoTempo = tempo; ultimoAvanco = agora; }

        int anel = video_ring_write_pos - video_ring_read_pos;
        if (anel < 0) anel += VIDEO_RING_BUFFER_SIZE;
        bool videoAcabou = videoDrenado && filaFramesTamanho() == 0;
        bool audioAcabou = !temAudio || (filaPacotesTamanho(&filaAudio) == 0 && anel < 2048);
        if (videoAcabou && audioAcabou) break;
        if (agora - ultimoAvanco > 6000000) break;
        sceKernelUsleep(5000);
    }
    if (pararThreads || seekPedido) return;

    if (!video_repetir) {
        // Quem fecha é a thread principal: esta é uma das threads que o fechamento aguarda.
        logVideoInfo("--- FIM DO ARQUIVO ---");
        video_terminou = true;
        while (!pararThreads && !seekPedido) sceKernelUsleep(20000);
        video_terminou = false;
        return;
    }
    logVideoInfo("--- FIM DO ARQUIVO / REPETINDO ---");
    executarSeek(0.0);
}

void pararVideo();

// Roda na thread principal: fecha o vídeo que acabou e, no Telegram, passa para o seguinte.
void atenderFimDeVideo() {
    extern bool telegramTrocarVideo(int direcao, bool telaCheia);
    extern void telegramPrepararProximo(), pausarMusicaParaVideo();
    if (!videoRodando) return;
    if (video_telegram) telegramPrepararProximo();
    int comando = video_telegram ? comando_trocar_video : 0;
    if (!video_terminou && !comando) return;
    bool doTelegram = video_telegram;
    bool telaCheia = !video_minimizado;
    if (doTelegram) comando_trocar_video = 0;
    video_terminou = false;
    bloqueio_fechar_video = false;
    pararVideo();
    // A música segue parada entre um vídeo e outro.
    if (doTelegram && telegramTrocarVideo(comando < 0 ? -1 : 1, telaCheia)) pausarMusicaParaVideo();
}

static void* threadDemux(void*) {
#ifdef HN_ANDROID
    pthread_setname_np(pthread_self(), "hn_demux");   // aparece no top/logcat do Android
#endif
    AVPacket* pkt = av_packet_alloc();
    int errosSeguidos = 0;

    while (pkt && !pararThreads) {
        registrarEstatisticas();

        if (seekPedido) {
            double alvo = seekAlvo;
            seekPedido = false;
            executarSeek(alvo);
            continue;
        }

        bool videoCheio = filaPacotesCheia(&filaVideo) ||
            __atomic_load_n(&filaVideo.bytes, __ATOMIC_RELAXED) > (filaVideoLeve ? filaVideoLimiteRedeAtual : (size_t)FILA_VIDEO_MAX_BYTES);
        bool audioCheio = temAudio && filaPacotesCheia(&filaAudio);
        // Sem o primeiro quadro o áudio ainda não anda: esperar por ele aqui seria um impasse.
        bool audioEmEspera = serialRelogio != serialAtual;
        if (videoCheio || (audioCheio && !audioEmEspera)) { sceKernelUsleep(2000); continue; }

        int resultado = av_read_frame(pFormatCtx, pkt);
        if (resultado == AVERROR_EOF || (resultado < 0 && ++errosSeguidos > 100)) {
            if (resultado != AVERROR_EOF) logVideoInfo("ERRO DE LEITURA: %d", resultado);
            errosSeguidos = 0;
            tratarFimDoArquivo();
            continue;
        }
        if (resultado < 0) { sceKernelUsleep(5000); continue; }
        errosSeguidos = 0;

        if (legendaQuerStream(pkt->stream_index)) { legendaPacote(pFormatCtx->streams[pkt->stream_index], pkt); av_packet_unref(pkt); continue; }

        FilaPacotes* destino = NULL;
        if (pkt->stream_index == videoStream) destino = &filaVideo;
        else if (temAudio && pkt->stream_index == audioStream) destino = &filaAudio;
        if (!destino) { av_packet_unref(pkt); continue; }

        AVPacket* copia = av_packet_alloc();
        if (!copia) { av_packet_unref(pkt); continue; }
        av_packet_move_ref(copia, pkt);
        EntradaPacote entrada = { copia, serialAtual, ENTRADA_PACOTE, 0.0 };
        bool entregue = (destino == &filaAudio) ? filaPacotesPush(destino, entrada) : empurrarFila(destino, entrada);
        if (!entregue) av_packet_free(&copia);
    }

    if (pkt) av_packet_free(&pkt);
    return NULL;
}

// ==========================================
// DECODIFICAÇÃO DE VÍDEO
// ==========================================
// 0 = qualidade total. Cada nível economiza mais CPU e só entra se o vídeo estiver atrasando.
static void aplicarNivelQualidade(int nivel) {
    AVDiscard filtro = AVDISCARD_DEFAULT, quadros = AVDISCARD_DEFAULT;
    if (nivel == 1) filtro = AVDISCARD_NONREF;
    if (nivel >= 2) filtro = AVDISCARD_ALL;
    if (nivel == 3) quadros = AVDISCARD_NONREF;
    if (nivel >= 4) quadros = AVDISCARD_NONKEY;
    pCodecCtx->skip_loop_filter = filtro;
    pCodecCtx->skip_frame = quadros;
}

static void ajustarQualidade(double atraso, uint64_t agora) {
    int nivel = nivelQualidade, novo = nivel;
    uint64_t desdeMudanca = agora - ultimaMudancaNivelUs;

    if (atraso > 2.0) novo = 4;
    else if (nivel == 4) { if (atraso < 0.3) novo = 3; }
    else if (atrasoSuave > 0.08 && nivel < 3 && desdeMudanca > 1000000) {
        novo = nivel + 1;
        // Voltou a atrasar logo depois de melhorar a imagem: espera mais antes de tentar de novo.
        if (agora - ultimaReducaoNivelUs < 20000000) {
            esperaReducaoNivelUs *= 2;
            if (esperaReducaoNivelUs > ESPERA_REDUCAO_MAXIMA_US) esperaReducaoNivelUs = ESPERA_REDUCAO_MAXIMA_US;
        }
    }
    else if (atrasoSuave < -0.05 && nivel > 0 && desdeMudanca > esperaReducaoNivelUs) {
        novo = nivel - 1;
        ultimaReducaoNivelUs = agora;
    }

    if (novo != nivel) {
        nivelQualidade = novo;
        ultimaMudancaNivelUs = agora;
        aplicarNivelQualidade(novo);
    }
}

static void entregarFrame(AVFrame* frame) {
    int64_t carimbo = frame->best_effort_timestamp;
    if (carimbo == AV_NOPTS_VALUE) carimbo = frame->pts;
    double pts = (carimbo != AV_NOPTS_VALUE) ? carimbo * av_q2d(tbVideo) - tempoBaseArquivo : videoUltimoPts + duracaoFrame;
    if (pts < 0.0) pts = 0.0;
    videoUltimoPts = pts;
    estatDecodificados = estatDecodificados + 1;

    // Depois de uma busca, decodifica até o ponto pedido sem mostrar nada no caminho.
    if (videoDescartarAte > 0.0) {
        if (pts + duracaoFrame * 0.5 < videoDescartarAte) { av_frame_unref(frame); return; }
        videoDescartarAte = 0.0;
        aplicarNivelQualidade(nivelQualidade);
    }

    uint64_t agora = sceKernelGetProcessTime();
    if (serialRelogio == videoSerial && !lerCompartilhado(video_pausado)) {
        double atraso = relogioVideo - pts;
        atrasoSuave = atrasoSuave * 0.9 + atraso * 0.1;
        ajustarQualidade(atraso, agora);

        // Atrasado demais: nem ocupa a fila, mas garante alguns quadros por segundo na tela.
        if (atraso > 0.10 && agora - videoUltimaEntregaUs < 200000) {
            estatDescartados = estatDescartados + 1;
            av_frame_unref(frame);
            return;
        }
    }

    int serial = videoSerial;
    int cauda = __atomic_load_n(&filaFramesCauda, __ATOMIC_RELAXED);
    int proximo = (cauda + 1) % FILA_FRAMES_CAP;
    while (proximo == __atomic_load_n(&filaFramesCabeca, __ATOMIC_ACQUIRE)) {
        if (pararThreads || serial != serialAtual) { av_frame_unref(frame); return; }
        sceKernelUsleep(1500);
    }

    AVFrame* copia = av_frame_alloc();
    if (!copia) { av_frame_unref(frame); return; }
    av_frame_move_ref(copia, frame);
    filaFrames[cauda].frame = copia;
    filaFrames[cauda].pts = pts;
    filaFrames[cauda].serial = serial;
    filaFrames[cauda].numero = proximoNumeroFrame++;
    __atomic_store_n(&filaFramesCauda, proximo, __ATOMIC_RELEASE);
    videoUltimaEntregaUs = agora;
}

static void receberFrames(AVFrame* frame) {
    while (!pararThreads && avcodec_receive_frame(pCodecCtx, frame) == 0) entregarFrame(frame);
}

static void* threadVideo(void*) {
#ifdef HN_ANDROID
    pthread_setname_np(pthread_self(), "hn_video");   // aparece no top/logcat do Android
#endif
    AVFrame* frame = av_frame_alloc();

    while (frame && !pararThreads) {
        EntradaPacote e;
        if (!filaPacotesPop(&filaVideo, &e)) { sceKernelUsleep(1000); continue; }

        if (e.tipo == ENTRADA_FLUSH) {
            if (e.serial == serialAtual) {
                avcodec_flush_buffers(pCodecCtx);
                videoSerial = e.serial;
                videoDescartarAte = e.alvo;
                videoUltimoPts = e.alvo;
                atrasoSuave = 0.0;
                if (reiniciarQualidade) {
                    // A velocidade voltou a 1x: o atraso de antes não diz nada sobre o arquivo.
                    reiniciarQualidade = false;
                    nivelQualidade = 0;
                    esperaReducaoNivelUs = ESPERA_REDUCAO_INICIAL_US;
                }
                aplicarNivelQualidade(nivelQualidade);
                if (e.alvo > 0.0) pCodecCtx->skip_frame = AVDISCARD_NONREF;
            }
            continue;
        }

        if (e.tipo == ENTRADA_FIM) {
            if (e.serial == serialAtual) {
                avcodec_send_packet(pCodecCtx, NULL);
                receberFrames(frame);
                avcodec_flush_buffers(pCodecCtx);
            }
            videoDrenado = true;
            continue;
        }

#ifdef HN_ANDROID
        // MediaCodec: com a entrada cheia o envio devolve EAGAIN; o pacote não pode ser perdido (o H.264
        // quebraria até o próximo quadro-chave). Tira os quadros prontos e tenta de novo.
        while (e.serial == serialAtual && !pararThreads) {
            int r = avcodec_send_packet(pCodecCtx, e.pkt);
            if (r == AVERROR(EAGAIN)) { receberFrames(frame); sceKernelUsleep(1000); continue; }
            if (r == 0) receberFrames(frame);
            break;
        }
#else
        if (e.serial == serialAtual && avcodec_send_packet(pCodecCtx, e.pkt) == 0) receberFrames(frame);
#endif
        av_packet_free(&e.pkt);
    }

    if (frame) av_frame_free(&frame);
    return NULL;
}

// ==========================================
// DECODIFICAÇÃO DE ÁUDIO
// ==========================================
static void limparAnelAudio() {
    audioAncoraValida = false;
    audioFlushPedido = true;
    for (int i = 0; i < 30 && audioFlushPedido && !pararThreads; i++) sceKernelUsleep(1000);
    if (audioFlushPedido) {
        video_ring_read_pos = video_ring_write_pos;
        audioTocadas = audioEscritas;
        audioFlushPedido = false;
    }
}

static void escreverAnelAudio(const int16_t* amostras, int quantidade, int serial, double ptsFinal) {
    int total = quantidade * 2;
    for (;;) {
        if (pararThreads || serial != serialAtual) return;
        int ocupado = video_ring_write_pos - video_ring_read_pos;
        if (ocupado < 0) ocupado += VIDEO_RING_BUFFER_SIZE;
        if (ocupado + total <= AUDIO_RING_ALVO) break;
        // Velocidade alterada: o som não acompanha, então o excesso é descartado.
        if (lerCompartilhado(video_fps_multiplier) != 1.0) return;
        sceKernelUsleep(3000);
    }

    int posicao = video_ring_write_pos;
    int primeiro = VIDEO_RING_BUFFER_SIZE - posicao;
    if (primeiro > total) primeiro = total;
    memcpy(video_audio_ring + posicao, amostras, primeiro * sizeof(int16_t));
    if (total > primeiro) memcpy(video_audio_ring, amostras + primeiro, (total - primeiro) * sizeof(int16_t));
    posicao = (posicao + total) % VIDEO_RING_BUFFER_SIZE;

    __atomic_thread_fence(__ATOMIC_RELEASE);
    video_ring_write_pos = posicao;
    audioEscritas = audioEscritas + quantidade;
    audioAncora = ptsFinal - (double)audioEscritas / AUDIO_TAXA;
    audioAncoraValida = true;
}

static void* threadAudio(void*) {
#ifdef HN_ANDROID
    pthread_setname_np(pthread_self(), "hn_audio");   // aparece no top/logcat do Android
#endif
    AVFrame* frame = av_frame_alloc();
    int serial = serialAtual;
    double descartarAte = 0.0, ptsProximo = 0.0;

    while (frame && !pararThreads) {
        EntradaPacote e;
        if (!filaPacotesPop(&filaAudio, &e)) { sceKernelUsleep(2000); continue; }

        if (e.tipo == ENTRADA_FLUSH) {
            if (e.serial == serialAtual) {
                avcodec_flush_buffers(aCodecCtx);
                swr_init(swr_ctx);
                serial = e.serial;
                descartarAte = e.alvo;
                ptsProximo = e.alvo;
                limparAnelAudio();
            }
            continue;
        }

        if (e.serial != serialAtual || avcodec_send_packet(aCodecCtx, e.pkt) != 0) { av_packet_free(&e.pkt); continue; }
        av_packet_free(&e.pkt);

        while (!pararThreads && avcodec_receive_frame(aCodecCtx, frame) == 0) {
            int64_t carimbo = frame->best_effort_timestamp;
            double pts = (carimbo != AV_NOPTS_VALUE) ? carimbo * av_q2d(tbAudio) - tempoBaseArquivo : ptsProximo;
            double duracao = (double)frame->nb_samples / (frame->sample_rate > 0 ? frame->sample_rate : AUDIO_TAXA);
            ptsProximo = pts + duracao;

            bool manter = true;
            if (descartarAte > 0.0) {
                if (pts + duracao < descartarAte) manter = false;
                else descartarAte = 0.0;
            }
            if (manter) {
                uint8_t* saida[1] = { audio_out_buffer };
                int convertidas = swr_convert(swr_ctx, saida, AUDIO_BUFFER_FRAMES, (const uint8_t**)frame->extended_data, frame->nb_samples);
                if (convertidas > 0) escreverAnelAudio((const int16_t*)audio_out_buffer, convertidas, serial, ptsProximo);
            }
            av_frame_unref(frame);
        }
    }

    if (frame) av_frame_free(&frame);
    return NULL;
}

// ==========================================
// CONVERSÃO DE COR E ESCALA
// ==========================================
#ifdef HN_ANDROID
// Android: quadros YUV 4:2:0 (software ou MediaCodec) vão direto para uma textura da GPU, que converte a
// cor e escala; na tela fica um buraco transparente e a interface (barra, legendas, PiP) por cima. A CPU
// do aparelho (TV armv7) não dá conta de converter 1920x1080 em BGRA a cada quadro. Os demais formatos
// (10 bits, 4:2:2...) seguem o caminho do PS4.
extern "C" void hnPlatVideoCamada(const uint32_t* tela, int formato, int largura, int altura, const uint8_t* const planos[3],
    const int passos[3], int modoCor, int dx, int dy, int dw, int dh);
extern "C" void hnPlatVideoCamadaDesligar(void);
extern "C" void hnPlatVideoSuperficieUsar(const uint32_t* tela, int dx, int dy, int dw, int dh);
static inline bool quadroVaiParaGpu(const AVFrame* f) {
    return f && (f->format == AV_PIX_FMT_YUV420P || f->format == AV_PIX_FMT_YUVJ420P || f->format == AV_PIX_FMT_NV12 ||
        f->format == AV_PIX_FMT_MEDIACODEC) && f->width > 0 && f->height > 0;
}
static bool ultimoFlipGpu = false;   // o último flip já tem o buraco do vídeo no lugar certo
static int espacoDeCor(const AVFrame* frame);
// tela NULL: só troca o quadro da camada (a interface na tela não mudou e nem precisa de flip).
static void enviarQuadroGpu(const uint32_t* tela, int dw, int dh, int dx, int dy);
#endif
static struct SwsContext* criarContextoSws(int srcW, int srcH, int srcFmt, int dstW, int dstH, int dstFmt, int threads) {
    struct SwsContext* contexto = sws_alloc_context();
    if (!contexto) return NULL;
    av_opt_set_int(contexto, "srcw", srcW, 0);
    av_opt_set_int(contexto, "srch", srcH, 0);
    av_opt_set_int(contexto, "src_format", srcFmt, 0);
    av_opt_set_int(contexto, "dstw", dstW, 0);
    av_opt_set_int(contexto, "dsth", dstH, 0);
    av_opt_set_int(contexto, "dst_format", dstFmt, 0);
    av_opt_set_int(contexto, "sws_flags", SWS_BILINEAR, 0);
    av_opt_set_int(contexto, "threads", conversorSemThreads ? 1 : threads, 0);
    if (sws_init_context(contexto, NULL, NULL) < 0) { sws_freeContext(contexto); return NULL; }
    return contexto;
}

// Em YUV 4:2:0 -> RGB, uma fatia que começa em linha ímpar pegaria o croma da linha errada.
static int threadsComFatiaPar(int altura, int maximo) {
    for (int n = maximo; n > 1; n--) {
        if ((((altura + n - 1) / n) & 1) == 0) return n;
    }
    return 1;
}

static void liberarConversor() {
    if (conversor.ctxEscala) sws_freeContext(conversor.ctxEscala);
    if (conversor.ctxCor) sws_freeContext(conversor.ctxCor);
    if (conversor.intermediario) av_frame_free(&conversor.intermediario);
    if (conversor.imagens[0]) av_frame_free(&conversor.imagens[0]);
    if (conversor.imagens[1]) av_frame_free(&conversor.imagens[1]);
    memset(&conversor, 0, sizeof(conversor));
    numeroFrameAdiantado = 0;
}

static AVFrame* alocarImagem(int largura, int altura, AVPixelFormat formato) {
    AVFrame* imagem = av_frame_alloc();
    if (!imagem) return NULL;
    imagem->width = largura;
    imagem->height = altura;
    imagem->format = formato;
    if (av_frame_get_buffer(imagem, 64) < 0) { av_frame_free(&imagem); return NULL; }
    return imagem;
}

static bool formatoFaixaCompleta(int formato) {
    return formato == AV_PIX_FMT_YUVJ420P || formato == AV_PIX_FMT_YUVJ422P || formato == AV_PIX_FMT_YUVJ444P ||
        formato == AV_PIX_FMT_YUVJ440P || formato == AV_PIX_FMT_YUVJ411P;
}

static int espacoDeCor(const AVFrame* frame) {
    if (frame->colorspace == AVCOL_SPC_BT709) return SWS_CS_ITU709;
    if (frame->colorspace == AVCOL_SPC_BT2020_NCL || frame->colorspace == AVCOL_SPC_BT2020_CL) return SWS_CS_BT2020;
    if (frame->colorspace == AVCOL_SPC_SMPTE170M || frame->colorspace == AVCOL_SPC_BT470BG) return SWS_CS_ITU601;
    return frame->height >= 600 ? SWS_CS_ITU709 : SWS_CS_ITU601;
}

#ifdef HN_ANDROID
static void enviarQuadroGpu(const uint32_t* tela, int dw, int dh, int dx, int dy) {
    const AVFrame* f = frameAtual;
    if (f->format == AV_PIX_FMT_MEDIACODEC) {
        // MediaCodec com superfície: exibir é devolver o buffer com render=1 (vai direto ao plano de vídeo).
        // Pode ser chamado de novo para o mesmo quadro: a segunda devolução não faz nada.
        if (f->data[3]) av_mediacodec_release_buffer((AVMediaCodecBuffer*)f->data[3], 1);
        hnPlatVideoSuperficieUsar(tela, dx, dy, dw, dh);
        return;
    }
    int espaco = espacoDeCor(f);
    int modoCor = (f->format == AV_PIX_FMT_YUVJ420P || f->color_range == AVCOL_RANGE_JPEG) ? 2 : espaco == SWS_CS_ITU709 ? 1 : 0;
    const uint8_t* planos[3] = { f->data[0], f->data[1], f->data[2] };
    int passos[3] = { f->linesize[0], f->linesize[1], f->linesize[2] };
    hnPlatVideoCamada(tela, f->format == AV_PIX_FMT_NV12 ? 1 : 0, f->width, f->height, planos, passos, modoCor, dx, dy, dw, dh);
}
#endif

static bool conversorServePara(const AVFrame* src, int dw, int dh) {
    const ConversorVideo* c = &conversor;
    return c->valido && c->srcW == src->width && c->srcH == src->height && c->srcFmt == src->format &&
        c->srcRange == src->color_range && c->srcEspaco == espacoDeCor(src) && c->dstW == dw && c->dstH == dh;
}

static bool prepararConversor(const AVFrame* src, int dw, int dh) {
    ConversorVideo* c = &conversor;
    if (conversorServePara(src, dw, dh)) return true;

    int espaco = espacoDeCor(src);
    liberarConversor();

    bool yuv420 = src->format == AV_PIX_FMT_YUV420P || src->format == AV_PIX_FMT_YUVJ420P;
    bool escalar = src->width != dw || src->height != dh || !yuv420;
    bool faixaCompleta = src->color_range == AVCOL_RANGE_JPEG;
    int formatoCor = src->format;

    if (escalar) {
        c->ctxEscala = criarContextoSws(src->width, src->height, src->format, dw, dh, AV_PIX_FMT_YUV420P, THREADS_CONVERSAO);
        c->intermediario = alocarImagem(dw, dh, AV_PIX_FMT_YUV420P);
        if (!c->ctxEscala || !c->intermediario) { liberarConversor(); return false; }
        formatoCor = AV_PIX_FMT_YUV420P;
        if (formatoFaixaCompleta(src->format)) faixaCompleta = false;   // o swscale já converteu a faixa
    }
    else if (formatoFaixaCompleta(src->format)) faixaCompleta = true;

    c->ctxCor = criarContextoSws(dw, dh, formatoCor, dw, dh, AV_PIX_FMT_BGRA, threadsComFatiaPar(dh, THREADS_CONVERSAO));
    c->imagens[0] = alocarImagem(dw, dh, AV_PIX_FMT_BGRA);
    c->imagens[1] = alocarImagem(dw, dh, AV_PIX_FMT_BGRA);
    if (!c->ctxCor || !c->imagens[0] || !c->imagens[1]) { liberarConversor(); return false; }

    const int* coeficientes = sws_getCoefficients(espaco);
    sws_setColorspaceDetails(c->ctxCor, coeficientes, faixaCompleta ? 1 : 0, coeficientes, 1, 0, 1 << 16, 1 << 16);

    c->srcW = src->width; c->srcH = src->height; c->srcFmt = src->format;
    c->srcRange = src->color_range; c->srcEspaco = espaco;
    c->dstW = dw; c->dstH = dh;
    c->valido = true;
    logVideoInfo("CONVERSOR: %dx%d fmt:%d -> %dx%d | escala:%d | threads:%d | matriz:%d | faixa:%d",
        src->width, src->height, src->format, dw, dh, escalar ? 1 : 0, conversorSemThreads ? 1 : THREADS_CONVERSAO, espaco, faixaCompleta ? 1 : 0);
    return true;
}

static bool converterFrame(AVFrame* src, AVFrame* destino) {
    uint64_t inicio = sceKernelGetProcessTime();
    AVFrame* entrada = src;
    int resultado = 0;
    if (conversor.ctxEscala) {
        resultado = sws_scale_frame(conversor.ctxEscala, conversor.intermediario, src);
        entrada = conversor.intermediario;
    }
    if (resultado >= 0) resultado = sws_scale_frame(conversor.ctxCor, destino, entrada);
    estatConverterUs = estatConverterUs + (sceKernelGetProcessTime() - inicio);
    if (resultado >= 0) return true;

    logVideoInfo("CONVERSOR FALHOU: erro %d, repetindo sem threads", resultado);
    conversorSemThreads = true;
    liberarConversor();
    return false;
}

// Deixa a imagem de frameAtual pronta: normalmente ela já foi convertida antes da hora.
static bool imagemDoFrameAtual(int dw, int dh, bool frameNovo) {
#ifdef HN_ANDROID
    if (quadroVaiParaGpu(frameAtual)) return true;
#endif
    if (numeroFrameAtual != 0 && numeroFrameAtual == numeroFrameAdiantado && conversorServePara(frameAtual, dw, dh)) {
        conversor.imagemAtual ^= 1;
        numeroFrameAdiantado = 0;
        return true;
    }
    if (!frameNovo && conversorServePara(frameAtual, dw, dh)) return true;
    if (!prepararConversor(frameAtual, dw, dh)) return false;
    return converterFrame(frameAtual, conversor.imagens[conversor.imagemAtual]);
}

// Roda logo depois do flip: enquanto o vsync não chega, o próximo quadro da fila já é convertido.
// Assim, na hora de exibir só resta copiar a imagem para a tela, e o vsync não é perdido.
static void adiantarConversao() {
    if (!frameAtual || !conversor.valido) return;
#ifdef HN_ANDROID
    if (quadroVaiParaGpu(frameAtual)) return;
#endif

    int cabeca = __atomic_load_n(&filaFramesCabeca, __ATOMIC_RELAXED);
    if (cabeca == __atomic_load_n(&filaFramesCauda, __ATOMIC_ACQUIRE)) return;
    EntradaFrame* e = &filaFrames[cabeca];
    if (e->serial != serialAtual || e->numero == numeroFrameAdiantado) return;
    if (!conversorServePara(e->frame, conversor.dstW, conversor.dstH)) return;

    if (converterFrame(e->frame, conversor.imagens[conversor.imagemAtual ^ 1])) numeroFrameAdiantado = e->numero;
}

// ==========================================
// APRESENTADOR: mostra cada quadro na hora certa, sincronizado com o vsync
// ==========================================
static uint32_t* faixaControles = NULL;


// Os buffers de saída são write-combining: a escrita em bloco que não passa pelo cache é a rápida.
static inline void copiarPixels(uint32_t* destino, const uint32_t* origem, int pixels) {
    while (pixels > 0 && ((uintptr_t)destino & 15)) { *destino++ = *origem++; pixels--; }
#if !defined(__x86_64__)
    memcpy(destino, origem, (size_t)pixels * 4); return;   // ARM (Android): memória comum
#endif
#if defined(__x86_64__)
    for (; pixels >= 8; pixels -= 8, destino += 8, origem += 8) {
        __m128i a = _mm_loadu_si128((const __m128i*)origem);
        __m128i b = _mm_loadu_si128((const __m128i*)(origem + 4));
        _mm_stream_si128((__m128i*)destino, a);
        _mm_stream_si128((__m128i*)(destino + 4), b);
    }
#endif
    while (pixels-- > 0) *destino++ = *origem++;
}

static inline void preencherPreto(uint32_t* destino, int pixels) {
#if defined(__x86_64__)
    const __m128i preto = _mm_set1_epi32((int)0xFF000000);
    for (; pixels >= 4; pixels -= 4, destino += 4) _mm_stream_si128((__m128i*)destino, preto);
#endif
    while (pixels-- > 0) *destino++ = 0xFF000000;
}

static void desenharImagemVideo(uint32_t* tela, int dw, int dh, int dx, int dy) {
    int x0 = dx < 0 ? -dx : 0, y0 = dy < 0 ? -dy : 0;
    int x1 = dx + dw > 1920 ? 1920 - dx : dw;
    int y1 = dy + dh > 1080 ? 1080 - dy : dh;
    if (x1 <= x0) return;
#ifdef HN_ANDROID
    if (quadroVaiParaGpu(frameAtual)) {
        for (int y = y0; y < y1; y++) memset(tela + (dy + y) * 1920 + dx + x0, 0, (size_t)(x1 - x0) * 4);
        enviarQuadroGpu(tela, dw, dh, dx, dy);
        return;
    }
#endif

    const AVFrame* imagem = conversor.imagens[conversor.imagemAtual];
    const uint8_t* origem = imagem->data[0];
    int passo = imagem->linesize[0];
    for (int y = y0; y < y1; y++) {
        copiarPixels(tela + (dy + y) * 1920 + dx + x0, (const uint32_t*)(origem + (size_t)y * passo) + x0, x1 - x0);
    }
}

// A barra do player fica sobre o vídeo escurecido. Tudo é montado em RAM e copiado de uma vez:
// ler da tela (write-combining) seria muito lento.
static void desenharFaixaControles(uint32_t* tela, bool temImagem, int dw, int dh, int dx, int dy) {
    const int altura = 1080 - PLAYER_FAIXA_Y;
    if (!faixaControles) faixaControles = (uint32_t*)malloc((size_t)1920 * altura * 4);
    if (!faixaControles) return;

    const AVFrame* imagem = temImagem ? conversor.imagens[conversor.imagemAtual] : NULL;
#ifdef HN_ANDROID
    if (quadroVaiParaGpu(frameAtual)) imagem = NULL;   // não há imagem BGRA: o vídeo está na textura
#endif
    for (int y = 0; y < altura; y++) {
        uint32_t* linha = faixaControles + y * 1920;
        memset(linha, 0, 1920 * 4);
        int origemY = PLAYER_FAIXA_Y + y - dy;
        if (imagem && origemY >= 0 && origemY < dh) {
            int x0 = dx < 0 ? 0 : dx, x1 = dx + dw > 1920 ? 1920 : dx + dw;
            if (x1 > x0) memcpy(linha + x0, (const uint32_t*)(imagem->data[0] + (size_t)origemY * imagem->linesize[0]) + (x0 - dx), (size_t)(x1 - x0) * 4);
        }
        // Começa sem escurecer para a faixa não ter borda visível sobre o vídeo.
        uint32_t brilho = y < 70 ? 256 - (uint32_t)(y * 110 / 70) : 146 - (uint32_t)((y - 70) * 106 / (altura - 70));
#ifdef HN_ANDROID
        if (temImagem && quadroVaiParaGpu(frameAtual)) {   // vídeo na GPU: preto translúcido por cima
            uint32_t alfa = (256 - brilho) * 255 / 256;
            int x0 = dx < 0 ? 0 : dx, x1 = dx + dw > 1920 ? 1920 : dx + dw;
            bool dentro = origemY >= 0 && origemY < dh;
            for (int x = 0; x < 1920; x++) linha[x] = (dentro && x >= x0 && x < x1) ? (alfa << 24) : 0xFF000000;
            continue;
        }
#endif
        for (int x = 0; x < 1920; x++) {
            uint32_t px = linha[x];
            linha[x] = 0xFF000000 | ((((px & 0xFF00FF) * brilho) >> 8) & 0xFF00FF) | ((((px & 0x00FF00) * brilho) >> 8) & 0x00FF00);
        }
    }

    desenharControlesPlayer(faixaControles - (size_t)PLAYER_FAIXA_Y * 1920);
    for (int y = 0; y < altura; y++) copiarPixels(tela + (size_t)(PLAYER_FAIXA_Y + y) * 1920, faixaControles + y * 1920, 1920);
    int alturaLegenda = video_legenda_altura;
    if (video_legenda_visivel && video_legenda_pixels && alturaLegenda > 0) {
        for (int y = 0; y < alturaLegenda; y++) copiarPixels(tela + (size_t)(PLAYER_FAIXA_Y - alturaLegenda + y) * 1920, video_legenda_pixels + (size_t)y * 1920, 1920);
    }
}

static void calcularGeometria(int srcW, int srcH, bool pip, int* dw, int* dh, int* dx, int* dy) {
    int caixaW = pip ? lerCompartilhado(pip_w) : 1920;
    int caixaH = pip ? lerCompartilhado(pip_h) : 1080;
    int caixaX = pip ? lerCompartilhado(pip_x) : 0;
    int caixaY = pip ? lerCompartilhado(pip_y) : 0;
    if (caixaW < 16) caixaW = 16;
    if (caixaH < 16) caixaH = 16;
    if (srcW < 1) srcW = 1;
    if (srcH < 1) srcH = 1;

    int w, h;
    if ((int64_t)srcW * caixaH >= (int64_t)srcH * caixaW) {
        w = caixaW;
        h = (int)(((int64_t)srcH * caixaW + srcW / 2) / srcW);
    }
    else {
        h = caixaH;
        w = (int)(((int64_t)srcW * caixaH + srcH / 2) / srcH);
    }
    w &= ~1; h &= ~1;
    if (w < 2) w = 2;
    if (h < 2) h = 2;
    *dw = w; *dh = h;
    *dx = caixaX + (caixaW - w) / 2;
    *dy = caixaY + (caixaH - h) / 2;
}

static void pedirSeek(double alvo) {
    seekAlvo = alvo;
    seekPedido = true;
}

static void atualizarRelogio(uint64_t agora) {
    double passou = (double)(agora - relogioUltimoUs) / 1000000.0;
    relogioUltimoUs = agora;

    double multiplicador = lerCompartilhado(video_fps_multiplier);
    if (multiplicador != multiplicadorAnterior) {
        // Fora de 1x o som fica para trás: ao voltar, realinha tudo na posição do vídeo.
        if (multiplicador == 1.0) {
            reiniciarQualidade = true;
            pedirSeek(lerCompartilhado(video_time_current));
        }
        multiplicadorAnterior = multiplicador;
    }

    if (serialRelogio != serialAtual || lerCompartilhado(video_pausado)) return;
    if (passou > 0.25) passou = 0.25;
    double relogio = relogioVideo + passou * multiplicador;

    if (temAudio && multiplicador == 1.0 && audioAncoraValida) {
        int64_t tocadas = audioTocadas;
        if (tocadas != relogioTocadasAnterior) { relogioTocadasAnterior = tocadas; relogioTocadasUs = agora; }
        // Só confia no som enquanto ele está andando. Se parar, o relógio interno segue sozinho.
        if (agora - relogioTocadasUs < 200000) {
            double tempoAudio = audioAncora + (double)tocadas / AUDIO_TAXA;
            double diferenca = tempoAudio - relogio;
            if (relogioAlinharAudio || diferenca > 0.35 || diferenca < -0.35) relogio = tempoAudio;
            else relogio += diferenca * 0.03;
            relogioAlinharAudio = false;
            audio_time_current = tempoAudio;
        }
    }
    relogioVideo = relogio;
}

static bool selecionarFrame(uint64_t agora) {
    bool novo = false;

    for (;;) {
        int cabeca = __atomic_load_n(&filaFramesCabeca, __ATOMIC_RELAXED);
        if (cabeca == __atomic_load_n(&filaFramesCauda, __ATOMIC_ACQUIRE)) break;

        EntradaFrame* e = &filaFrames[cabeca];
        int proximo = (cabeca + 1) % FILA_FRAMES_CAP;
        if (e->serial != serialAtual) {
            av_frame_free(&e->frame);
            __atomic_store_n(&filaFramesCabeca, proximo, __ATOMIC_RELEASE);
            continue;
        }

        if (serialRelogio != e->serial) {
            // Primeiro quadro depois de abrir ou buscar: o relógio e o som começam daqui.
            relogioVideo = e->pts;
            relogioUltimoUs = agora;
            relogioTocadasAnterior = -1;
            relogioAlinharAudio = temAudio;
            serialRelogio = e->serial;
            audioLiberado = temAudio;
        }
        else {
            double relogio = relogioVideo;
            if (e->pts > relogio + 10.0) relogioVideo = e->pts;   // salto de tempo no próprio arquivo
            else if (e->pts > relogio + 0.012) break;             // ainda não é a hora dele
        }

        if (frameAtual) av_frame_free(&frameAtual);
        frameAtual = e->frame;
        ptsAtual = e->pts;
        numeroFrameAtual = e->numero;
        __atomic_store_n(&filaFramesCabeca, proximo, __ATOMIC_RELEASE);
        novo = true;
    }

    if (novo) video_time_current = ptsAtual;
    return novo;
}

static void passoApresentador() {
    // O fim do flip anterior marca o vsync: é o que dá o ritmo certo da imagem.
    for (int i = 0; i < 40 && graficosFlipPendente(); i++) {
        if (!apresentadorAtivo || apresentadorSair) return;
        sceKernelUsleep(1000);
    }

    uint64_t agora = sceKernelGetProcessTime();
    atualizarRelogio(agora);
    bool frameNovo = selecionarFrame(agora);

    bool pip = lerCompartilhado(video_minimizado);
    bool camadaNova = false;
    if (pip) {
        camadaAtual = graficosPegarCamada(&camadaNova);
        if (camadaNova) versaoCamada++;
    }

    // Enquanto não houver o que mostrar, a tela anterior continua lá (sem piscar em preto).
    if (pip ? !camadaAtual : !frameAtual) {
#ifdef HN_ANDROID
        if (true) sceKernelUsleep(2000);   // Android: a thread do SDL já apresenta a cada vsync
#else
        if (!graficosRepetirFlip()) sceKernelUsleep(2000);
#endif
        else sceKernelUsleep(1000);
        return;
    }

    int dw = 0, dh = 0, dx = 0, dy = 0;
    if (frameAtual) calcularGeometria(frameAtual->width, frameAtual->height, pip, &dw, &dh, &dx, &dy);

    bool controles = !pip && playerControlesVisiveis();
    bool overlay = controles || lerCompartilhado(mostrar_timeline) || lerCompartilhado(menu_video_aberto) ||
        lerCompartilhado(exibir_botao_pular) || (pip && lerCompartilhado(pip_selecionado));
    bool geometriaMudou = dw != ultimoDw || dh != ultimoDh || dx != ultimoDx || dy != ultimoDy;
    apresentadorTick++;
    double tempoLegenda = video_time_current;
    unsigned legenda = pip ? 0 : legendaIdEm(tempoLegenda);
    bool legendaMudou = legenda != ultimaLegenda;

    bool redesenhar = frameNovo || camadaNova || geometriaMudou || pip != ultimoPip || legendaMudou ||
        overlay != ultimoOverlay || (overlay && (apresentadorTick & 1) == 0);
    if (!redesenhar) {
#ifdef HN_ANDROID
        bool repetiu = false;   // Android: sem repetir o flip (cada flip compara 8 MB)
#else
        bool repetiu = graficosRepetirFlip();
#endif
        adiantarConversao();
        sceKernelUsleep(repetiu ? 1000 : 2000);
        return;
    }

#ifdef HN_ANDROID
    // Só o quadro de vídeo mudou e a interface é a mesma do último flip: manda só o YUV para a GPU.
    if (ultimoFlipGpu && frameNovo && quadroVaiParaGpu(frameAtual) && !camadaNova && !geometriaMudou && pip == ultimoPip &&
        !legendaMudou && overlay == ultimoOverlay && !overlay) {
        enviarQuadroGpu(NULL, dw, dh, dx, dy);
        estatExibidos = estatExibidos + 1;
        return;
    }
#endif
    bool temImagem = frameAtual && imagemDoFrameAtual(dw, dh, frameNovo);

    uint64_t inicioComposicao = sceKernelGetProcessTime();
    int indice = graficosIndiceBack();
    uint32_t* tela = graficosBufferBack();

    // Cada um dos dois buffers lembra qual fundo já tem, para não recopiar a tela inteira à toa.
    uint64_t retangulo = (uint64_t)(uint16_t)dw | ((uint64_t)(uint16_t)dh << 16) |
        ((uint64_t)(uint16_t)dx << 32) | ((uint64_t)(uint16_t)dy << 48);
    // A fala entra no carimbo: quando muda, o fundo é refeito e o texto antigo não fica nas tarjas.
    uint64_t carimbo = (pip ? (versaoCamada + 1) * 0x9E3779B97F4A7C15ULL : 0x51ED270B9A1F3C55ULL) ^ retangulo ^ ((uint64_t)legenda * 0x2545F4914F6CDD1DULL);
    bool cobreTudo = !pip && temImagem && dx <= 0 && dy <= 0 && dx + dw >= 1920 && dy + dh >= 1080;
    if (!cobreTudo && (overlay || carimboFundo[indice] != carimbo)) {
        if (pip) copiarPixels(tela, camadaAtual, 1920 * 1080);
        else preencherPreto(tela, 1920 * 1080);
    }
    carimboFundo[indice] = (overlay || cobreTudo) ? 0 : carimbo;

    if (temImagem) desenharImagemVideo(tela, dw, dh, dx, dy);
    if (legenda) legendaDesenhar(tela, tempoLegenda, controles);
    ultimaLegenda = legenda;

    if (controles) desenharFaixaControles(tela, temImagem, dw, dh, dx, dy);
    else if (overlay) {
        desenharLinhaDoTempo(tela);
        desenharMenuPlayerVideo(tela);
    }

#if defined(__x86_64__)
    _mm_sfence();
#else
    __sync_synchronize();
#endif
    graficosFlip();
#ifdef HN_ANDROID
    ultimoFlipGpu = temImagem && quadroVaiParaGpu(frameAtual);
#endif
    estatComporUs = estatComporUs + (sceKernelGetProcessTime() - inicioComposicao);
    if (frameNovo) estatExibidos = estatExibidos + 1;

    ultimoDw = dw; ultimoDh = dh; ultimoDx = dx; ultimoDy = dy;
    ultimoPip = pip; ultimoOverlay = overlay;

    adiantarConversao();
}

static void* threadApresentador(void*) {
#ifdef HN_ANDROID
    pthread_setname_np(pthread_self(), "hn_apres");   // aparece no top/logcat do Android
#endif
    scePthreadSetprio(scePthreadSelf(), PRIORIDADE_APRESENTADOR);

    while (!apresentadorSair) {
        __atomic_store_n(&apresentadorEmPasso, 1, __ATOMIC_SEQ_CST);
        bool ativo = apresentadorAtivo;
        if (ativo) passoApresentador();
        __atomic_store_n(&apresentadorEmPasso, 0, __ATOMIC_SEQ_CST);
        if (!ativo) sceKernelUsleep(2000);
    }
    return NULL;
}

// Chamada pelo loop principal: diz se o vídeo aparece agora. Quando aparece, o loop principal
// passa a desenhar a interface numa camada em RAM e quem cuida da tela é o apresentador.
void definirApresentacaoVideo(bool naTela) {
    if (!thApresentadorViva || naTela == apresentadorAtivo) return;

    if (naTela) {
        graficosEntrarApresentacao();
        camadaAtual = NULL;
        carimboFundo[0] = 0; carimboFundo[1] = 0;
        ultimoDw = 0; ultimoDh = 0;
#ifdef HN_ANDROID
        ultimoFlipGpu = false;
#endif
        relogioUltimoUs = sceKernelGetProcessTime();
        apresentadorAtivo = true;
        return;
    }

    apresentadorAtivo = false;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    while (__atomic_load_n(&apresentadorEmPasso, __ATOMIC_SEQ_CST)) sceKernelUsleep(500);
#ifdef HN_ANDROID
    hnPlatVideoCamadaDesligar();
#endif
    graficosSairApresentacao();
}

// ==========================================
// CONTROLE DO MOTOR DE VÍDEO
// ==========================================
static bool criarThread(pthread_t* thread, void* (*funcao)(void*)) {
    pthread_attr_t atributos;
    pthread_attr_init(&atributos);
    pthread_attr_setstacksize(&atributos, PILHA_THREAD);
    int resultado = pthread_create(thread, &atributos, funcao, NULL);
    pthread_attr_destroy(&atributos);
    if (resultado != 0) resultado = pthread_create(thread, NULL, funcao, NULL);
    return resultado == 0;
}

static void encerrarThreads() {
    definirApresentacaoVideo(false);
    audioLiberado = false;

    apresentadorSair = true;
    if (thApresentadorViva) { pthread_join(thApresentador, NULL); thApresentadorViva = false; }

    pararThreads = true;
    if (thDemuxViva) { pthread_join(thDemux, NULL); thDemuxViva = false; }
    if (thVideoViva) { pthread_join(thVideo, NULL); thVideoViva = false; }
    if (thAudioViva) { pthread_join(thAudio, NULL); thAudioViva = false; }
}

static void liberarRecursosVideo() {
    filaPacotesEsvaziar(&filaVideo);
    filaPacotesEsvaziar(&filaAudio);
    free(filaVideo.itens); filaVideo.itens = NULL;
    free(filaAudio.itens); filaAudio.itens = NULL;

    while (filaFramesCabeca != filaFramesCauda) {
        av_frame_free(&filaFrames[filaFramesCabeca].frame);
        filaFramesCabeca = (filaFramesCabeca + 1) % FILA_FRAMES_CAP;
    }
    if (frameAtual) av_frame_free(&frameAtual);
    liberarConversor();
    free(faixaControles); faixaControles = NULL;

    if (swr_ctx) swr_free(&swr_ctx);
    if (aCodecCtx) avcodec_free_context(&aCodecCtx);
    if (audio_out_buffer) { av_free(audio_out_buffer); audio_out_buffer = NULL; }
#ifdef HN_ANDROID
    if (pCodecCtx && pCodecCtx->hwaccel_context) av_mediacodec_default_free(pCodecCtx);   // contexto e referência da superfície
#endif
    if (pCodecCtx) avcodec_free_context(&pCodecCtx);
    if (pFormatCtx) avformat_close_input(&pFormatCtx);

    temAudio = false;
}

void pararVideo() {
    if (!videoRodando || bloqueio_fechar_video) return;

    extern void telegramPararFluxo(), telegramFecharFluxo();
    extern void iptvPararFluxo(), iptvFecharFluxo();
    telegramPararFluxo();   // a leitura pode estar esperando a rede: solta antes de encerrar as threads
    iptvPararFluxo();       // idem para um canal de IPTV https/HLS em andamento
    reiniciarControlesPlayer();
    encerrarThreads();
    legendaFecharVideo();
    liberarRecursosVideo();
    telegramFecharFluxo();
    iptvFecharFluxo();
    videoFimUs = sceKernelGetProcessTime();

    videoRodando = false; video_minimizado = false;
    bloqueio_audio_nativo = false;
    retomarMusicaAposVideo();
    logVideoInfo("--- FIM VIDEO | exibidos:%d decodificados:%d descartados:%d underruns:%d ---",
        estatExibidos, estatDecodificados, estatDescartados, estatUnderruns);
}

void pausarVideoParaTela() {
    if (!videoRodando) return;
    if (!video_pausado) {
        video_pausado = true;
        video_pausado_por_tela = true;
    }
}

void retomarVideoAposTela() {
    if (!video_pausado_por_tela) return;
    if (videoRodando) video_pausado = false;
    video_pausado_por_tela = false;
}

#ifdef HN_ANDROID
extern "C" void* hnPlatVideoSuperficie(void);
static enum AVPixelFormat formatoMediacodec(AVCodecContext*, const enum AVPixelFormat* f) {
    for (const enum AVPixelFormat* p = f; *p != AV_PIX_FMT_NONE; p++) if (*p == AV_PIX_FMT_MEDIACODEC) return *p;
    return f[0];
}
#endif
static bool videoForcarUmaThread = false;   // iniciarVideoMP4: memória entre 100 e 125 MB
static bool decodificadorTravou = false;   // reservado: a abertura com prazo em outra thread (4.11) derrubava o app

static bool abrirDecodificadorVideo() {
    AVStream* stream = pFormatCtx->streams[videoStream];
    const AVCodec* codec = avcodec_find_decoder(stream->codecpar->codec_id);
    if (!codec) return false;
    decodificadorTravou = false;

    int largura = stream->codecpar->width, altura = stream->codecpar->height;
    int threads = (int64_t)largura * altura <= 1280 * 720 ? 4 : 5;
    // Pouca memória (Telegram aberto: 126 MB livres e o 1080p caía ao abrir): cada thread a mais
    // guarda seus próprios quadros. Com 3 threads o 1080p ainda decodifica a 24 fps.
    {
        int livre = memoriaFlexivelMB();
        if (livre < 220 && threads > 3) { threads = 3; logVideoInfo("MEMORIA baixa (%d MB): decodificando com 3 threads", livre); }
        // As quedas com 91 a 151 MB livres eram de um vídeo aberto logo depois de outro (threads
        // recriadas: ver THREADS REAPROVEITADAS); com 100 MB e 3 threads também abriu. Só abaixo
        // de 100 MB reduz.
        if (livre < 100 && threads > 1) { threads = 1; logVideoInfo("MEMORIA critica (%d MB): decodificando com 1 thread", livre); }
        if (videoForcarUmaThread && threads > 1) threads = 1;
    }

#ifdef HN_ANDROID
    // Android: decodificação por hardware (MediaCodec) quando o aparelho tem; se não abrir, software.
    {
        const char* nomeHw = NULL;
        switch (stream->codecpar->codec_id) {
        case AV_CODEC_ID_H264: nomeHw = "h264_mediacodec"; break;
        case AV_CODEC_ID_HEVC: nomeHw = "hevc_mediacodec"; break;
        case AV_CODEC_ID_MPEG4: nomeHw = "mpeg4_mediacodec"; break;
        case AV_CODEC_ID_VP8: nomeHw = "vp8_mediacodec"; break;
        case AV_CODEC_ID_VP9: nomeHw = "vp9_mediacodec"; break;
        default: break;
        }
        struct stat semHw;   // diagnóstico: com este arquivo, sempre software
        if (stat("/data/HyperNeiva/sem_mediacodec.txt", &semHw) == 0) nomeHw = NULL;
        const AVCodec* hw = nomeHw ? avcodec_find_decoder_by_name(nomeHw) : NULL;
        // Só com a superfície de vídeo: copiar a saída do MediaCodec pela CPU (sem superfície) era mais lento
        // que o software na TV (20 fps em 720p contra 24 do software).
        void* superficie = hw ? hnPlatVideoSuperficie() : NULL;
        if (hw && superficie) {
            pCodecCtx = avcodec_alloc_context3(hw);
            AVMediaCodecContext* mc = pCodecCtx ? av_mediacodec_alloc_context() : NULL;
            if (pCodecCtx && mc && av_mediacodec_default_init(pCodecCtx, mc, superficie) >= 0) {
                avcodec_parameters_to_context(pCodecCtx, stream->codecpar);
                pCodecCtx->pkt_timebase = stream->time_base;
                pCodecCtx->get_format = formatoMediacodec;
                if (avcodec_open2(pCodecCtx, hw, NULL) >= 0) { logVideoInfo("MediaCodec %s com superficie", nomeHw); return true; }
            }
            if (pCodecCtx) { av_mediacodec_default_free(pCodecCtx); avcodec_free_context(&pCodecCtx); }
            else if (mc) av_free(mc);
            logVideoInfo("MediaCodec %s nao abriu: decodificando em software", nomeHw);
        }
        else if (hw) logVideoInfo("sem superficie de video: decodificando em software");
    }
#endif
    // O decodificador roda fora do loop principal, então a latência das threads por quadro é
    // só alguns quadros a mais de espera na abertura, e nunca segura a tela.
    for (int tentativa = 0; tentativa < 2; tentativa++) {
        pCodecCtx = avcodec_alloc_context3(codec);
        if (!pCodecCtx) return false;
        avcodec_parameters_to_context(pCodecCtx, stream->codecpar);
        pCodecCtx->pkt_timebase = stream->time_base;
        pCodecCtx->thread_count = tentativa == 0 ? threads : 1;
        pCodecCtx->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
        pCodecCtx->flags2 |= AV_CODEC_FLAG2_FAST;
        if (largura > 1920 || altura > 1920) pCodecCtx->lowres = 1;
        // Aberto aqui mesmo, como até a 4.10: abrir numa thread auxiliar (4.11) fazia todo vídeo
        // cair logo depois do INICIO VIDEO.
        if (avcodec_open2(pCodecCtx, codec, NULL) >= 0) return true;
        avcodec_free_context(&pCodecCtx);
    }
    return false;
}

static bool abrirDecodificadorAudio() {
    AVStream* stream = pFormatCtx->streams[audioStream];
    const AVCodec* codec = avcodec_find_decoder(stream->codecpar->codec_id);
    if (!codec) return false;

    aCodecCtx = avcodec_alloc_context3(codec);
    if (!aCodecCtx) return false;
    avcodec_parameters_to_context(aCodecCtx, stream->codecpar);
    aCodecCtx->pkt_timebase = stream->time_base;
    aCodecCtx->thread_count = 1;
    if (avcodec_open2(aCodecCtx, codec, NULL) < 0) return false;

#if LIBAVUTIL_VERSION_MAJOR >= 58
    AVChannelLayout saida;
    av_channel_layout_default(&saida, 2);
    swr_alloc_set_opts2(&swr_ctx, &saida, AV_SAMPLE_FMT_S16, AUDIO_TAXA,
        &aCodecCtx->ch_layout, aCodecCtx->sample_fmt, aCodecCtx->sample_rate, 0, NULL);
#else
    uint64_t layoutEntrada = aCodecCtx->channel_layout;
    if (layoutEntrada == 0) layoutEntrada = av_get_default_channel_layout(aCodecCtx->channels);
    swr_ctx = swr_alloc_set_opts(NULL, AV_CH_LAYOUT_STEREO, AV_SAMPLE_FMT_S16, AUDIO_TAXA,
        layoutEntrada, aCodecCtx->sample_fmt, aCodecCtx->sample_rate, 0, NULL);
#endif
    if (!swr_ctx || swr_init(swr_ctx) < 0) return false;

    audio_out_buffer = (uint8_t*)av_malloc(AUDIO_BUFFER_FRAMES * 4);
    return audio_out_buffer != NULL;
}

static void reiniciarEstadoMotor() {
    pararThreads = false; apresentadorSair = false; apresentadorAtivo = false;
    serialAtual = 1; serialRelogio = 0; seekPedido = false;
    filaFramesCabeca = 0; filaFramesCauda = 0;
    video_ring_read_pos = 0; video_ring_write_pos = 0;
    audioEscritas = 0; audioTocadas = 0; audioAncora = 0.0;
    audioAncoraValida = false; audioLiberado = false; audioFlushPedido = false;
    relogioVideo = 0.0; relogioTocadasAnterior = -1;
    multiplicadorAnterior = lerCompartilhado(video_fps_multiplier);
    videoSerial = 1; videoDescartarAte = 0.0; videoUltimoPts = 0.0; videoUltimaEntregaUs = 0; videoDrenado = false;
    nivelQualidade = 0; atrasoSuave = 0.0; reiniciarQualidade = false;
    ultimaMudancaNivelUs = sceKernelGetProcessTime(); ultimaReducaoNivelUs = 0;
    esperaReducaoNivelUs = ESPERA_REDUCAO_INICIAL_US;
    conversorSemThreads = false;
    ptsAtual = 0.0; versaoCamada = 0; apresentadorTick = 0; camadaAtual = NULL;
    proximoNumeroFrame = 1; numeroFrameAtual = 0; numeroFrameAdiantado = 0;
    ultimoDw = 0; ultimoDh = 0; ultimoDx = 0; ultimoDy = 0; ultimoPip = false; ultimoOverlay = false;
    estatExibidos = 0; estatDecodificados = 0; estatDescartados = 0; estatUnderruns = 0;
    estatConverterUs = 0; estatComporUs = 0;
    logExibidos = 0; logDecodificados = 0; logDescartados = 0; logUnderruns = 0;
    logConverterUs = 0; logComporUs = 0; logUltimoUs = 0;
}

// Motivo da última recusa do player (ex.: vídeo 4K), para quem abriu mostrar ao usuário.
char videoMotivoRecusa[160] = "";
void iniciarVideoMP4(const char* caminho) {
    videoMotivoRecusa[0] = 0;
    video_repetir = true;
    video_telegram = false;
    video_legenda_altura = 0;
    video_legenda_visivel = false;
    video_terminou = false;
    bloqueio_fechar_video = false;
    bloqueio_audio_nativo = true;

    extern void pausarMusicaParaVideo();
    pausarMusicaParaVideo();
    sceKernelUsleep(150000);

    if (videoRodando) pararVideo();

    // A troca rápida de vídeo (episódio seguinte) caía ao criar threads: ver "THREADS
    // REAPROVEITADAS" no começo do arquivo. Esperar 6 s não resolvia (4.20).
#if !defined(_WIN32) && !defined(HN_ANDROID)
    {
        int total; unsigned criadas, reusos, diretas;
        hnPoolInfo(&total, &criadas, &reusos, &diretas);
        logVideoInfo("THREADS: %d no app (%u criadas, %u reaproveitadas, %u comuns); fim do video anterior ha %d ms", total, criadas, reusos, diretas,
                     videoFimUs ? (int)((sceKernelGetProcessTime() - videoFimUs) / 1000) : -1);
    }
#endif

    // Memória do app (flexível) baixa demais: abrir o decodificador congelava ou derrubava o app
    // (log de 17 e 18/11: 91, 106, 107 e 118 MB livres travaram, mesmo com 2 threads; 128 MB ou
    // mais abriram). O vídeo tem prioridade: solta tudo que o menu recarrega sozinho depois
    // (imagens/emojis/letras do Telegram, capas, fundo dinâmico, prévias, texturas, personagem),
    // espera um pouco a memória voltar e, com pouca, decodifica com 1 thread. Só recusa abaixo de 100 MB.
    videoForcarUmaThread = false;
    {
        int antes = memoriaFlexivelMB(), livre = antes;
        if (livre < 160) {
            extern void telegramLiberarMemoriaParaVideo(), limparCacheGrafico(), liberarSpriteSheetParaEmu();
            telegramLiberarMemoriaParaVideo();
            limparCacheGrafico();
            liberarSpriteSheetParaEmu();
            livre = memoriaFlexivelMB();
            for (int espera = 0; espera < 12 && livre < 125; espera++) { sceKernelUsleep(250000); livre = memoriaFlexivelMB(); }
            logVideoInfo("MEMORIA liberada para o video: %d MB -> %d MB", antes, livre);
        }
        if (livre < 100) {
            snprintf(videoMotivoRecusa, sizeof(videoMotivoRecusa), "MEMORIA BAIXA (%d MB) MESMO DEPOIS DE LIBERAR: O VIDEO NAO ABRIU PARA O APP NAO TRAVAR. FECHE E ABRA O APP.", livre);
            logVideoInfo("ERRO: %s (%s)", videoMotivoRecusa, caminho ? caminho : "");
            snprintf(msgStatus, sizeof(msgStatus), "%s", videoMotivoRecusa); msgTimer = 600;
            bloqueio_audio_nativo = false;
            retomarMusicaAposVideo();
            return;
        }
    }

    video_pausado = false;
    video_pausado_por_tela = false;
    video_minimizado = false;
    memset(thumb_ready, 0, sizeof(thumb_ready));
    video_time_current = 0.0; audio_time_current = 0.0;

    snprintf(msgStatus, sizeof(msgStatus), "FFMPEG: Descritor Turbo Ativo!");
    msgTimer = 180;

    if (caminho && strlen(caminho) > 0 && caminho != ultimo_video_tocado) {
        snprintf(ultimo_video_tocado, sizeof(ultimo_video_tocado), "%s", caminho);
    }

    const char* nomeArquivo = strrchr(ultimo_video_tocado, '/');
    snprintf(info_nome, sizeof(info_nome), "%s", nomeArquivo ? nomeArquivo + 1 : ultimo_video_tocado);

    rotacionarLogVideo();
    reiniciarControlesPlayer();
    reiniciarEstadoMotor();

    // Vídeo do Telegram em andamento: lê pelo TDLib em vez de direto do arquivo.
    extern AVIOContext* telegramAbrirFluxo(const char* caminho);
    AVIOContext* fluxoTelegram = telegramAbrirFluxo(caminho);
    // IPTV (iptv.h): https e .m3u8 não têm TLS no FFmpeg deste OpenOrbis, então ganham leitor
    // próprio por sceHttp; http puro continua indo direto pelo FFmpeg (mais simples e robusto).
    extern AVIOContext* iptvAbrirFluxo(const char* caminho);
    AVIOContext* fluxoIptv = fluxoTelegram ? NULL : iptvAbrirFluxo(caminho);
    filaVideoLimiteRedeAtual = filaVideoLimiteRedePendente ? filaVideoLimiteRedePendente : FILA_VIDEO_MAX_BYTES_REDE;
    filaVideoLimiteRedePendente = 0;
    filaVideoLeve = fluxoTelegram != NULL || fluxoIptv != NULL || strstr(caminho, "://") != NULL || memoriaFlexivelMB() < 220;
    if (fluxoTelegram) {
        pFormatCtx = avformat_alloc_context();
        pFormatCtx->pb = fluxoTelegram;
        pFormatCtx->flags |= AVFMT_FLAG_CUSTOM_IO;
    }
    else if (fluxoIptv) {
        pFormatCtx = avformat_alloc_context();
        pFormatCtx->pb = fluxoIptv;
        pFormatCtx->flags |= AVFMT_FLAG_CUSTOM_IO;
    }
    // Vídeo http puro (ex.: canal de IPTV sem TLS): usa o User-Agent/timeout/proxy pedidos.
    AVDictionary* opcoesAbertura = NULL;
    if (!fluxoTelegram && !fluxoIptv && strstr(caminho, "://") != NULL && videoHttpUserAgentPendente[0]) {
        char cab[200]; snprintf(cab, sizeof(cab), "User-Agent: %s\r\n", videoHttpUserAgentPendente);
        av_dict_set(&opcoesAbertura, "headers", cab, 0);
        av_dict_set(&opcoesAbertura, "timeout", videoHttpTimeoutPendente ? "15000000" : "600000000", 0);
        if (videoHttpProxyPendente[0]) { char prox[160]; snprintf(prox, sizeof(prox), "http://%s", videoHttpProxyPendente); av_dict_set(&opcoesAbertura, "http_proxy", prox, 0); }
    }
    videoHttpUserAgentPendente[0] = 0;
    bool aberturaDeRede = !fluxoTelegram && (fluxoIptv != NULL || strstr(caminho, "://") != NULL);
    uint64_t inicioAbertura = sceKernelGetProcessTime();
    if (aberturaDeRede) {
        logVideoInfo("ABRINDO (rede): %s", ultimo_video_tocado);
        if (!pFormatCtx) pFormatCtx = avformat_alloc_context();
        if (pFormatCtx) { pFormatCtx->interrupt_callback.callback = interromperAberturaRede; pFormatCtx->interrupt_callback.opaque = NULL; }
        prazoAberturaUs = inicioAbertura + PRAZO_ABERTURA_REDE_US;
    }
    // IPTV: só entrega ao FFmpeg um canal que já está mandando dados (iptv.h, iptvFluxoPronto).
    // Sondar um fluxo vazio derrubava o app (Band 403, Pluto 302, Agro Brasil sem resposta).
    if (fluxoIptv) {
        extern bool iptvFluxoPronto();
        if (!iptvFluxoPronto()) {
            bool estourou = videoAberturaEstourou();
            prazoAberturaUs = 0;
            if (opcoesAbertura) av_dict_free(&opcoesAbertura);
            logVideoInfo("ERRO: nao abriu %s (%s, %.1f s)", ultimo_video_tocado, estourou ? "tempo esgotado" : "sem resposta", (sceKernelGetProcessTime() - inicioAbertura) / 1000000.0);
            extern const char* iptvUltimoErro(); extern void iptvFecharFluxo();
            const char* motivo = iptvUltimoErro();
            if (motivo && motivo[0]) logVideoInfo("IPTV motivo: %s", motivo);
            if (pFormatCtx) { pFormatCtx->pb = NULL; avformat_free_context(pFormatCtx); pFormatCtx = NULL; }
            iptvFecharFluxo();
            logVideoInfo("IPTV fluxo fechado");
            bloqueio_audio_nativo = false;
            retomarMusicaAposVideo();
            return;
        }
    }
    if (aberturaDeRede) logVideoInfo("ABRINDO (rede): sondando o formato");
    if (avformat_open_input(&pFormatCtx, (fluxoTelegram || fluxoIptv) ? "" : caminho, NULL, &opcoesAbertura) != 0) {
        bool estourou = videoAberturaEstourou();
        prazoAberturaUs = 0;
        if (opcoesAbertura) av_dict_free(&opcoesAbertura);
        logVideoInfo("ERRO: nao abriu %s (%s, %.1f s)", ultimo_video_tocado, estourou ? "tempo esgotado" : "recusado", (sceKernelGetProcessTime() - inicioAbertura) / 1000000.0);
        if (fluxoIptv) {
            extern const char* iptvUltimoErro(); extern void iptvFecharFluxo();
            const char* motivo = iptvUltimoErro();
            if (motivo && motivo[0]) logVideoInfo("IPTV motivo: %s", motivo);
            logVideoInfo("IPTV fechando fluxo");
            iptvFecharFluxo();
            logVideoInfo("IPTV fluxo fechado");
        }
        bloqueio_audio_nativo = false;
        retomarMusicaAposVideo();
        return;
    }
    if (opcoesAbertura) av_dict_free(&opcoesAbertura);
    avformat_find_stream_info(pFormatCtx, NULL);
    if (aberturaDeRede) {
        bool estourou = videoAberturaEstourou();
        prazoAberturaUs = 0;
        logVideoInfo("ABERTURA (rede): %.1f s%s", (sceKernelGetProcessTime() - inicioAbertura) / 1000000.0, estourou ? " - tempo esgotado" : "");
        if (estourou) {
            logVideoInfo("ERRO: canal nao respondeu a tempo %s", ultimo_video_tocado);
            avformat_close_input(&pFormatCtx);
            if (fluxoIptv) { extern void iptvFecharFluxo(); iptvFecharFluxo(); }
            bloqueio_audio_nativo = false;
            retomarMusicaAposVideo();
            return;
        }
    }

    // Codec preferido (IPTV): só importa quando a fonte oferece mais de uma faixa de vídeo
    // (ex.: HLS com variantes em codecs diferentes). Sem isso, pega a primeira, como sempre foi.
    int codecPref = videoCodecPreferidoPendente; videoCodecPreferidoPendente = -1;
    videoStream = -1; audioStream = -1;
    int videosEncontrados = 0;
    for (unsigned int i = 0; i < pFormatCtx->nb_streams; i++) {
        AVCodecParameters* p = pFormatCtx->streams[i]->codecpar;
        if (p->codec_type == AVMEDIA_TYPE_VIDEO) {
            videosEncontrados++;
            if (videoStream == -1) videoStream = i;
            else if (codecPref >= 0) {
                AVCodecID alvo = codecPref == 0 ? AV_CODEC_ID_HEVC : codecPref == 1 ? AV_CODEC_ID_H264 : AV_CODEC_ID_AV1;
                if (p->codec_id == alvo && pFormatCtx->streams[videoStream]->codecpar->codec_id != alvo) videoStream = i;
            }
        }
        else if (p->codec_type == AVMEDIA_TYPE_AUDIO && audioStream == -1) audioStream = i;
    }
    (void)videosEncontrados;
    // Canal de rede: marca cada etapa até o INICIO VIDEO (o AgroCanal caiu aqui, com 100 MB livres).
    // Com pouca memória, também para arquivo local (a troca de episódio do Telegram caiu aqui).
    bool etapasNoLog = true;   // cada etapa da abertura no log: mostra onde parou se o app cair
    #define ETAPA_REDE(nome) do { if (etapasNoLog) logVideoInfo("ETAPA %s: %s (livre %d MB)", aberturaDeRede ? "rede" : "arquivo", nome, memoriaFlexivelMB()); } while (0)
    if (aberturaDeRede && videoStream >= 0) {
        AVCodecParameters* pv = pFormatCtx->streams[videoStream]->codecpar;
        logVideoInfo("ETAPA rede: %u faixas, video %dx%d codec %d, audio %d", pFormatCtx->nb_streams, pv->width, pv->height, (int)pv->codec_id,
            audioStream >= 0 ? (int)pFormatCtx->streams[audioStream]->codecpar->codec_id : -1);
    }
    ETAPA_REDE("abrindo decodificador de video");

    // 4K (maior que 1920) em codec sem decodificação reduzida (lowres): HEVC, H.264, AV1 e VP9.
    // No PS4 por software não cabe na memória: Stremio 3840x1600 HEVC deu "ERRO DE LEITURA -12"
    // (sem memória) e tela preta; a segunda tentativa congelou o app ao abrir o decodificador.
    if (videoStream >= 0) {
        AVCodecParameters* pv = pFormatCtx->streams[videoStream]->codecpar;
        const AVCodec* dec = avcodec_find_decoder(pv->codec_id);
        if ((pv->width > 1920 || pv->height > 1920) && (!dec || dec->max_lowres == 0)) {
            snprintf(videoMotivoRecusa, sizeof(videoMotivoRecusa), "VIDEO %dx%d (%s): O PS4 NAO DECODIFICA 4K. ESCOLHA OUTRA FONTE (1080P)",
                     pv->width, pv->height, dec ? dec->name : "?");
            logVideoInfo("ERRO: %s em %s", videoMotivoRecusa, ultimo_video_tocado);
            snprintf(msgStatus, sizeof(msgStatus), "%s", videoMotivoRecusa); msgTimer = 500;
            liberarRecursosVideo();
            // Solta a leitura (Telegram, Stremio, celular, IPTV) como o pararVideo faz.
            extern void telegramFecharFluxo(), iptvFecharFluxo();
            telegramFecharFluxo();
            iptvFecharFluxo();
            bloqueio_audio_nativo = false;
            retomarMusicaAposVideo();
            return;
        }
    }

    if (videoStream == -1 || !abrirDecodificadorVideo()) {
        logVideoInfo("ERRO: sem video decodificavel em %s", ultimo_video_tocado);
        if (decodificadorTravou) snprintf(videoMotivoRecusa, sizeof(videoMotivoRecusa), "O DECODIFICADOR NAO RESPONDEU (POUCA MEMORIA). FECHE E ABRA O APP PARA VER ESTE VIDEO.");
        else snprintf(videoMotivoRecusa, sizeof(videoMotivoRecusa), "FORMATO DE VIDEO SEM SUPORTE NESTE PLAYER.");
        snprintf(msgStatus, sizeof(msgStatus), "%s", videoMotivoRecusa); msgTimer = 500;
        liberarRecursosVideo();
        { extern void telegramFecharFluxo(), iptvFecharFluxo(); telegramFecharFluxo(); iptvFecharFluxo(); }
        bloqueio_audio_nativo = false;
        retomarMusicaAposVideo();
        return;
    }

    ETAPA_REDE("decodificador de video aberto");
    if (audioStream != -1) {
        temAudio = abrirDecodificadorAudio();
        ETAPA_REDE(temAudio ? "audio aberto" : "audio falhou");
        if (!temAudio) {
            logVideoInfo("AVISO: audio nao abriu, tocando sem som");
            if (swr_ctx) swr_free(&swr_ctx);
            if (aCodecCtx) avcodec_free_context(&aCodecCtx);
        }
    }

    AVStream* streamVideo = pFormatCtx->streams[videoStream];
    tbVideo = streamVideo->time_base;
    if (temAudio) tbAudio = pFormatCtx->streams[audioStream]->time_base;
    tempoBaseArquivo = pFormatCtx->start_time != AV_NOPTS_VALUE ? (double)pFormatCtx->start_time / AV_TIME_BASE : 0.0;
    video_time_total = pFormatCtx->duration > 0 ? (double)pFormatCtx->duration / AV_TIME_BASE : 0.0;
    ETAPA_REDE("legendas");
    legendaAbrirVideo(pFormatCtx, ultimo_video_tocado, tempoBaseArquivo, fluxoTelegram != NULL || strstr(ultimo_video_tocado, "://") != NULL);
    ultimaLegenda = 0;

    AVRational taxa = streamVideo->avg_frame_rate;
    if (taxa.num <= 0 || taxa.den <= 0) taxa = streamVideo->r_frame_rate;
    double fps = (taxa.num > 0 && taxa.den > 0) ? av_q2d(taxa) : 24.0;
    if (fps < 1.0 || fps > 240.0) fps = 24.0;
    duracaoFrame = 1.0 / fps;
    fps_video = fps;

    filaVideo.capacidade = FILA_VIDEO_CAP; filaVideo.cabeca = 0; filaVideo.cauda = 0; filaVideo.bytes = 0;
    filaAudio.capacidade = FILA_AUDIO_CAP; filaAudio.cabeca = 0; filaAudio.cauda = 0; filaAudio.bytes = 0;
    filaVideo.itens = (EntradaPacote*)calloc(FILA_VIDEO_CAP, sizeof(EntradaPacote));
    filaAudio.itens = (EntradaPacote*)calloc(FILA_AUDIO_CAP, sizeof(EntradaPacote));
    ETAPA_REDE("filas prontas, preparando a tela");

    if (!filaVideo.itens || !filaAudio.itens || !graficosPrepararApresentacao()) {
        logVideoInfo("ERRO: sem memoria para o player");
        liberarRecursosVideo();
        bloqueio_audio_nativo = false;
        retomarMusicaAposVideo();
        return;
    }

    logVideoInfo("--- INICIO VIDEO ---");
    logVideoInfo("Arquivo: %s", ultimo_video_tocado);
    logVideoInfo("Resolucao Original: %dx%d (LowRes:%d)", streamVideo->codecpar->width, streamVideo->codecpar->height, pCodecCtx->lowres);
    logVideoInfo("Duracao Total: %.2fs", video_time_total);
    logVideoInfo("FPS Original: %.2f", fps);
    logVideoInfo("Decoder: %s | Threads:%d | ThreadType:%d | Audio:%s", pCodecCtx->codec->name, pCodecCtx->thread_count,
        pCodecCtx->active_thread_type, temAudio ? aCodecCtx->codec->name : "nenhum");

    videoRodando = true;
    logVideoInfo("ETAPA criando threads do player");
    thVideoViva = criarThread(&thVideo, threadVideo);
    if (temAudio) thAudioViva = criarThread(&thAudio, threadAudio);
    thDemuxViva = criarThread(&thDemux, threadDemux);
    thApresentadorViva = criarThread(&thApresentador, threadApresentador);
    logVideoInfo("ETAPA threads do player criadas (livre %d MB)", memoriaFlexivelMB());

    if (!thVideoViva || !thDemuxViva || !thApresentadorViva || (temAudio && !thAudioViva)) {
        logVideoInfo("ERRO: nao criou as threads do player");
        pararVideo();
    }
}

void pularParaTempo(double tempo) {
    if (!videoRodando) return;
    if (video_time_total > 1.0 && tempo > video_time_total - 1.0) tempo = video_time_total - 1.0;
    if (tempo < 0) tempo = 0;
    video_time_current = tempo;
    pedirSeek(tempo);
}
