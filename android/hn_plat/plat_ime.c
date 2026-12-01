// hn_plat: teclado do sistema (sceImeDialog*) e CommonDialog.
// O app escreve o texto inicial no buffer do PS4 (uint16_t, mesmo declarado wchar_t, que no Android
// tem 4 bytes) e espera: status 1 enquanto aberto, 2 quando terminou; resultado: botão 0 = OK.
// No Android o diálogo é Java (HyperNeivaActivity.mostrarTeclado) e responde por hnPlatImeResposta.
#include "hn_plat.h"
#include <stdio.h>
#include <string.h>
#include <pthread.h>

typedef struct {
    uint32_t userId; int type; uint64_t supportedLanguages; int enterLabel; int inputMethod; void* filter;
    uint32_t option; uint32_t maxTextLength; uint16_t* inputTextBuffer; float posx, posy; int hAlign, vAlign;
    const uint16_t* placeholder; const uint16_t* title; int8_t reserved[16];
} HnImeSetting;   // mesma disposição do OrbisImeDialogSetting

static pthread_mutex_t hnImeTrava = PTHREAD_MUTEX_INITIALIZER;
static volatile int hnImeStatus = 0;       // 0 nada, 1 aberto, 2 terminou
static int hnImeBotao = 1;
static uint16_t* hnImeBuffer = NULL;
static uint32_t hnImeMax = 0;

// UTF-16 do PS4 -> UTF-8
static void hnUtf16ParaUtf8(const uint16_t* s, char* o, size_t tam) {
    size_t n = 0;
    for (int i = 0; s && s[i] && n + 4 < tam; i++) {
        uint32_t c = s[i];
        if (c >= 0xD800 && c <= 0xDBFF && s[i + 1] >= 0xDC00 && s[i + 1] <= 0xDFFF) { c = 0x10000 + ((c - 0xD800) << 10) + (s[i + 1] - 0xDC00); i++; }
        if (c < 0x80) o[n++] = (char)c;
        else if (c < 0x800) { o[n++] = (char)(0xC0 | (c >> 6)); o[n++] = (char)(0x80 | (c & 63)); }
        else if (c < 0x10000) { o[n++] = (char)(0xE0 | (c >> 12)); o[n++] = (char)(0x80 | ((c >> 6) & 63)); o[n++] = (char)(0x80 | (c & 63)); }
        else { o[n++] = (char)(0xF0 | (c >> 18)); o[n++] = (char)(0x80 | ((c >> 12) & 63)); o[n++] = (char)(0x80 | ((c >> 6) & 63)); o[n++] = (char)(0x80 | (c & 63)); }
    }
    o[n] = 0;
}

int sceImeDialogInit(const void* param, void* extendido) {
    (void)extendido;
    const HnImeSetting* p = (const HnImeSetting*)param;
    if (!p || !p->inputTextBuffer) return -1;
    pthread_mutex_lock(&hnImeTrava);
    if (hnImeStatus == 1) { pthread_mutex_unlock(&hnImeTrava); return (int)0x80BC0001; }   // já aberto
    hnImeBuffer = p->inputTextBuffer; hnImeMax = p->maxTextLength ? p->maxTextLength : 2048;
    hnImeStatus = 1; hnImeBotao = 1;
    pthread_mutex_unlock(&hnImeTrava);
    char titulo[300], inicial[4096];
    hnUtf16ParaUtf8(p->title, titulo, sizeof(titulo));
    hnUtf16ParaUtf8(p->inputTextBuffer, inicial, sizeof(inicial));
    if (!hnPlatMostrarTeclado(titulo, inicial, (int)hnImeMax, p->type)) {
        pthread_mutex_lock(&hnImeTrava); hnImeStatus = 0; pthread_mutex_unlock(&hnImeTrava);
        return -1;
    }
    return 0;
}
// As variantes internas do PS4 (usadas pelo teclado com mais opções) caem no mesmo diálogo.
int sceImeDialogInitInternal(const void* p, void* e) { return sceImeDialogInit(p, e); }
int sceImeDialogInitInternal2(const void* p, void* e) { return sceImeDialogInit(p, e); }
int sceImeDialogInitInternal3(const void* p, void* e) { return sceImeDialogInit(p, e); }

// Resposta do Java: texto em UTF-16 e botão (0 OK, 1 cancelar).
void hnPlatImeResposta(const uint16_t* texto, int tamanho, int botao) {
    pthread_mutex_lock(&hnImeTrava);
    if (hnImeStatus == 1 && hnImeBuffer) {
        if (botao == 0) {
            int n = tamanho < (int)hnImeMax ? tamanho : (int)hnImeMax;
            if (n < 0) n = 0;
            memcpy(hnImeBuffer, texto, (size_t)n * 2);
            hnImeBuffer[n] = 0;
        }
        hnImeBotao = botao;
        hnImeStatus = 2;
    }
    pthread_mutex_unlock(&hnImeTrava);
}

int sceImeDialogGetStatus(void) { return hnImeStatus; }
int sceImeDialogGetResult(void* resultado) {
    if (!resultado) return -1;
    memset(resultado, 0, 16);
    *(int32_t*)resultado = hnImeBotao;
    return hnImeStatus == 2 ? 0 : -1;
}
int sceImeDialogTerm(void) {
    pthread_mutex_lock(&hnImeTrava);
    hnImeStatus = 0; hnImeBuffer = NULL;
    pthread_mutex_unlock(&hnImeTrava);
    return 0;
}
int sceImeDialogAbort(void) { hnPlatImeResposta(NULL, 0, 2); return 0; }
int sceImeDialogForceClose(void) { return sceImeDialogAbort(); }
int sceImeDialogGetPanelSize(const void* p, uint32_t* w, uint32_t* h) { (void)p; if (w) *w = 1280; if (h) *h = 500; return 0; }
int sceImeDialogGetPanelSizeExtended(const void* p, const void* e, uint32_t* w, uint32_t* h) { (void)e; return sceImeDialogGetPanelSize(p, w, h); }
int sceImeDialogSetPanelPosition(float x, float y) { (void)x; (void)y; return 0; }
int sceImeDialogGetPanelPositionAndForm(void* p) { (void)p; return 0; }
int sceImeDialogGetCurrentStarState(void) { return 0; }

int32_t sceCommonDialogInitialize(void) { return 0; }
bool sceCommonDialogIsUsed(void) { return hnImeStatus == 1; }
