// hn_plat: tela (sceVideoOut*). O app desenha quadros 1920x1080 ARGB em buffers próprios (menu, vídeo,
// emulador) e chama sceVideoOutSubmitFlip. Aqui o flip copia o quadro para uma área de troca e espera
// a thread principal do SDL apresentá-lo (textura na GPU, ajuste à tela com faixas, vsync). Assim o
// app pode desenhar de qualquer thread (o apresentador do vídeo tem a dele), como no PS4.
#include "hn_plat.h"
#include <SDL.h>
#include <string.h>
#include <stdlib.h>
#include <pthread.h>
#include <time.h>
#include <math.h>
#include <stdio.h>

#define HN_W 1920
#define HN_H 1080
#define HN_MAX_BUFFERS 16

static SDL_Window* hnJanela = NULL;
static SDL_Renderer* hnRender = NULL;
static SDL_Texture* hnTextura = NULL;
static uint32_t* hnBuffers[HN_MAX_BUFFERS];
static uint32_t* hnTroca = NULL;          // último quadro pedido
static pthread_mutex_t hnTrocaTrava = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t hnTrocaSinal = PTHREAD_COND_INITIALIZER;
static volatile bool hnNovo = false;
static volatile uint64_t hnApresentados = 0;
int hnTelaX = 0, hnTelaY = 0, hnTelaW = HN_W, hnTelaH = HN_H, hnJanelaW = HN_W, hnJanelaH = HN_H;
int hnDestX = 0, hnDestY = 0, hnDestW = 0, hnDestH = 0;   // onde o quadro foi desenhado na janela (navegador ao lado)
// Celular em pé: o app pode desenhar um quadro vertical (QW x QH, com os mesmos 1920*1080 pixels do buffer).
// hnPlatQuadroRetrato marca o próximo flip; o quadro apresentado define a conta do toque (hnQuadroAtualW/H).
int hnQuadroAtualW = HN_W, hnQuadroAtualH = HN_H;
static volatile int hnPedidoRetW = 0, hnPedidoRetH = 0;
static int hnTrocaRetW = 0, hnTrocaRetH = 0;
static SDL_Texture* hnTexturaRet = NULL; static int hnTexRetW = 0, hnTexRetH = 0;
static bool hnPaisagemVelha = false;   // a textura deitada ficou para trás enquanto o quadro era vertical
void hnPlatQuadroRetrato(int w, int h) { hnPedidoRetW = w; hnPedidoRetH = h; }
bool hnPlatRetratoDims(int* w, int* h) {
    extern int hnRetrato, hnSaidaW, hnSaidaH;
    // Teste (TV não gira): com configuracao/forcar_retrato.txt o quadro vertical aparece mesmo deitado.
    static uint64_t olhadoEm = 0; static bool forcado = false;
    uint64_t agora = hnPlatMicros();
    if (agora - olhadoEm > 2000000) {
        olhadoEm = agora;
        FILE* f = fopen("/data/HyperNeiva/configuracao/forcar_retrato.txt", "r"); forcado = f != NULL; if (f) fclose(f);
    }
    int sw = hnSaidaW, sh = hnSaidaH;
    if (forcado) { sw = 9; sh = 19; }
    else if (!hnRetrato || sw <= 0 || sh <= 0) return false;
    // Mesma proporção da tela do celular, sem passar dos pixels do buffer (largura par).
    double area = (double)HN_W * HN_H;
    int qh = (int)sqrt(area * sh / sw);
    if (qh > 2400) qh = 2400;
    int qw = ((int)(area / qh)) & ~1;
    if (qw > 1200) { qw = 1200; }
    *w = qw; *h = qh;
    return true;
}

// ---------------------------------------------------------------- camada de vídeo (YUV na GPU)
// O player manda o quadro YUV 4:2:0 e deixa um buraco transparente (alfa 0) no buffer da tela. Cada buffer
// lembra se tem vídeo e onde; o flip leva essa marca junto com o quadro, e a apresentação desenha a
// textura YUV (a GPU converte a cor e escala) e a interface por cima, com mistura por alfa.
static pthread_mutex_t hnYuvTrava = PTHREAD_MUTEX_INITIALIZER;
static uint8_t* hnYuv = NULL; static size_t hnYuvCap = 0;
static int hnYuvFmt = -1, hnYuvW = 0, hnYuvH = 0, hnYuvModo = 0; static bool hnYuvNovo = false;
static SDL_Texture* hnYuvTextura = NULL; static int hnTexFmt = -1, hnTexW = 0, hnTexH = 0, hnTexModo = -1;
static bool hnBufCamada[HN_MAX_BUFFERS]; static SDL_Rect hnBufRet[HN_MAX_BUFFERS];
static bool hnTrocaCamada = false; static SDL_Rect hnTrocaRet;
// Superfície do MediaCodec (SurfaceView atrás): o buffer marca que o buraco transparente é dela.
static bool hnBufSup[HN_MAX_BUFFERS]; static bool hnTrocaSup = false;
static SDL_Rect hnSupEnviado = { -1, -1, -1, -1 };

// formato 0 = I420 (3 planos), 1 = NV12 (Y + UV intercalado); modoCor 0 = BT.601, 1 = BT.709, 2 = faixa completa (JPEG)
void hnPlatVideoCamada(const uint32_t* tela, int formato, int largura, int altura, const uint8_t* const planos[3],
                       const int passos[3], int modoCor, int dx, int dy, int dw, int dh) {
    if (largura <= 0 || altura <= 0 || !planos[0] || !planos[1] || (formato == 0 && !planos[2])) return;
    int cw = (largura + 1) / 2, ch = (altura + 1) / 2;
    size_t tam = (size_t)largura * altura + (size_t)cw * ch * 2;
    pthread_mutex_lock(&hnYuvTrava);
    if (tam > hnYuvCap) { free(hnYuv); hnYuv = (uint8_t*)malloc(tam); hnYuvCap = hnYuv ? tam : 0; }
    if (hnYuv) {
        uint8_t* d = hnYuv;
        for (int y = 0; y < altura; y++, d += largura) memcpy(d, planos[0] + (size_t)y * passos[0], largura);
        if (formato == 1) for (int y = 0; y < ch; y++, d += cw * 2) memcpy(d, planos[1] + (size_t)y * passos[1], cw * 2);
        else {
            for (int y = 0; y < ch; y++, d += cw) memcpy(d, planos[1] + (size_t)y * passos[1], cw);
            for (int y = 0; y < ch; y++, d += cw) memcpy(d, planos[2] + (size_t)y * passos[2], cw);
        }
        hnYuvFmt = formato; hnYuvW = largura; hnYuvH = altura; hnYuvModo = modoCor; hnYuvNovo = true;
    }
    pthread_mutex_unlock(&hnYuvTrava);
    if (!tela) return;   // só o quadro: a tela já tem o buraco no lugar
    pthread_mutex_lock(&hnTrocaTrava);
    for (int i = 0; i < HN_MAX_BUFFERS; i++) if (hnBuffers[i] == tela) {
        hnBufCamada[i] = hnYuv != NULL; hnBufSup[i] = false; hnBufRet[i].x = dx; hnBufRet[i].y = dy; hnBufRet[i].w = dw; hnBufRet[i].h = dh;
    }
    pthread_mutex_unlock(&hnTrocaTrava);
}
void hnPlatVideoSuperficieUsar(const uint32_t* tela, int dx, int dy, int dw, int dh) {
    if (!tela) return;
    pthread_mutex_lock(&hnTrocaTrava);
    for (int i = 0; i < HN_MAX_BUFFERS; i++) if (hnBuffers[i] == tela) {
        hnBufSup[i] = true; hnBufCamada[i] = false;
        hnBufRet[i].x = dx; hnBufRet[i].y = dy; hnBufRet[i].w = dw; hnBufRet[i].h = dh;
    }
    pthread_mutex_unlock(&hnTrocaTrava);
}
void hnPlatVideoCamadaDesligar(void) {
    pthread_mutex_lock(&hnTrocaTrava);
    memset(hnBufCamada, 0, sizeof(hnBufCamada));
    memset(hnBufSup, 0, sizeof(hnBufSup));
    hnTrocaCamada = false; hnTrocaSup = false;
    pthread_mutex_unlock(&hnTrocaTrava);
}
// Thread do SDL: envia o quadro YUV novo para a textura (recriada se mudar tamanho, formato ou cor).
static bool hnYuvAtualizarTextura(void) {
    bool ok = hnYuvTextura != NULL;
    pthread_mutex_lock(&hnYuvTrava);
    if (hnYuvNovo && hnYuv) {
        if (!hnYuvTextura || hnTexFmt != hnYuvFmt || hnTexW != hnYuvW || hnTexH != hnYuvH || hnTexModo != hnYuvModo) {
            if (hnYuvTextura) SDL_DestroyTexture(hnYuvTextura);
            SDL_SetYUVConversionMode(hnYuvModo == 2 ? SDL_YUV_CONVERSION_JPEG : hnYuvModo == 1 ? SDL_YUV_CONVERSION_BT709 : SDL_YUV_CONVERSION_BT601);
            hnYuvTextura = SDL_CreateTexture(hnRender, hnYuvFmt == 1 ? SDL_PIXELFORMAT_NV12 : SDL_PIXELFORMAT_IYUV, SDL_TEXTUREACCESS_STREAMING, hnYuvW, hnYuvH);
            hnTexFmt = hnYuvFmt; hnTexW = hnYuvW; hnTexH = hnYuvH; hnTexModo = hnYuvModo;
            if (!hnYuvTextura) hnPlatLog("textura YUV falhou: %s", SDL_GetError());
            else hnPlatLog("video na GPU: %dx%d %s modo %d", hnYuvW, hnYuvH, hnYuvFmt == 1 ? "NV12" : "I420", hnYuvModo);
        }
        if (hnYuvTextura) {
            int cw = (hnYuvW + 1) / 2, ch = (hnYuvH + 1) / 2;
            const uint8_t* y = hnYuv; const uint8_t* u = y + (size_t)hnYuvW * hnYuvH;
            if (hnYuvFmt == 1) SDL_UpdateNVTexture(hnYuvTextura, NULL, y, hnYuvW, u, cw * 2);
            else SDL_UpdateYUVTexture(hnYuvTextura, NULL, y, hnYuvW, u, cw, u + (size_t)cw * ch, cw);
        }
        hnYuvNovo = false;
        ok = hnYuvTextura != NULL;
    }
    pthread_mutex_unlock(&hnYuvTrava);
    return ok;
}

bool hnPlatVideoIniciar(void) {
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);   // a tela tem alfa: o vídeo do MediaCodec aparece por trás
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");   // Voltar vira tecla (Bolinha), não fecha o app
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight Portrait");   // celular: deitado ou em pé
    hnJanela = SDL_CreateWindow("Hyper Neiva", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, HN_W / 2, HN_H / 2,
                                SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_RESIZABLE);
    if (!hnJanela) { hnPlatLog("janela falhou: %s", SDL_GetError()); return false; }
    hnRender = SDL_CreateRenderer(hnJanela, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!hnRender) hnRender = SDL_CreateRenderer(hnJanela, -1, 0);
    if (!hnRender) { hnPlatLog("renderer falhou: %s", SDL_GetError()); return false; }
    hnTextura = SDL_CreateTexture(hnRender, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, HN_W, HN_H);
    hnTroca = (uint32_t*)calloc(HN_W * HN_H, 4);
    if (!hnTextura || !hnTroca) { hnPlatLog("textura falhou: %s", SDL_GetError()); return false; }
    SDL_RendererInfo info; SDL_GetRendererInfo(hnRender, &info);
    hnPlatLog("tela: renderer %s", info.name);
    return true;
}

// Medição da apresentação (log a cada 5 s enquanto houver quadros novos).
static int hnSujoY0 = HN_H, hnSujoY1 = 0;   // linhas mudadas ainda não enviadas (hnTrocaTrava)
// Faixas mudadas, cada uma com o próprio recorte horizontal: o personagem do menu e o relógio viram dois
// retângulos pequenos em vez de faixas da largura da tela.
#define HN_FAIXAS 8
typedef struct { int y0, y1, x0, x1; } HnFaixa;
static HnFaixa hnFaixas[HN_FAIXAS]; static int hnTotalFaixas = 0;
static void hnFaixaMarcar(int y, int x0, int x1) {
    if (y < hnSujoY0) hnSujoY0 = y;
    if (y + 1 > hnSujoY1) hnSujoY1 = y + 1;
    HnFaixa* f = hnTotalFaixas ? &hnFaixas[hnTotalFaixas - 1] : NULL;
    if (f && y >= f->y0 && y <= f->y1 + 8) {   // junta com a faixa anterior (buraco de até 8 linhas)
        if (y + 1 > f->y1) f->y1 = y + 1;
        if (x0 < f->x0) f->x0 = x0;
        if (x1 > f->x1) f->x1 = x1;
        return;
    }
    if (hnTotalFaixas == HN_FAIXAS) {   // sem espaço: junta tudo numa só
        HnFaixa u = hnFaixas[0];
        for (int i = 1; i < hnTotalFaixas; i++) {
            if (hnFaixas[i].y0 < u.y0) u.y0 = hnFaixas[i].y0;
            if (hnFaixas[i].y1 > u.y1) u.y1 = hnFaixas[i].y1;
            if (hnFaixas[i].x0 < u.x0) u.x0 = hnFaixas[i].x0;
            if (hnFaixas[i].x1 > u.x1) u.x1 = hnFaixas[i].x1;
        }
        hnFaixas[0] = u; hnTotalFaixas = 1;
        hnFaixaMarcar(y, x0, x1);
        return;
    }
    hnFaixas[hnTotalFaixas].y0 = y; hnFaixas[hnTotalFaixas].y1 = y + 1;
    hnFaixas[hnTotalFaixas].x0 = x0; hnFaixas[hnTotalFaixas].x1 = x1;
    hnTotalFaixas++;
}
static bool hnTexturaIniciada = false, hnToqueAntes = false;
static uint64_t hnMedLinhas = 0, hnMedTravaUs = 0, hnMedGlUs = 0, hnMedFlipUs = 0, hnMedFlips = 0;
static uint64_t hnMedInicio = 0, hnMedQuadros = 0, hnMedApres = 0, hnMedCopiaUs = 0, hnMedYuvUs = 0, hnMedPresentUs = 0;
void hnPlatVideoApresentar(void) {
    if (!hnRender) return;
    uint64_t t0 = hnPlatMicros(), t1 = t0, t2 = t0, t3 = t0;
    int w = HN_W, h = HN_H;
    SDL_GetRendererOutputSize(hnRender, &w, &h);
    SDL_GetWindowSize(hnJanela, &hnJanelaW, &hnJanelaH);
    // Ajuste mantendo 16:9 (faixas pretas no celular 20:9 ou 4:3). Em pé, o quadro fica no topo, na largura
    // toda, e a área de baixo é do controle virtual (plat_pad.c).
    extern int hnRetrato, hnSaidaW, hnSaidaH, hnPadAreaX, hnPadAreaY, hnPadAreaW, hnPadAreaH;
    hnRetrato = h > w; hnSaidaW = w; hnSaidaH = h;
    if (hnRetrato) { hnTelaW = w; hnTelaH = w * HN_H / HN_W; hnTelaX = 0; hnTelaY = 0; }
    else {
        if ((int64_t)w * HN_H > (int64_t)h * HN_W) { hnTelaH = h; hnTelaW = h * HN_W / HN_H; }
        else { hnTelaW = w; hnTelaH = w * HN_H / HN_W; }
        hnTelaX = (w - hnTelaW) / 2; hnTelaY = (h - hnTelaH) / 2;
    }
    hnPadAreaX = 0; hnPadAreaY = hnRetrato ? hnTelaH : h; hnPadAreaW = w; hnPadAreaH = hnRetrato ? h - hnTelaH : 0;
    // As coordenadas de toque chegam na escala da janela: converte a área para ela.
    if (w && hnJanelaW && w != hnJanelaW) {
        float k = (float)hnJanelaW / (float)w;
        hnTelaX = (int)(hnTelaX * k); hnTelaY = (int)(hnTelaY * k); hnTelaW = (int)(hnTelaW * k); hnTelaH = (int)(hnTelaH * k);
    }
    void* pixels; int pitch;
    bool camada, sup; SDL_Rect ret;
    pthread_mutex_lock(&hnTrocaTrava);
    camada = hnTrocaCamada; sup = hnTrocaSup; ret = hnTrocaRet;
    bool novo = hnNovo;
    int rw = hnTrocaRetW, rh = hnTrocaRetH;
    pthread_mutex_unlock(&hnTrocaTrava);
    if (rw > 0 && rh > 0) {
        // Quadro vertical (celular em pé): textura própria, ocupando a janela inteira, sem controle virtual.
        if (!hnTexturaRet || hnTexRetW != rw || hnTexRetH != rh) {
            if (hnTexturaRet) SDL_DestroyTexture(hnTexturaRet);
            hnTexturaRet = SDL_CreateTexture(hnRender, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, rw, rh);
            hnTexRetW = rw; hnTexRetH = rh; novo = true;
            hnPlatLog("quadro em pe: %dx%d (janela %dx%d)", rw, rh, w, h);
        }
        if (novo && hnTexturaRet && SDL_LockTexture(hnTexturaRet, NULL, &pixels, &pitch) == 0) {
            pthread_mutex_lock(&hnTrocaTrava);
            for (int y = 0; y < rh; y++) memcpy((uint8_t*)pixels + (size_t)y * pitch, hnTroca + (size_t)y * rw, (size_t)rw * 4);
            hnNovo = false; hnSujoY0 = HN_H; hnSujoY1 = 0; hnTotalFaixas = 0;
            pthread_cond_broadcast(&hnTrocaSinal);
            pthread_mutex_unlock(&hnTrocaTrava);
            SDL_UnlockTexture(hnTexturaRet);
        }
        hnPaisagemVelha = true;
        float k = fminf((float)w / rw, (float)h / rh);
        SDL_Rect dest = { 0, 0, (int)(rw * k), (int)(rh * k) };
        dest.x = (w - dest.w) / 2; dest.y = (h - dest.h) / 2;
        hnDestX = dest.x; hnDestY = dest.y; hnDestW = dest.w; hnDestH = dest.h;
        float kj = (w && hnJanelaW) ? (float)hnJanelaW / (float)w : 1.0f;
        hnTelaX = (int)(dest.x * kj); hnTelaY = (int)(dest.y * kj); hnTelaW = (int)(dest.w * kj); hnTelaH = (int)(dest.h * kj);
        hnQuadroAtualW = rw; hnQuadroAtualH = rh;
        { extern int hnPadAreaH; hnPadAreaH = 0; }
        SDL_SetRenderDrawColor(hnRender, 0, 0, 0, 255);
        SDL_RenderClear(hnRender);
        if (hnTexturaRet) { SDL_SetTextureBlendMode(hnTexturaRet, SDL_BLENDMODE_NONE); SDL_RenderCopy(hnRender, hnTexturaRet, NULL, &dest); }
        SDL_RenderPresent(hnRender);
        hnApresentados++;
        return;
    }
    hnQuadroAtualW = HN_W; hnQuadroAtualH = HN_H;
    if (hnPaisagemVelha && novo) { hnTexturaIniciada = false; hnPaisagemVelha = false; }   // reenvia o quadro deitado inteiro
    // Sem quadro novo, a textura já tem o último (evita reenviar 8 MB a cada vsync).
    bool toque = hnPlatPadToqueVisivel();
    bool completo = novo && (toque || hnToqueAntes || !hnTexturaIniciada);
    if (novo) hnToqueAntes = toque;
    if (novo && !completo) {
        // Só as linhas que mudaram desde o último envio (comparadas no flip): o envio do quadro inteiro
        // custava 50 a 180 ms por quadro na TV armv7; com o vídeo na GPU a interface quase não muda.
        uint64_t tTrava = hnPlatMicros();
        pthread_mutex_lock(&hnTrocaTrava);
        hnMedTravaUs += hnPlatMicros() - tTrava;
        camada = hnTrocaCamada; sup = hnTrocaSup; ret = hnTrocaRet;
        if (hnTotalFaixas) {
            uint64_t tEnvio = hnPlatMicros();
            for (int i = 0; i < hnTotalFaixas; i++) {
                HnFaixa* f = &hnFaixas[i];
                SDL_Rect r = { f->x0, f->y0, f->x1 - f->x0, f->y1 - f->y0 };
                SDL_UpdateTexture(hnTextura, &r, hnTroca + (size_t)f->y0 * HN_W + f->x0, HN_W * 4);
                hnMedLinhas += (uint64_t)(f->y1 - f->y0) * (uint64_t)(f->x1 - f->x0) / HN_W;
            }
            hnMedGlUs += hnPlatMicros() - tEnvio;
            hnMedQuadros++;
        }
        hnNovo = false; hnSujoY0 = HN_H; hnSujoY1 = 0; hnTotalFaixas = 0;
        pthread_cond_broadcast(&hnTrocaSinal);
        pthread_mutex_unlock(&hnTrocaTrava);
    }
    else if (completo && SDL_LockTexture(hnTextura, NULL, &pixels, &pitch) == 0) {
        hnTexturaIniciada = true; hnMedLinhas += HN_H;
        pthread_mutex_lock(&hnTrocaTrava);
        camada = hnTrocaCamada; sup = hnTrocaSup; ret = hnTrocaRet;
        if (pitch == HN_W * 4) memcpy(pixels, hnTroca, HN_W * HN_H * 4);
        else for (int y = 0; y < HN_H; y++) memcpy((uint8_t*)pixels + y * pitch, hnTroca + y * HN_W, HN_W * 4);
        hnNovo = false; hnSujoY0 = HN_H; hnSujoY1 = 0; hnTotalFaixas = 0;
        pthread_cond_broadcast(&hnTrocaSinal);
        pthread_mutex_unlock(&hnTrocaTrava);
        if (pitch == HN_W * 4) hnPlatPadDesenharToque((uint32_t*)pixels);
        SDL_UnlockTexture(hnTextura);
        hnMedQuadros++;
    }
    t1 = hnPlatMicros();
    // Alfa do quadro final: opaco, menos o buraco do vídeo quando a superfície do MediaCodec está atrás.
    SDL_SetRenderDrawColor(hnRender, 0, 0, 0, sup ? 0 : 255);
    SDL_RenderClear(hnRender);
    SDL_Rect destino = { (w - (hnTelaW * w / (hnJanelaW ? hnJanelaW : w))) / 2, 0, 0, 0 };
    if (hnRetrato) { destino.w = w; destino.h = w * HN_H / HN_W; destino.x = 0; destino.y = 0; }
    else {
        if ((int64_t)w * HN_H > (int64_t)h * HN_W) { destino.h = h; destino.w = h * HN_W / HN_H; }
        else { destino.w = w; destino.h = w * HN_H / HN_W; }
        destino.x = (w - destino.w) / 2; destino.y = (h - destino.h) / 2;
    }
    hnDestX = destino.x; hnDestY = destino.y; hnDestW = destino.w; hnDestH = destino.h;
    bool temYuv = !sup && camada && hnYuvAtualizarTextura();
    t2 = hnPlatMicros();
    SDL_Rect v = { destino.x + ret.x * destino.w / HN_W, destino.y + ret.y * destino.h / HN_H, ret.w * destino.w / HN_W, ret.h * destino.h / HN_H };
    if (sup) {
        if (v.x != hnSupEnviado.x || v.y != hnSupEnviado.y || v.w != hnSupEnviado.w || v.h != hnSupEnviado.h) {
            hnPlatVideoPosicionar(v.x, v.y, v.w, v.h);
            hnSupEnviado = v;
        }
        SDL_SetTextureBlendMode(hnTextura, SDL_BLENDMODE_BLEND);   // alfa final = alfa da interface
    }
    else if (temYuv) {
        SDL_RenderCopy(hnRender, hnYuvTextura, NULL, &v);
        SDL_SetTextureBlendMode(hnTextura, SDL_BLENDMODE_BLEND);
    }
    else {
        // Copia a cor e mantém o alfa 255 do fundo (a tela do SDL é translúcida por causa do vídeo).
        static SDL_BlendMode opaco = SDL_BLENDMODE_INVALID;
        if (opaco == SDL_BLENDMODE_INVALID)
            opaco = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ZERO, SDL_BLENDOPERATION_ADD,
                                               SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD);
        if (SDL_SetTextureBlendMode(hnTextura, opaco) != 0) SDL_SetTextureBlendMode(hnTextura, SDL_BLENDMODE_NONE);
    }
    SDL_RenderCopy(hnRender, hnTextura, NULL, &destino);
    { extern void hnPlatPadDesenharRetrato(SDL_Renderer* r); hnPlatPadDesenharRetrato(hnRender); }   // em pé: controle embaixo
    SDL_RenderPresent(hnRender);   // com vsync, segura a thread principal no ritmo da tela
    hnApresentados++;
    t3 = hnPlatMicros();
    hnMedApres++; hnMedCopiaUs += t1 - t0; hnMedYuvUs += t2 - t1; hnMedPresentUs += t3 - t2;
    if (!hnMedInicio) hnMedInicio = t3;
    if (t3 - hnMedInicio >= 5000000 && !hnPlatDiag) { hnMedInicio = t3; hnMedLinhas = hnMedTravaUs = hnMedGlUs = hnMedFlipUs = hnMedFlips = 0; hnMedQuadros = hnMedApres = hnMedCopiaUs = hnMedYuvUs = hnMedPresentUs = 0; }
    if (t3 - hnMedInicio >= 5000000) {
        if (hnMedQuadros) hnPlatLog("apresentacao 5s: %llu vsyncs, %llu envios (%llu linhas inteiras cada) | envio %.1f ms (trava %.1f, gl %.1f) | yuv %.1f ms | desenho+present %.1f ms | flip do app %.1f ms",
            (unsigned long long)hnMedApres, (unsigned long long)hnMedQuadros, (unsigned long long)(hnMedLinhas / hnMedQuadros), hnMedCopiaUs / 1000.0 / hnMedQuadros, hnMedTravaUs / 1000.0 / hnMedQuadros, hnMedGlUs / 1000.0 / hnMedQuadros,
            hnMedYuvUs / 1000.0 / hnMedApres, hnMedPresentUs / 1000.0 / hnMedApres, hnMedFlips ? hnMedFlipUs / 1000.0 / hnMedFlips : 0.0);
        hnMedInicio = t3; hnMedLinhas = hnMedTravaUs = hnMedGlUs = hnMedFlipUs = hnMedFlips = 0; hnMedQuadros = hnMedApres = hnMedCopiaUs = hnMedYuvUs = hnMedPresentUs = 0;
    }
}

void hnPlatVideoFim(void) {
    if (hnYuvTextura) SDL_DestroyTexture(hnYuvTextura);
    hnYuvTextura = NULL;
    if (hnTextura) SDL_DestroyTexture(hnTextura);
    if (hnRender) SDL_DestroyRenderer(hnRender);
    if (hnJanela) SDL_DestroyWindow(hnJanela);
    hnTextura = NULL; hnRender = NULL; hnJanela = NULL;
}

// ---------------------------------------------------------------- API do PS4
int sceVideoOutOpen(int usuario, int bus, int indice, const void* param) { (void)usuario; (void)bus; (void)indice; (void)param; return 1; }
int sceVideoOutClose(int h) { (void)h; return 0; }
void sceVideoOutSetBufferAttribute(void* attr, unsigned int fmt, unsigned int modo, unsigned int aspecto, unsigned int w, unsigned int h, unsigned int pitch) {
    (void)fmt; (void)modo; (void)aspecto; (void)w; (void)h; (void)pitch;
    if (attr) memset(attr, 0, 40);
}
int sceVideoOutRegisterBuffers(int h, int inicio, void* const* buffers, int n, const void* attr) {
    (void)h; (void)attr;
    for (int i = 0; i < n && inicio + i < HN_MAX_BUFFERS; i++) hnBuffers[inicio + i] = (uint32_t*)buffers[i];
    return 0;
}
int sceVideoOutUnregisterBuffers(int h, int grupo) { (void)h; (void)grupo; return 0; }
int sceVideoOutSetFlipRate(int h, int taxa) { (void)h; (void)taxa; return 0; }
// Flip: copia o buffer e espera a apresentação do anterior (ritmo do vsync, como no PS4).
int sceVideoOutSubmitFlip(int h, int indice, unsigned int modo, int64_t arg) {
    (void)h; (void)modo; (void)arg;
    if (indice < 0 || indice >= HN_MAX_BUFFERS || !hnBuffers[indice] || !hnTroca) return -1;
    pthread_mutex_lock(&hnTrocaTrava);
    uint64_t limite = hnPlatMicros() + 50000;
    while (hnNovo && hnPlatMicros() < limite) {
        struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_nsec += 5000000; if (ts.tv_nsec >= 1000000000) { ts.tv_sec++; ts.tv_nsec -= 1000000000; }
        pthread_cond_timedwait(&hnTrocaSinal, &hnTrocaTrava, &ts);
    }
    uint64_t tFlip = hnPlatMicros();
    {
        const uint32_t* origem = hnBuffers[indice];
        for (int y = 0; y < HN_H; y++) {
            const uint32_t* o = origem + (size_t)y * HN_W; uint32_t* d = hnTroca + (size_t)y * HN_W;
            if (memcmp(d, o, HN_W * 4) == 0) continue;
            int x0 = 0, x1 = HN_W;
            while (x0 < HN_W && d[x0] == o[x0]) x0++;
            while (x1 > x0 && d[x1 - 1] == o[x1 - 1]) x1--;
            memcpy(d + x0, o + x0, (size_t)(x1 - x0) * 4);
            hnFaixaMarcar(y, x0, x1);
        }
    }
    hnMedFlipUs += hnPlatMicros() - tFlip; hnMedFlips++;
    hnTrocaCamada = hnBufCamada[indice]; hnTrocaSup = hnBufSup[indice]; hnTrocaRet = hnBufRet[indice];
    hnTrocaRetW = hnPedidoRetW; hnTrocaRetH = hnPedidoRetH;
    hnNovo = true;
    pthread_mutex_unlock(&hnTrocaTrava);
    return 0;
}
int sceVideoOutIsFlipPending(int h) { (void)h; return hnNovo ? 1 : 0; }
int sceVideoOutGetFlipStatus(int h, void* status) { (void)h; if (status) memset(status, 0, 40); return 0; }
int sceVideoOutGetResolutionStatus(int h, void* status) {
    (void)h;
    if (status) { memset(status, 0, 32); ((uint32_t*)status)[0] = HN_W; ((uint32_t*)status)[1] = HN_H; }
    return 0;
}
int sceVideoOutWaitVblank(int h) { (void)h; uint64_t n = hnApresentados, limite = hnPlatMicros() + 40000; while (hnApresentados == n && hnPlatMicros() < limite) SDL_Delay(1); return 0; }
