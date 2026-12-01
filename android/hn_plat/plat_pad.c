// hn_plat: controle (scePad*). Junta numa única entrada do PS4:
//  - gamepads (SDL GameController: DualShock/DualSense, Xbox, genéricos Bluetooth);
//  - controle remoto da Android TV e teclado físico (setas, OK/Enter, Voltar, Menu, mídia);
//  - controle virtual na tela (celular): aparece ao tocar e some quando um gamepad/remoto é usado.
// Os eventos são lidos na thread principal (hnPlatEventos); scePadReadState só copia o estado.
#include "hn_plat.h"
#include <SDL.h>
#include <string.h>
#include <math.h>
#include <pthread.h>

#define B_L3 0x0002
#define B_R3 0x0004
#define B_OPTIONS 0x0008
#define B_UP 0x0010
#define B_RIGHT 0x0020
#define B_DOWN 0x0040
#define B_LEFT 0x0080
#define B_L2 0x0100
#define B_R2 0x0200
#define B_L1 0x0400
#define B_R1 0x0800
#define B_TRIANGLE 0x1000
#define B_CIRCLE 0x2000
#define B_CROSS 0x4000
#define B_SQUARE 0x8000
#define B_TOUCHPAD 0x100000

typedef struct {   // mesma disposição do OrbisPadData
    uint32_t buttons; uint8_t lx, ly, rx, ry; uint8_t l2, r2; uint16_t padding;
    float quat[4]; float vel[3]; float acell[3];
    uint8_t fingers; uint8_t pad1[3]; uint32_t pad2;
    struct { uint16_t x, y; uint8_t finger; uint8_t pad[3]; } touch[2];
    uint8_t connected; uint64_t timestamp; uint8_t ext[16]; uint8_t count; uint8_t unknown[15];
} HnPadData;

static pthread_mutex_t hnPadTrava = PTHREAD_MUTEX_INITIALIZER;
static uint32_t hnBotGamepad = 0, hnBotTeclas = 0, hnBotToque = 0;
static uint8_t hnLx = 128, hnLy = 128, hnRx = 128, hnRy = 128, hnL2 = 0, hnR2 = 0;
static volatile bool hnSair = false;
static uint64_t hnUltimoToqueUs = 0, hnUltimoFisicoUs = 0;
static SDL_GameController* hnControles[4];

// Toque mínimo: o remoto da TV (e o "input keyevent" do adb) manda descer e subir quase juntos, no mesmo
// lote de eventos; o app lê o controle uma vez por quadro e nunca veria o botão. Cada aperto de tecla ou
// botão fica visível por pelo menos HN_TOQUE_MIN_US, mesmo se soltar antes, e também até o app ler o controle
// HN_TOQUE_MIN_LEITURAS vezes: numa tela pesada (previsão do tempo) um quadro passa de 70 ms e o toque se perdia.
#define HN_TOQUE_MIN_US 70000
#define HN_TOQUE_MIN_LEITURAS 2
static uint64_t hnApertoUs[32], hnSoltarAteUs[32];
static int hnLeiturasDesde[32];
static uint32_t hnSegurados = 0;   // botões soltos cedo, ainda visíveis até hnSoltarAteUs
static void hnApertou(uint32_t b) {
    uint64_t agora = hnPlatMicros();
    for (int i = 0; i < 32; i++) if (b & (1u << i)) { hnApertoUs[i] = agora; hnLeiturasDesde[i] = 0; hnSegurados &= ~(1u << i); }
}
static void hnSoltou(uint32_t b) {
    uint64_t agora = hnPlatMicros();
    for (int i = 0; i < 32; i++) if ((b & (1u << i)) && (agora - hnApertoUs[i] < HN_TOQUE_MIN_US || hnLeiturasDesde[i] < HN_TOQUE_MIN_LEITURAS)) {
        hnSoltarAteUs[i] = hnApertoUs[i] + HN_TOQUE_MIN_US; hnSegurados |= 1u << i;
    }
}
// Chamada uma vez por leitura do controle (scePadReadState).
static uint32_t hnSeguradosAgora(void) {
    for (int i = 0; i < 32; i++) if (hnLeiturasDesde[i] < 100) hnLeiturasDesde[i]++;
    if (!hnSegurados) return 0;
    uint64_t agora = hnPlatMicros();
    uint32_t visiveis = hnSegurados;
    for (int i = 0; i < 32; i++) if ((hnSegurados & (1u << i)) && agora >= hnSoltarAteUs[i] && hnLeiturasDesde[i] >= HN_TOQUE_MIN_LEITURAS) hnSegurados &= ~(1u << i);
    return visiveis;
}

// Área do quadro 1920x1080 dentro da janela (calculada pelo plat_video.c).
extern int hnTelaX, hnTelaY, hnTelaW, hnTelaH, hnJanelaW, hnJanelaH;

// ---------------------------------------------------------------- controle virtual (coordenadas do quadro)
typedef struct { int x, y, r; uint32_t botao; const char* rotulo; } HnBotaoToque;
static const HnBotaoToque hnBotoesToque[] = {
    { 1700, 820, 70, B_CROSS, "X" }, { 1830, 690, 70, B_CIRCLE, "O" }, { 1570, 690, 70, B_SQUARE, "[]" }, { 1700, 560, 70, B_TRIANGLE, "/\\" },
    { 140, 300, 60, B_L1, "L1" }, { 140, 160, 60, B_L2, "L2" }, { 1780, 300, 60, B_R1, "R1" }, { 1780, 160, 60, B_R2, "R2" },
    { 960, 1000, 50, B_OPTIONS, "OPT" }, { 820, 1000, 50, B_TOUCHPAD, "TP" },
};
#define HN_TOTAL_TOQUE ((int)(sizeof(hnBotoesToque) / sizeof(hnBotoesToque[0])))
static const int hnDpadX = 260, hnDpadY = 760, hnDpadR = 200;
#define HN_DEDOS 10
// alvo: 0 gesto no quadro do app (toque/arrasto), 1 controle virtual, 2 consumido (botão de ligar o controle)
static struct { SDL_FingerID id; bool ativo; float x, y; int alvo; float x0, y0, ux, uy, acX, acY; int eixo; bool moveu; uint64_t t0; } hnDedos[HN_DEDOS];

// Celular em pé (plat_video.c): o quadro fica no topo e o controle virtual na área de baixo (pixels de saída).
int hnRetrato = 0, hnSaidaW = 1920, hnSaidaH = 1080, hnPadAreaX = 0, hnPadAreaY = 0, hnPadAreaW = 0, hnPadAreaH = 0;
static bool hnPadLigado = false;                 // deitado: o controle virtual aparece pelo botão do canto
static const int hnBotLigarX = 1868, hnBotLigarY = 130, hnBotLigarR = 42;
// Gestos para o app: toques (coordenadas do quadro) e passos de arrasto.
static int hnTapX = -1, hnTapY = -1, hnRolarY = 0, hnRolarX = 0;

static bool hnToqueRecente(void) { return hnUltimoToqueUs && (!hnUltimoFisicoUs || hnUltimoToqueUs > hnUltimoFisicoUs); }
// Deitado, o controle virtual (desenhado no quadro) só aparece quando ligado.
static bool hnVirtualVisivel(void) { return !hnRetrato && hnPadLigado && hnToqueRecente(); }
extern int hnQuadroAtualW, hnQuadroAtualH;   // 1920x1080, ou o quadro vertical do celular em pé
static void hnParaQuadro(float nx, float ny, float* px, float* py) {
    *px = (nx * hnJanelaW - hnTelaX) * (float)hnQuadroAtualW / (hnTelaW > 0 ? hnTelaW : 1);
    *py = (ny * hnJanelaH - hnTelaY) * (float)hnQuadroAtualH / (hnTelaH > 0 ? hnTelaH : 1);
}

// ---- controle em pé: posições relativas à área de baixo (W x H em pixels de saída)
typedef struct { float u, v; int tipo; uint32_t botao; } HnBotRetrato;   // tipo: 0 face, 1 ombro, 2 meio
static const HnBotRetrato hnBotRetrato[] = {
    { 0.10f, 0.10f, 1, B_L2 }, { 0.26f, 0.10f, 1, B_L1 }, { 0.74f, 0.10f, 1, B_R1 }, { 0.90f, 0.10f, 1, B_R2 },
    { 0.42f, 0.90f, 2, B_TOUCHPAD }, { 0.58f, 0.90f, 2, B_OPTIONS },
};
#define HN_TOTAL_RETRATO ((int)(sizeof(hnBotRetrato) / sizeof(hnBotRetrato[0])))
static void hnRetratoGeo(float* dx, float* dy, float* dr, float* fx, float* fy, float* fd, float* fr, float* sr) {
    float W = (float)hnPadAreaW, H = (float)hnPadAreaH;
    float R = fminf(0.2f * W, 0.33f * H);
    *dx = hnPadAreaX + 0.26f * W; *dy = hnPadAreaY + 0.55f * H; *dr = R;
    *fx = hnPadAreaX + 0.74f * W; *fy = hnPadAreaY + 0.55f * H; *fd = R * 0.64f; *fr = R * 0.36f;
    *sr = fminf(0.065f * W, 0.085f * H);
}
static uint32_t hnRetratoBotao(float px, float py) {   // px, py em pixels de saída
    float dx, dy, dr, fx, fy, fd, fr, sr; hnRetratoGeo(&dx, &dy, &dr, &fx, &fy, &fd, &fr, &sr);
    uint32_t b = 0;
    float ex = px - dx, ey = py - dy, d = sqrtf(ex * ex + ey * ey);
    if (d < dr * 1.15f && d > dr * 0.15f) {
        float ang = atan2f(ey, ex) * 180.0f / 3.14159265f;
        if (ang > -67.5f && ang < 67.5f) b |= B_RIGHT;
        if (ang > 22.5f && ang < 157.5f) b |= B_DOWN;
        if (ang > 112.5f || ang < -112.5f) b |= B_LEFT;
        if (ang > -157.5f && ang < -22.5f) b |= B_UP;
        return b;
    }
    const float face[4][3] = { { 0, -1, B_TRIANGLE }, { 0, 1, B_CROSS }, { -1, 0, B_SQUARE }, { 1, 0, B_CIRCLE } };
    for (int k = 0; k < 4; k++) {
        float bx = fx + face[k][0] * fd, by = fy + face[k][1] * fd;
        if ((px - bx) * (px - bx) + (py - by) * (py - by) < (fr * 1.3f) * (fr * 1.3f)) b |= (uint32_t)face[k][2];
    }
    for (int k = 0; k < HN_TOTAL_RETRATO; k++) {
        float bx = hnPadAreaX + hnBotRetrato[k].u * hnPadAreaW, by = hnPadAreaY + hnBotRetrato[k].v * hnPadAreaH;
        if ((px - bx) * (px - bx) + (py - by) * (py - by) < (sr * 1.4f) * (sr * 1.4f)) b |= hnBotRetrato[k].botao;
    }
    return b;
}
static uint32_t hnPaisagemBotao(float px, float py) {   // px, py no quadro 1920x1080
    uint32_t b = 0;
    float dx = px - hnDpadX, dy = py - hnDpadY, d = sqrtf(dx * dx + dy * dy);
    if (d < hnDpadR && d > 30) {
        float ang = atan2f(dy, dx) * 180.0f / 3.14159265f;   // 0 = direita, 90 = baixo
        if (ang > -67.5f && ang < 67.5f) b |= B_RIGHT;
        if (ang > 22.5f && ang < 157.5f) b |= B_DOWN;
        if (ang > 112.5f || ang < -112.5f) b |= B_LEFT;
        if (ang > -157.5f && ang < -22.5f) b |= B_UP;
        return b;
    }
    for (int k = 0; k < HN_TOTAL_TOQUE; k++) {
        float ex = px - hnBotoesToque[k].x, ey = py - hnBotoesToque[k].y;
        if (ex * ex + ey * ey < (hnBotoesToque[k].r + 20) * (hnBotoesToque[k].r + 20)) b |= hnBotoesToque[k].botao;
    }
    return b;
}
static void hnRecalcularToque(void) {
    uint32_t b = 0;
    for (int i = 0; i < HN_DEDOS; i++) {
        if (!hnDedos[i].ativo || hnDedos[i].alvo != 1) continue;
        if (hnRetrato && hnPadAreaH > 0) b |= hnRetratoBotao(hnDedos[i].x * hnSaidaW, hnDedos[i].y * hnSaidaH);
        else if (hnRetrato) continue;
        else { float px, py; hnParaQuadro(hnDedos[i].x, hnDedos[i].y, &px, &py); b |= hnPaisagemBotao(px, py); }
    }
    uint32_t novos = b & ~hnBotToque, soltos = hnBotToque & ~b;
    if (novos) hnApertou(novos);
    if (soltos) hnSoltou(soltos);
    hnBotToque = b;
}
// Dedo novo: decide se é controle virtual ou gesto no app.
static int hnAlvoDoDedo(float nx, float ny) {
    if (hnRetrato) return hnPadAreaH > 0 && ny * hnSaidaH >= hnPadAreaY ? 1 : 0;
    float px, py; hnParaQuadro(nx, ny, &px, &py);
    float ex = px - hnBotLigarX, ey = py - hnBotLigarY;
    if (ex * ex + ey * ey < (hnBotLigarR + 18) * (hnBotLigarR + 18)) { hnPadLigado = !hnPadLigado; return 2; }
    if (hnPadLigado && hnPaisagemBotao(px, py)) return 1;
    return 0;
}
// Gesto: arrasto vira passos de Cima/Baixo (ou Esquerda/Direita) e toque curto parado vira toque no item.
#define HN_PASSO_ARRASTO 95.0f
static void hnGestoMover(int i) {
    float px, py; hnParaQuadro(hnDedos[i].x, hnDedos[i].y, &px, &py);
    float tx = px - hnDedos[i].x0, ty = py - hnDedos[i].y0;
    if (!hnDedos[i].moveu && tx * tx + ty * ty > 28.0f * 28.0f) { hnDedos[i].moveu = true; hnDedos[i].eixo = fabsf(ty) >= fabsf(tx) ? 1 : 0; }
    if (hnDedos[i].moveu) {
        if (hnDedos[i].eixo == 1) {
            hnDedos[i].acY += py - hnDedos[i].uy;
            while (hnDedos[i].acY <= -HN_PASSO_ARRASTO) { hnRolarY++; hnDedos[i].acY += HN_PASSO_ARRASTO; }   // dedo sobe: lista desce
            while (hnDedos[i].acY >= HN_PASSO_ARRASTO) { hnRolarY--; hnDedos[i].acY -= HN_PASSO_ARRASTO; }
        }
        else {
            hnDedos[i].acX += px - hnDedos[i].ux;
            while (hnDedos[i].acX <= -1.3f * HN_PASSO_ARRASTO) { hnRolarX++; hnDedos[i].acX += 1.3f * HN_PASSO_ARRASTO; }
            while (hnDedos[i].acX >= 1.3f * HN_PASSO_ARRASTO) { hnRolarX--; hnDedos[i].acX -= 1.3f * HN_PASSO_ARRASTO; }
        }
    }
    hnDedos[i].ux = px; hnDedos[i].uy = py;
}
bool hnPlatToqueTap(int* x, int* y) {
    pthread_mutex_lock(&hnPadTrava);
    bool tem = hnTapX >= 0;
    if (tem) { *x = hnTapX; *y = hnTapY; hnTapX = hnTapY = -1; }
    pthread_mutex_unlock(&hnPadTrava);
    return tem;
}
// Um passo de cada vez: >0 para baixo/direita, <0 para cima/esquerda.
int hnPlatToqueRolar(int* horizontal) {
    pthread_mutex_lock(&hnPadTrava);
    int r = 0; *horizontal = 0;
    if (hnRolarY) { r = hnRolarY > 0 ? 1 : -1; hnRolarY -= r; }
    else if (hnRolarX) { r = hnRolarX > 0 ? -1 : 1; hnRolarX += r; *horizontal = 1; }   // dedo para a esquerda: próximo
    pthread_mutex_unlock(&hnPadTrava);
    return r;
}
// O app aperta um botão (toque num item vira X): visível nas próximas leituras do controle.
void hnPlatPadInjetar(uint32_t b) {
    pthread_mutex_lock(&hnPadTrava);
    hnApertou(b); hnSoltou(b);
    pthread_mutex_unlock(&hnPadTrava);
}
bool hnPlatToqueAtivo(void) { return hnToqueRecente(); }
// O botão já foi solto (o app viu o aperto e a soltura): dá para injetar o próximo passo de arrasto.
bool hnPlatPadLivre(uint32_t b) {
    pthread_mutex_lock(&hnPadTrava);
    bool livre = !(hnSegurados & b) && !(hnBotToque & b) && !(hnBotTeclas & b) && !(hnBotGamepad & b);
    pthread_mutex_unlock(&hnPadTrava);
    return livre;
}

static void hnCirculo(uint32_t* q, int cx, int cy, int r, uint32_t cor, bool cheio) {
    for (int y = cy - r; y <= cy + r; y++) {
        if (y < 0 || y >= 1080) continue;
        for (int x = cx - r; x <= cx + r; x++) {
            if (x < 0 || x >= 1920) continue;
            int d2 = (x - cx) * (x - cx) + (y - cy) * (y - cy);
            if (d2 > r * r || (!cheio && d2 < (r - 4) * (r - 4))) continue;
            uint32_t* p = &q[y * 1920 + x];
            uint32_t a = cor >> 24, ia = 255 - a;
            uint32_t rr = (((*p >> 16) & 255) * ia + ((cor >> 16) & 255) * a) / 255, gg = (((*p >> 8) & 255) * ia + ((cor >> 8) & 255) * a) / 255, bb = ((*p & 255) * ia + (cor & 255) * a) / 255;
            *p = 0xFF000000u | (rr << 16) | (gg << 8) | bb;
        }
    }
}
// Deitado: o quadro leva o botão de ligar o controle (e o controle, se ligado) por cima.
bool hnPlatPadToqueVisivel(void) { return !hnRetrato && hnToqueRecente(); }
// Desenha o controle virtual sobre o quadro (chamado pelo plat_video.c na cópia que vai à tela).
void hnPlatPadDesenharToque(uint32_t* q) {
    if (hnRetrato || !hnToqueRecente() || !q) return;
    // Botão de ligar/desligar o controle virtual (três pontos de um controle).
    hnCirculo(q, hnBotLigarX, hnBotLigarY, hnBotLigarR, hnPadLigado ? 0xC000AAFF : 0x70FFFFFF, true);
    for (int k = -1; k <= 1; k++) hnCirculo(q, hnBotLigarX + k * 18, hnBotLigarY, 6, 0xFF101418, true);
    if (!hnPadLigado) return;
    uint32_t b = hnBotToque;
    hnCirculo(q, hnDpadX, hnDpadY, hnDpadR, 0x40FFFFFF, true);
    hnCirculo(q, hnDpadX, hnDpadY, hnDpadR, 0x80FFFFFF, false);
    const int seta[4][3] = { { 0, -130, B_UP }, { 0, 130, B_DOWN }, { -130, 0, B_LEFT }, { 130, 0, B_RIGHT } };
    for (int i = 0; i < 4; i++) hnCirculo(q, hnDpadX + seta[i][0], hnDpadY + seta[i][1], 42, (b & (uint32_t)seta[i][2]) ? 0xC000AAFF : 0x60FFFFFF, true);
    for (int k = 0; k < HN_TOTAL_TOQUE; k++)
        hnCirculo(q, hnBotoesToque[k].x, hnBotoesToque[k].y, hnBotoesToque[k].r, (b & hnBotoesToque[k].botao) ? 0xC000AAFF : 0x50FFFFFF, true);
}

// ---- controle em pé, desenhado pelo SDL na área de baixo da janela
static void hnSdlCirculo(SDL_Renderer* r, float cx, float cy, float raio, SDL_Color c) {
    SDL_Vertex v[34]; int ind[96]; int n = 0;
    v[0].position.x = cx; v[0].position.y = cy; v[0].color = c; v[0].tex_coord.x = v[0].tex_coord.y = 0;
    for (int i = 0; i <= 31; i++) {
        float a = (float)i * 6.2831853f / 31.0f;
        v[i + 1].position.x = cx + cosf(a) * raio; v[i + 1].position.y = cy + sinf(a) * raio; v[i + 1].color = c; v[i + 1].tex_coord.x = v[i + 1].tex_coord.y = 0;
    }
    for (int i = 1; i <= 31; i++) { ind[n++] = 0; ind[n++] = i; ind[n++] = i + 1; }
    SDL_RenderGeometry(r, NULL, v, 33, ind, n);
}
static void hnSdlLinha(SDL_Renderer* r, float x0, float y0, float x1, float y1, float esp, SDL_Color c) {
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy); if (l < 1) return;
    float nx = -dy / l, ny = dx / l;
    for (float k = -esp / 2; k <= esp / 2; k += 1.0f) SDL_RenderDrawLineF(r, x0 + nx * k, y0 + ny * k, x1 + nx * k, y1 + ny * k);
}
void hnPlatPadDesenharRetrato(SDL_Renderer* r) {
    if (!hnRetrato || hnPadAreaH <= 0) return;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, 16, 20, 24, 255);
    SDL_Rect fundo = { hnPadAreaX, hnPadAreaY, hnPadAreaW, hnPadAreaH }; SDL_RenderFillRect(r, &fundo);
    float dx, dy, dr, fx, fy, fd, fr, sr; hnRetratoGeo(&dx, &dy, &dr, &fx, &fy, &fd, &fr, &sr);
    uint32_t b = hnBotToque;
    SDL_Color base = { 52, 58, 68, 255 }, aceso = { 0, 140, 230, 255 }, branco = { 230, 235, 240, 255 };
    // Direcional
    hnSdlCirculo(r, dx, dy, dr, (SDL_Color){ 36, 41, 49, 255 });
    const float seta[4][3] = { { 0, -1, B_UP }, { 0, 1, B_DOWN }, { -1, 0, B_LEFT }, { 1, 0, B_RIGHT } };
    for (int k = 0; k < 4; k++) {
        float bx = dx + seta[k][0] * dr * 0.62f, by = dy + seta[k][1] * dr * 0.62f, t = dr * 0.17f;
        hnSdlCirculo(r, bx, by, dr * 0.3f, (b & (uint32_t)seta[k][2]) ? aceso : base);
        // seta: triângulo apontando para fora
        float px = seta[k][0], py = seta[k][1];
        hnSdlLinha(r, bx + px * t, by + py * t, bx - px * t + py * t, by - py * t - px * t, 4, branco);
        hnSdlLinha(r, bx + px * t, by + py * t, bx - px * t - py * t, by - py * t + px * t, 4, branco);
    }
    // Botões de ação com os símbolos do PS4
    const float face[4][3] = { { 0, -1, B_TRIANGLE }, { 0, 1, B_CROSS }, { -1, 0, B_SQUARE }, { 1, 0, B_CIRCLE } };
    SDL_Color cores[4] = { { 64, 214, 150, 255 }, { 110, 160, 255, 255 }, { 240, 140, 210, 255 }, { 255, 95, 95, 255 } };
    for (int k = 0; k < 4; k++) {
        float bx = fx + face[k][0] * fd, by = fy + face[k][1] * fd, s = fr * 0.45f;
        hnSdlCirculo(r, bx, by, fr, (b & (uint32_t)face[k][2]) ? aceso : base);
        SDL_Color c = cores[k];
        if (face[k][2] == B_TRIANGLE) { hnSdlLinha(r, bx, by - s, bx - s, by + s * 0.7f, 4, c); hnSdlLinha(r, bx, by - s, bx + s, by + s * 0.7f, 4, c); hnSdlLinha(r, bx - s, by + s * 0.7f, bx + s, by + s * 0.7f, 4, c); }
        else if (face[k][2] == B_CROSS) { hnSdlLinha(r, bx - s, by - s, bx + s, by + s, 5, c); hnSdlLinha(r, bx - s, by + s, bx + s, by - s, 5, c); }
        else if (face[k][2] == B_SQUARE) { hnSdlLinha(r, bx - s, by - s, bx + s, by - s, 4, c); hnSdlLinha(r, bx + s, by - s, bx + s, by + s, 4, c); hnSdlLinha(r, bx + s, by + s, bx - s, by + s, 4, c); hnSdlLinha(r, bx - s, by + s, bx - s, by - s, 4, c); }
        else { hnSdlCirculo(r, bx, by, s * 1.05f, c); hnSdlCirculo(r, bx, by, s * 0.72f, (b & B_CIRCLE) ? aceso : base); }
    }
    // Ombros (L2 L1 ... R1 R2), Touchpad e Options
    for (int k = 0; k < HN_TOTAL_RETRATO; k++) {
        float bx = hnPadAreaX + hnBotRetrato[k].u * hnPadAreaW, by = hnPadAreaY + hnBotRetrato[k].v * hnPadAreaH;
        hnSdlCirculo(r, bx, by, sr, (b & hnBotRetrato[k].botao) ? aceso : base);
        float s = sr * 0.45f; uint32_t bt = hnBotRetrato[k].botao;
        if (bt == B_L1 || bt == B_R1) hnSdlLinha(r, bx - s, by, bx + s, by, 5, branco);                       // um traço = 1
        else if (bt == B_L2 || bt == B_R2) { hnSdlLinha(r, bx - s, by - s * 0.4f, bx + s, by - s * 0.4f, 5, branco); hnSdlLinha(r, bx - s, by + s * 0.4f, bx + s, by + s * 0.4f, 5, branco); }   // dois = 2
        else if (bt == B_OPTIONS) for (int j = -1; j <= 1; j++) hnSdlLinha(r, bx - s, by + j * s * 0.55f, bx + s, by + j * s * 0.55f, 3, branco);
        else { hnSdlLinha(r, bx - s, by - s * 0.6f, bx + s, by - s * 0.6f, 3, branco); hnSdlLinha(r, bx - s, by + s * 0.6f, bx + s, by + s * 0.6f, 3, branco);
               hnSdlLinha(r, bx - s, by - s * 0.6f, bx - s, by + s * 0.6f, 3, branco); hnSdlLinha(r, bx + s, by - s * 0.6f, bx + s, by + s * 0.6f, 3, branco); }
    }
}

// ---------------------------------------------------------------- eventos
static uint32_t hnBotaoGamepad(int b) {
    switch (b) {
    case SDL_CONTROLLER_BUTTON_A: return B_CROSS;
    case SDL_CONTROLLER_BUTTON_B: return B_CIRCLE;
    case SDL_CONTROLLER_BUTTON_X: return B_SQUARE;
    case SDL_CONTROLLER_BUTTON_Y: return B_TRIANGLE;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return B_L1;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return B_R1;
    case SDL_CONTROLLER_BUTTON_LEFTSTICK: return B_L3;
    case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return B_R3;
    case SDL_CONTROLLER_BUTTON_START: return B_OPTIONS;
    case SDL_CONTROLLER_BUTTON_BACK: case SDL_CONTROLLER_BUTTON_TOUCHPAD: return B_TOUCHPAD;
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return B_UP;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return B_DOWN;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return B_LEFT;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return B_RIGHT;
    default: return 0;
    }
}
// Piano com teclado físico: cada tecla é uma nota fixa, do Lá0 (MIDI 21) ao Dó8 (MIDI 108), 88 teclas.
// Ordem do grave para o agudo: teclado numérico, bloco de navegação e espaço, fileira de baixo (Z),
// do meio (Caps a Enter), de cima (Tab a \), dos números (` a Backspace), F1-F12, Scroll Lock e Pause.
// Setas e Esc ficam de fora: são o direcional do remoto da TV e a saída do piano.
#define HN_NOTAS 88
static const struct { SDL_Scancode s; const char* rotulo; } hnNotaTecla[HN_NOTAS] = {
    { SDL_SCANCODE_KP_0, "0" }, { SDL_SCANCODE_KP_PERIOD, "." }, { SDL_SCANCODE_KP_ENTER, "En" }, { SDL_SCANCODE_KP_1, "1" },
    { SDL_SCANCODE_KP_2, "2" }, { SDL_SCANCODE_KP_3, "3" }, { SDL_SCANCODE_KP_4, "4" }, { SDL_SCANCODE_KP_5, "5" },
    { SDL_SCANCODE_KP_6, "6" }, { SDL_SCANCODE_KP_PLUS, "+" }, { SDL_SCANCODE_KP_7, "7" }, { SDL_SCANCODE_KP_8, "8" },
    { SDL_SCANCODE_KP_9, "9" }, { SDL_SCANCODE_KP_MINUS, "-" }, { SDL_SCANCODE_KP_DIVIDE, "/" }, { SDL_SCANCODE_KP_MULTIPLY, "*" },
    { SDL_SCANCODE_SPACE, "Esp" }, { SDL_SCANCODE_DELETE, "Del" }, { SDL_SCANCODE_END, "End" }, { SDL_SCANCODE_PAGEDOWN, "PgD" },
    { SDL_SCANCODE_INSERT, "Ins" }, { SDL_SCANCODE_HOME, "Hom" }, { SDL_SCANCODE_PAGEUP, "PgU" },
    { SDL_SCANCODE_Z, "Z" }, { SDL_SCANCODE_X, "X" }, { SDL_SCANCODE_C, "C" }, { SDL_SCANCODE_V, "V" }, { SDL_SCANCODE_B, "B" },
    { SDL_SCANCODE_N, "N" }, { SDL_SCANCODE_M, "M" }, { SDL_SCANCODE_COMMA, "," }, { SDL_SCANCODE_PERIOD, "." }, { SDL_SCANCODE_SLASH, "/" },
    { SDL_SCANCODE_CAPSLOCK, "Cap" }, { SDL_SCANCODE_A, "A" }, { SDL_SCANCODE_S, "S" }, { SDL_SCANCODE_D, "D" }, { SDL_SCANCODE_F, "F" },
    { SDL_SCANCODE_G, "G" }, { SDL_SCANCODE_H, "H" }, { SDL_SCANCODE_J, "J" }, { SDL_SCANCODE_K, "K" }, { SDL_SCANCODE_L, "L" },
    { SDL_SCANCODE_SEMICOLON, ";" }, { SDL_SCANCODE_APOSTROPHE, "'" }, { SDL_SCANCODE_RETURN, "Ent" },
    { SDL_SCANCODE_TAB, "Tab" }, { SDL_SCANCODE_Q, "Q" }, { SDL_SCANCODE_W, "W" }, { SDL_SCANCODE_E, "E" }, { SDL_SCANCODE_R, "R" },
    { SDL_SCANCODE_T, "T" }, { SDL_SCANCODE_Y, "Y" }, { SDL_SCANCODE_U, "U" }, { SDL_SCANCODE_I, "I" }, { SDL_SCANCODE_O, "O" },
    { SDL_SCANCODE_P, "P" }, { SDL_SCANCODE_LEFTBRACKET, "[" }, { SDL_SCANCODE_RIGHTBRACKET, "]" }, { SDL_SCANCODE_BACKSLASH, "\\" },
    { SDL_SCANCODE_GRAVE, "`" }, { SDL_SCANCODE_1, "1" }, { SDL_SCANCODE_2, "2" }, { SDL_SCANCODE_3, "3" }, { SDL_SCANCODE_4, "4" },
    { SDL_SCANCODE_5, "5" }, { SDL_SCANCODE_6, "6" }, { SDL_SCANCODE_7, "7" }, { SDL_SCANCODE_8, "8" }, { SDL_SCANCODE_9, "9" },
    { SDL_SCANCODE_0, "0" }, { SDL_SCANCODE_MINUS, "-" }, { SDL_SCANCODE_EQUALS, "=" }, { SDL_SCANCODE_BACKSPACE, "Bks" },
    { SDL_SCANCODE_F1, "F1" }, { SDL_SCANCODE_F2, "F2" }, { SDL_SCANCODE_F3, "F3" }, { SDL_SCANCODE_F4, "F4" }, { SDL_SCANCODE_F5, "F5" },
    { SDL_SCANCODE_F6, "F6" }, { SDL_SCANCODE_F7, "F7" }, { SDL_SCANCODE_F8, "F8" }, { SDL_SCANCODE_F9, "F9" }, { SDL_SCANCODE_F10, "F10" },
    { SDL_SCANCODE_F11, "F11" }, { SDL_SCANCODE_F12, "F12" }, { SDL_SCANCODE_SCROLLLOCK, "Scr" }, { SDL_SCANCODE_PAUSE, "Pau" },
};
static volatile bool hnModoPiano = false;
static uint8_t hnNotas[HN_NOTAS];
static uint64_t hnPianoTeclaUs = 0;
// Toque rápido (ou o adb, que solta na hora) ainda soa: a nota fica ligada pelo menos HN_NOTA_MIN_US.
#define HN_NOTA_MIN_US 120000
static uint64_t hnNotaDesde[HN_NOTAS], hnNotaAte[HN_NOTAS];
static int hnNotaDaTecla(SDL_Scancode s) { for (int i = 0; i < HN_NOTAS; i++) if (hnNotaTecla[i].s == s) return i; return -1; }
void hnPlatPianoTeclado(bool ligar) {
    if (ligar == hnModoPiano) return;
    pthread_mutex_lock(&hnPadTrava);
    hnModoPiano = ligar;
    memset(hnNotas, 0, sizeof(hnNotas));
    memset(hnNotaAte, 0, sizeof(hnNotaAte));
    pthread_mutex_unlock(&hnPadTrava);
}
int hnPlatPianoNotas(uint8_t notas[88]) {
    int n = 0;
    pthread_mutex_lock(&hnPadTrava);
    uint64_t agora = hnPlatMicros();
    for (int i = 0; i < HN_NOTAS; i++) { notas[i] = hnNotas[i] || agora < hnNotaAte[i]; n += notas[i]; }
    pthread_mutex_unlock(&hnPadTrava);
    return n;
}
bool hnPlatPianoTemTeclado(void) { return hnPianoTeclaUs != 0; }
const char* hnPlatPianoRotulo(int nota) { return nota >= 0 && nota < HN_NOTAS ? hnNotaTecla[nota].rotulo : ""; }

// OK do remoto (e Enter): toque curto = X, segurar 0,55 s = Triângulo (opções), como no Android TV.
// O X só sai ao soltar; segurando, sai o Triângulo e o soltar não faz nada.
#define HN_OK_LONGO_US 550000
static bool hnOkPendente = false, hnOkLongo = false;
static uint64_t hnOkDesde = 0;
static bool hnTeclaEhOk(SDL_Scancode s) { return s == SDL_SCANCODE_SELECT || s == SDL_SCANCODE_RETURN || s == SDL_SCANCODE_KP_ENTER; }
static void hnOkVerificar(void) {
    if (hnOkPendente && !hnOkLongo && hnPlatMicros() - hnOkDesde >= HN_OK_LONGO_US) {
        hnOkLongo = true;
        hnApertou(B_TRIANGLE); hnSoltou(B_TRIANGLE);
        hnUltimoFisicoUs = hnPlatMicros();
    }
}
// Jogos com teclado de PC (Escritório 3D).
static volatile bool hnModoJogo = false;
static uint32_t hnWasd = 0;   // bits: 1 W, 2 A, 4 S, 8 D
void hnPlatModoJogoTeclado(bool ligar) { hnModoJogo = ligar; if (!ligar) hnWasd = 0; }
static uint32_t hnBotaoJogo(SDL_Scancode s) {
    switch (s) {
    case SDL_SCANCODE_SPACE: return B_R1;    // pular
    case SDL_SCANCODE_J: return B_CROSS;     // interagir
    case SDL_SCANCODE_LSHIFT: case SDL_SCANCODE_RSHIFT: return B_L2;   // correr
    default: return 0;
    }
}
static uint32_t hnBitWasd(SDL_Scancode s) { return s == SDL_SCANCODE_W ? 1 : s == SDL_SCANCODE_A ? 2 : s == SDL_SCANCODE_S ? 4 : s == SDL_SCANCODE_D ? 8 : 0; }

// Remoto da TV e teclado físico.
static uint32_t hnBotaoTecla(SDL_Keycode k, SDL_Scancode s) {
    switch (s) {
    case SDL_SCANCODE_AC_BACK: return B_CIRCLE;            // Voltar do Android / remoto
    case SDL_SCANCODE_MENU: case SDL_SCANCODE_APPLICATION: return B_TRIANGLE;
    case SDL_SCANCODE_SELECT: return B_CROSS;              // OK do remoto (DPAD_CENTER)
    default: break;
    }
    switch (k) {
    case SDLK_UP: return B_UP;
    case SDLK_DOWN: return B_DOWN;
    case SDLK_LEFT: return B_LEFT;
    case SDLK_RIGHT: return B_RIGHT;
    case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: return B_CROSS;
    case SDLK_ESCAPE: case SDLK_BACKSPACE: return B_CIRCLE;
    case SDLK_q: return B_SQUARE;
    case SDLK_e: case SDLK_TAB: return B_TRIANGLE;
    case SDLK_1: case SDLK_PAGEUP: return B_L1;
    case SDLK_3: case SDLK_PAGEDOWN: return B_R1;
    case SDLK_2: return B_L2;
    case SDLK_4: return B_R2;
    case SDLK_o: case SDLK_F1: return B_OPTIONS;
    case SDLK_t: return B_TOUCHPAD;
    case SDLK_AUDIOPLAY: case SDLK_AUDIOSTOP: return B_CROSS;   // play/pause do remoto
    case SDLK_AUDIONEXT: case SDLK_AUDIOFASTFORWARD: return B_R2;
    case SDLK_AUDIOPREV: case SDLK_AUDIOREWIND: return B_L2;
    default: return 0;
    }
}
static uint8_t hnEixo(int v) { int r = (v + 32768) >> 8; return (uint8_t)(r < 0 ? 0 : r > 255 ? 255 : r); }

void hnPlatEventos(void) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        pthread_mutex_lock(&hnPadTrava);
        switch (e.type) {
        case SDL_QUIT: hnSair = true; break;
        case SDL_CONTROLLERDEVICEADDED:
            for (int i = 0; i < 4; i++) if (!hnControles[i]) { hnControles[i] = SDL_GameControllerOpen(e.cdevice.which); break; }
            break;
        case SDL_CONTROLLERDEVICEREMOVED:
            for (int i = 0; i < 4; i++) if (hnControles[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(hnControles[i])) == e.cdevice.which) {
                SDL_GameControllerClose(hnControles[i]); hnControles[i] = NULL;
            }
            hnBotGamepad = 0; hnLx = hnLy = hnRx = hnRy = 128; hnL2 = hnR2 = 0;
            break;
        case SDL_CONTROLLERBUTTONDOWN: hnApertou(hnBotaoGamepad(e.cbutton.button)); hnBotGamepad |= hnBotaoGamepad(e.cbutton.button); hnUltimoFisicoUs = hnPlatMicros(); break;
        case SDL_CONTROLLERBUTTONUP: hnSoltou(hnBotaoGamepad(e.cbutton.button)); hnBotGamepad &= ~hnBotaoGamepad(e.cbutton.button); break;
        case SDL_CONTROLLERAXISMOTION: {
            int v = e.caxis.value;
            switch (e.caxis.axis) {
            case SDL_CONTROLLER_AXIS_LEFTX: hnLx = hnEixo(v); break;
            case SDL_CONTROLLER_AXIS_LEFTY: hnLy = hnEixo(v); break;
            case SDL_CONTROLLER_AXIS_RIGHTX: hnRx = hnEixo(v); break;
            case SDL_CONTROLLER_AXIS_RIGHTY: hnRy = hnEixo(v); break;
            case SDL_CONTROLLER_AXIS_TRIGGERLEFT: hnL2 = (uint8_t)(v > 0 ? v >> 7 : 0); if (hnL2 > 40) hnBotGamepad |= B_L2; else hnBotGamepad &= ~B_L2; break;
            case SDL_CONTROLLER_AXIS_TRIGGERRIGHT: hnR2 = (uint8_t)(v > 0 ? v >> 7 : 0); if (hnR2 > 40) hnBotGamepad |= B_R2; else hnBotGamepad &= ~B_R2; break;
            }
            if (v > 12000 || v < -12000) hnUltimoFisicoUs = hnPlatMicros();
            break;
        }
        case SDL_KEYDOWN: {
            if (hnModoPiano) {
                int nota = hnNotaDaTecla(e.key.keysym.scancode);
                if (nota >= 0) {
                    if (!hnNotas[nota]) hnNotaDesde[nota] = hnPlatMicros();
                    hnNotas[nota] = 1; hnPianoTeclaUs = hnPlatMicros(); break;
                }
                if (e.key.keysym.sym == SDLK_ESCAPE) { if (!e.key.repeat) hnApertou(B_OPTIONS); hnBotTeclas |= B_OPTIONS; break; }   // Esc sai do piano
            }
            if (hnModoJogo) {
                uint32_t w = hnBitWasd(e.key.keysym.scancode), bj = hnBotaoJogo(e.key.keysym.scancode);
                if (w) { hnWasd |= w; hnUltimoFisicoUs = hnPlatMicros(); break; }
                if (bj) { if (!e.key.repeat) hnApertou(bj); hnBotTeclas |= bj; hnUltimoFisicoUs = hnPlatMicros(); break; }
            }
            else if (hnTeclaEhOk(e.key.keysym.scancode)) {
                if (!e.key.repeat && !hnOkPendente) { hnOkPendente = true; hnOkLongo = false; hnOkDesde = hnPlatMicros(); }
                hnUltimoFisicoUs = hnPlatMicros();
                break;
            }
            uint32_t b = hnBotaoTecla(e.key.keysym.sym, e.key.keysym.scancode);
            if (b) { if (!e.key.repeat) hnApertou(b); hnBotTeclas |= b; hnUltimoFisicoUs = hnPlatMicros(); }
            break;
        }
        case SDL_KEYUP: {
            if (hnModoPiano) {
                int nota = hnNotaDaTecla(e.key.keysym.scancode);
                if (nota >= 0) { hnNotas[nota] = 0; hnNotaAte[nota] = hnNotaDesde[nota] + HN_NOTA_MIN_US; break; }
            }
            if (e.key.keysym.sym == SDLK_ESCAPE) { hnSoltou(B_OPTIONS); hnBotTeclas &= ~B_OPTIONS; }
            if (hnModoJogo) {
                uint32_t w = hnBitWasd(e.key.keysym.scancode), bj = hnBotaoJogo(e.key.keysym.scancode);
                if (w) { hnWasd &= ~w; break; }
                if (bj) { hnSoltou(bj); hnBotTeclas &= ~bj; break; }
            }
            else if (hnTeclaEhOk(e.key.keysym.scancode) && hnOkPendente) {
                if (!hnOkLongo) { hnApertou(B_CROSS); hnSoltou(B_CROSS); }
                hnOkPendente = false;
                break;
            }
            uint32_t b = hnBotaoTecla(e.key.keysym.sym, e.key.keysym.scancode); hnSoltou(b); hnBotTeclas &= ~b; break; }
        case SDL_FINGERDOWN: case SDL_FINGERMOTION: {
            int livre = -1, achou = -1;
            for (int i = 0; i < HN_DEDOS; i++) { if (hnDedos[i].ativo && hnDedos[i].id == e.tfinger.fingerId) achou = i; else if (!hnDedos[i].ativo && livre < 0) livre = i; }
            int k = achou >= 0 ? achou : livre;
            hnUltimoToqueUs = hnPlatMicros();
            if (k < 0) break;
            hnDedos[k].x = e.tfinger.x; hnDedos[k].y = e.tfinger.y;
            if (achou < 0) {   // dedo novo
                hnDedos[k].id = e.tfinger.fingerId; hnDedos[k].ativo = true;
                hnDedos[k].alvo = hnAlvoDoDedo(e.tfinger.x, e.tfinger.y);
                float px, py; hnParaQuadro(e.tfinger.x, e.tfinger.y, &px, &py);
                hnDedos[k].x0 = hnDedos[k].ux = px; hnDedos[k].y0 = hnDedos[k].uy = py;
                hnDedos[k].acX = hnDedos[k].acY = 0; hnDedos[k].moveu = false; hnDedos[k].eixo = -1; hnDedos[k].t0 = hnPlatMicros();
            }
            else if (hnDedos[k].alvo == 0) hnGestoMover(k);
            hnRecalcularToque();
            break;
        }
        case SDL_FINGERUP:
            for (int i = 0; i < HN_DEDOS; i++) if (hnDedos[i].ativo && hnDedos[i].id == e.tfinger.fingerId) {
                hnDedos[i].ativo = false;
                if (hnDedos[i].alvo == 0 && !hnDedos[i].moveu && hnPlatMicros() - hnDedos[i].t0 < 700000 &&
                    hnDedos[i].x0 >= 0 && hnDedos[i].x0 < hnQuadroAtualW && hnDedos[i].y0 >= 0 && hnDedos[i].y0 < hnQuadroAtualH) {
                    hnTapX = (int)hnDedos[i].x0; hnTapY = (int)hnDedos[i].y0;
                }
            }
            hnRecalcularToque();
            break;
        case SDL_APP_WILLENTERBACKGROUND: hnPlatLog("app foi para o fundo"); break;
        case SDL_APP_DIDENTERFOREGROUND: hnPlatLog("app voltou"); break;
        default: break;
        }
        pthread_mutex_unlock(&hnPadTrava);
    }
}
bool hnPlatSair(void) { return hnSair; }
void hnPlatPedirSaida(void) { hnSair = true; }

// ---------------------------------------------------------------- API do PS4
int scePadInit(void) { return 0; }
int scePadOpen(int usuario, int tipo, int indice, void* param) { (void)usuario; (void)tipo; (void)param; return 1 + indice; }
int scePadClose(int h) { (void)h; return 0; }
int scePadGetHandle(int usuario, uint32_t tipo, uint32_t indice) { (void)usuario; (void)tipo; return 1 + (int)indice; }
int scePadReadState(int h, void* dados) {
    (void)h;
    if (!dados) return -1;
    HnPadData* d = (HnPadData*)dados;
    memset(d, 0, sizeof(*d));
    pthread_mutex_lock(&hnPadTrava);
    hnOkVerificar();
    d->buttons = hnBotGamepad | hnBotTeclas | hnBotToque | hnSeguradosAgora();
    d->lx = hnLx; d->ly = hnLy; d->rx = hnRx; d->ry = hnRy;
    if (hnModoJogo && hnWasd) {
        int x = ((hnWasd & 8) ? 127 : 0) - ((hnWasd & 2) ? 128 : 0), y = ((hnWasd & 4) ? 127 : 0) - ((hnWasd & 1) ? 128 : 0);
        d->lx = (uint8_t)(128 + x); d->ly = (uint8_t)(128 + y);
    }
    d->l2 = (d->buttons & B_L2) && !hnL2 ? 255 : hnL2;
    d->r2 = (d->buttons & B_R2) && !hnR2 ? 255 : hnR2;
    pthread_mutex_unlock(&hnPadTrava);
    d->quat[3] = 1.0f;
    d->connected = 1;
    d->timestamp = hnPlatMicros();
    d->count = 1;
    return 0;
}
int scePadRead(int h, void* dados, int n) { (void)n; return scePadReadState(h, dados) == 0 ? 1 : 0; }
int scePadSetLightBar(int h, void* cor) { (void)h; (void)cor; return 0; }
int scePadResetLightBar(int h) { (void)h; return 0; }
int scePadResetOrientation(int h) { (void)h; return 0; }
int scePadSetVibration(int h, const void* p) {
    (void)h;
    const uint8_t* v = (const uint8_t*)p;
    for (int i = 0; i < 4 && v; i++) if (hnControles[i]) SDL_GameControllerRumble(hnControles[i], (Uint16)(v[0] * 257), (Uint16)(v[1] * 257), 200);
    return 0;
}
