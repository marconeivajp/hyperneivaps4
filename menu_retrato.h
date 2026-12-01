// menu_retrato.h - incluído no fim do menu_grafico.cpp.
// Celular em pé (Android): as telas de lista (menu principal, Extra, Baixar, Mídia, Músicas, Explorar, Jogar...)
// ganham um desenho próprio num quadro vertical (QW x QH, os mesmos pixels do buffer 1920x1080): cabeçalho com
// voltar e título, itens grandes de toque, rodapé com Opções e Voltar, avisos e o menu de opções vindo de baixo.
// As outras telas continuam no quadro deitado (com o controle virtual embaixo) até ganharem a versão em pé.
#ifdef HN_ANDROID
#include <time.h>
extern bool visualizandoPDF;
extern "C" { bool hnPlatRetratoDims(int* w, int* h); void hnPlatQuadroRetrato(int w, int h); }
extern int hnQuadroW, hnQuadroH;
extern void hnAlvoRegistrar(int x, int y, int w, int h, int indice, int painel);
extern int hnIconeDoItem(const char* nome, MenuLevel menu);
extern void desenharIcone(uint32_t* tela, int id, int tamanho, int posX, int posY);

// Telas que já têm a versão em pé.
static bool rtSuporta() {
    extern bool editorImagemAberto, editorVideoAberto, sshTerminalAberto, modelo3dAberto, videoRodando;
    extern bool musicaPlayerCheio();
    extern bool temaCobreMenu();
    extern bool hnCamadaOcupada();
    extern bool showUploadOpcoes;
    if (editMode || visualizandoPDF || definindoBotoesCombo || painelDuplo || videoRodando) return false;
    if (editorImagemAberto || editorVideoAberto || sshTerminalAberto || modelo3dAberto) return false;
    if (visualizandoMidiaImagem || visualizandoMidiaTexto || showUploadOpcoes || musicaPlayerCheio() || hnCamadaOcupada()) return false;
    if (menuAtualEsq == MENU_NOTEPAD) return false;
    switch (menuAtual) {
        case MENU_FERRAMENTAS: { extern bool ferramentasSuportaRetrato(); return ferramentasSuportaRetrato(); }
        case MENU_TEMPO: case MENU_DOWNLOADS: case MENU_GDRIVE: case MENU_CONTROLES: case MENU_APPS: case MENU_MEET:
        case MENU_IPTV: case MENU_PC_ARQUIVOS: case MENU_IA: case MENU_CHAVES: case MENU_INFORMACAO:
        case MENU_TABELA_JOGOS: case MENU_VENTOINHA: case MENU_CONQUISTAS: case MENU_CONTROLE_TESTE: case MENU_INSTRUMENTOS:
        case MENU_TELEGRAM: case MENU_NOTEPAD: case MENU_AUDIO_OPCOES: case MENU_ERRO_CRITICO: case MENU_EDIT_TARGET:
        case MENU_EDITAR: case MENU_EMULADOR_EXECUCAO: case MENU_EMU_CONTROLES: case MENU_LISTA_CORES:
            return false;
        case MENU_EMULADOR: case MENU_SISTEMAS:
            return !temaCobreMenu();
        default:
            return true;
    }
}

// ---- primitivas no quadro vertical (W x H)
static int rtW = 1080, rtH = 1920;
static float rtS = 1.0f;   // escala: largura / 1080
static inline int rtE(float v) { return (int)(v * rtS + 0.5f); }
static void rtRet(uint32_t* p, int x, int y, int w, int h, uint32_t cor, int raio = 0) {
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y, x1 = x + w > rtW ? rtW : x + w, y1 = y + h > rtH ? rtH : y + h;
    for (int yy = y0; yy < y1; yy++) {
        uint32_t* linha = p + (size_t)yy * rtW;
        int a = x0, b = x1;
        if (raio > 0) {   // cantos arredondados: só as linhas da faixa dos cantos encolhem
            int dy = yy < y + raio ? y + raio - yy : yy >= y + h - raio ? yy - (y + h - raio - 1) : 0;
            if (dy > 0) {
                int dx = raio - (int)sqrtf((float)(raio * raio - dy * dy));
                if (a < x + dx) a = x + dx;
                if (b > x + w - dx) b = x + w - dx;
            }
        }
        for (int xx = a; xx < b; xx++) linha[xx] = cor;
    }
}
static void rtEscurecer(uint32_t* p) {
    for (int i = 0; i < rtW * rtH; i++) { uint32_t c = p[i]; p[i] = 0xFF000000 | ((c >> 2) & 0x3F3F3F); }
}
static void rtLinha(uint32_t* p, float x0, float y0, float x1, float y1, int esp, uint32_t cor) {
    int n = (int)(fabsf(x1 - x0) > fabsf(y1 - y0) ? fabsf(x1 - x0) : fabsf(y1 - y0)) + 1;
    for (int i = 0; i <= n; i++) {
        float t = (float)i / n;
        rtRet(p, (int)(x0 + (x1 - x0) * t) - esp / 2, (int)(y0 + (y1 - y0) * t) - esp / 2, esp, esp, cor);
    }
}
// Texto numa linha, cortado com "..." se não couber em maxW.
static void rtTexto(uint32_t* p, const char* t, int tam, int x, int y, int maxW, uint32_t cor, bool centro = false) {
    char buf[300]; snprintf(buf, sizeof(buf), "%s", t ? t : "");
    int w = medirLarguraTexto(buf, tam);
    if (maxW > 0 && w > maxW) {
        int n = (int)strlen(buf);
        while (n > 0) {
            n--; while (n > 0 && ((unsigned char)buf[n] & 0xC0) == 0x80) n--;   // não corta no meio de uma letra
            snprintf(buf + n, sizeof(buf) - n, "...");
            if ((w = medirLarguraTexto(buf, tam)) <= maxW) break;
        }
    }
    desenharTexto(p, buf, tam, centro && maxW > 0 ? x + (maxW - w) / 2 : x, y, cor);
}
static void rtSemColchetes(const char* n, char* s, int tam) {
    size_t l = strlen(n);
    if (l >= 2 && n[0] == '[' && n[l - 1] == ']') snprintf(s, tam, "%.*s", (int)(l - 2), n + 1);
    else snprintf(s, tam, "%s", n);
}
static void rtTitulo(char* t, int tam) {
    extern const char* extraTituloAtual();
    const char* r = NULL;
    switch (menuAtual) {
        case ROOT: r = "Hyper Neiva"; break;
        case MENU_EXTRA: r = extraTituloAtual(); break;
        case MENU_BAIXAR: r = "Baixar"; break;
        case MENU_MIDIA: case MENU_MIDIA_VIDEOS: case MENU_MIDIA_LEITURA: r = "Mídia"; break;
        case MENU_MUSICAS: r = "Músicas"; break;
        case MENU_EXPLORAR_HOME: r = "Explorar"; break;
        case MENU_TIPO_JOGO: r = "Jogar"; break;
        case MENU_JOGAR_PS4: r = "Jogos do PS4"; break;
        case JOGAR_XML: case SCRAPER_LIST: r = "Jogos"; break;
        case MENU_EMULADOR: case MENU_SISTEMAS: r = "Biblioteca"; break;
        case MENU_LOJAS: r = "Lojas"; break;
        case MENU_BAIXAR_GITHUB: case MENU_BAIXAR_GITHUB_REPOS: case MENU_BAIXAR_GITHUB_RELEASES: case MENU_BAIXAR_GITHUB_ARQUIVOS: r = "GitHub"; break;
        case MENU_BAIXAR_TORRENT: r = "Torrent"; break;
        case MENU_BAIXAR_RETROARCH: r = "RetroArch"; break;
        case MENU_BAIXAR_DROPBOX_LISTA: case MENU_BAIXAR_DROPBOX_UPLOAD: case MENU_BAIXAR_DROPBOX_BACKUP: case MENU_BAIXAR_DROPBOX_UPLOAD_RAIZES: r = "Dropbox"; break;
        case MENU_BAIXAR_FTP_SERVIDORES: case MENU_BAIXAR_FTP_EDITAR_SERVIDOR: case MENU_BAIXAR_FTP_LISTA: case MENU_BAIXAR_FTP_UPLOAD_RAIZES: case MENU_BAIXAR_FTP_UPLOAD: r = "FTP"; break;
        case MENU_BAIXAR_REPOS: case MENU_BAIXAR_GAMES_XMLS: case MENU_BAIXAR_GAMES_LIST: r = "Repositórios"; break;
        case MENU_BAIXAR_LINKS: case MENU_BAIXAR_LINK_DIRETO: r = "Links"; break;
        case MENU_RADIO_CATEGORIA: case MENU_RADIO_LISTA: case MENU_RADIO_FAVORITOS: r = "Rádio e podcast"; break;
        case MENU_CAPAS: r = "Capas"; break;
        case MENU_CONSOLES: r = "Consoles"; break;
        default: break;
    }
    if (menuAtual == MENU_EXPLORAR) {
        static const char* raizes[][2] = { { "/mnt/interno", "Memória interna" }, { "/data/HyperNeiva", "Hyper Neiva" },
                                           { "/mnt/usb0", "Cartão / pendrive" }, { "/mnt/usb1", "Pendrive 2" } };
        for (unsigned k = 0; k < sizeof(raizes) / sizeof(raizes[0]); k++)
            if (!strcmp(pathExplorar, raizes[k][0])) { snprintf(t, tam, "%s", raizes[k][1]); return; }
        const char* b = strrchr(pathExplorar, '/');
        snprintf(t, tam, "%s", b && b[1] ? b + 1 : "Explorar");
        return;
    }
    snprintf(t, tam, "%s", r ? r : "Hyper Neiva");
}

void hnDesenharRetrato(uint32_t* p, int W, int H) {
    frameContadorGlobal++;
    rtW = W; rtH = H; rtS = W / 1080.0f;
    const uint32_t FUNDO = 0xFF0E1217, BARRA = 0xFF161B22, CARTAO = 0xFF1C232C, SELEC = 0xFF2F6FED, CINZA = 0xFF9AA4B2, BRANCO = 0xFFF2F5F8;
    rtRet(p, 0, 0, W, H, FUNDO);
    bool raiz = menuAtual == ROOT;

    // ---- cabeçalho
    int hh = rtE(176);
    rtRet(p, 0, 0, W, hh, BARRA);
    int tx = rtE(44);
    if (!raiz) {
        float cx = rtE(70), cy = hh / 2.0f, t = rtE(22);
        rtLinha(p, cx + t * 0.5f, cy - t, cx - t * 0.5f, cy, rtE(9), BRANCO);
        rtLinha(p, cx - t * 0.5f, cy, cx + t * 0.5f, cy + t, rtE(9), BRANCO);
        hnAlvoRegistrar(0, 0, rtE(150), hh, 0, 3);   // voltar
        tx = rtE(140);
    }
    char titulo[200]; rtTitulo(titulo, sizeof(titulo));
    time_t agora = time(NULL); struct tm* lt = localtime(&agora);
    char hora[16]; snprintf(hora, sizeof(hora), "%02d:%02d", lt ? lt->tm_hour : 0, lt ? lt->tm_min : 0);
    int wh = medirLarguraTexto(hora, rtE(40));
    desenharTexto(p, hora, rtE(40), W - rtE(40) - wh, rtE(66), CINZA);
    rtTexto(p, titulo, rtE(60), tx, menuAtual == MENU_EXPLORAR ? rtE(30) : rtE(52), W - tx - wh - rtE(70), BRANCO);
    if (menuAtual == MENU_EXPLORAR) rtTexto(p, pathExplorar, rtE(28), tx, rtE(112), W - tx - rtE(40), CINZA);

    // ---- rodapé: Opções e Voltar (na raiz, Sair)
    int fh = rtE(150), fy = H - fh;
    rtRet(p, 0, fy, W, fh, BARRA);
    int bw = (W - rtE(28) * 3) / 2, bh = rtE(100), by = fy + (fh - bh) / 2;
    rtRet(p, rtE(28), by, bw, bh, 0xFF232B36, rtE(24));
    rtTexto(p, "Opções", rtE(40), rtE(28), by + rtE(26), bw, BRANCO, true);
    hnAlvoRegistrar(rtE(28), by, bw, bh, 0, 4);
    rtRet(p, rtE(56) + bw, by, bw, bh, 0xFF232B36, rtE(24));
    rtTexto(p, raiz ? "Sair" : "Voltar", rtE(40), rtE(56) + bw, by + rtE(26), bw, BRANCO, true);
    hnAlvoRegistrar(rtE(56) + bw, by, bw, bh, 0, 3);

    // ---- barra de download / extração, logo acima do rodapé
    extern volatile bool hnBarraAtiva;
    extern volatile float hnBarraProgresso;
    extern char hnBarraTexto[256];
    int baseLista = fy - rtE(16);
    bool barraExtracao = hnBarraAtiva && !downloadEmSegundoPlano;
    if (downloadEmSegundoPlano || barraExtracao) {
        float prog = downloadEmSegundoPlano ? progressoAtualDownload : hnBarraProgresso;
        if (prog < 0) prog = 0; if (prog > 1) prog = 1;
        int ay = fy - rtE(120);
        rtRet(p, 0, ay, W, rtE(120), 0xFF121820);
        char tb[300]; snprintf(tb, sizeof(tb), "%d%%  %s", (int)(prog * 100), downloadEmSegundoPlano ? msgDownloadBg : hnBarraTexto);
        rtTexto(p, tb, rtE(30), rtE(28), ay + rtE(14), W - rtE(56), BRANCO);
        rtRet(p, rtE(28), ay + rtE(72), W - rtE(56), rtE(18), 0xFF2A323D, rtE(9));
        rtRet(p, rtE(28), ay + rtE(72), (int)((W - rtE(56)) * prog), rtE(18), SELEC, rtE(9));
        baseLista = ay - rtE(10);
    }

    // ---- lista
    static int off = 0; static MenuLevel offMenu = ROOT;
    if (offMenu != menuAtual) { off = 0; offMenu = menuAtual; }
    int topo = hh + rtE(20), ih = rtE(150), gap = rtE(14), mx = rtE(28);
    int vis = (baseLista - topo + gap) / (ih + gap); if (vis < 1) vis = 1;
    if (sel < off) off = sel;
    if (sel >= off + vis) off = sel - vis + 1;
    if (off > totalItens - vis) off = totalItens - vis;
    if (off < 0) off = 0;
    if (totalItens <= 0) rtTexto(p, "Nada aqui ainda.", rtE(40), mx, topo + rtE(40), W - 2 * mx, CINZA, true);
    for (int k = 0; k < vis && off + k < totalItens; k++) {
        int i = off + k, y = topo + k * (ih + gap);
        bool s = i == sel;
        bool marcado = (menuAtual == MENU_EXPLORAR || menuAtual == MENU_BAIXAR_DROPBOX_LISTA || menuAtual == MENU_BAIXAR_DROPBOX_UPLOAD || menuAtual == MENU_BAIXAR_FTP_LISTA) && marcados[i];
        rtRet(p, mx, y, W - 2 * mx, ih, s ? SELEC : marcado ? 0xFF24425E : CARTAO, rtE(26));
        int tamIc = rtE(76);
        desenharIcone(p, hnIconeDoItem(nomes[i], menuAtual), tamIc, mx + rtE(30), y + (ih - tamIc) / 2);
        char nome[256]; rtSemColchetes(nomes[i], nome, sizeof(nome));
        int nx = mx + rtE(30) + tamIc + rtE(30);
        rtTexto(p, nome, rtE(44), nx, y + ih / 2 - rtE(30), W - nx - mx - rtE(70), BRANCO);
        float cx = W - mx - rtE(46), cy = y + ih / 2.0f, t = rtE(16);   // seta ">"
        rtLinha(p, cx - t * 0.5f, cy - t, cx + t * 0.5f, cy, rtE(7), s ? BRANCO : CINZA);
        rtLinha(p, cx + t * 0.5f, cy, cx - t * 0.5f, cy + t, rtE(7), s ? BRANCO : CINZA);
        hnAlvoRegistrar(mx, y, W - 2 * mx, ih, i, 1);
    }
    if (totalItens > vis) {   // barra de rolagem
        int ah = baseLista - topo, bh2 = ah * vis / totalItens; if (bh2 < rtE(40)) bh2 = rtE(40);
        int by2 = topo + (ah - bh2) * off / (totalItens - vis);
        rtRet(p, W - rtE(12), by2, rtE(6), bh2, 0xFF3A4452, rtE(3));
    }

    // ---- aviso (msgStatus), acima do rodapé
    if (msgTimer > 0) {
        int ay = baseLista - rtE(130);
        rtRet(p, mx, ay, W - 2 * mx, rtE(110), 0xF0262E3A, rtE(24));
        rtTexto(p, msgStatus, rtE(34), mx + rtE(30), ay + rtE(34), W - 2 * mx - rtE(60), msgStatusColor ? msgStatusColor : BRANCO);
        static uint64_t ultimoMsgUs = 0;
        uint64_t agoraMsgUs = sceKernelGetProcessTime();
        if (agoraMsgUs - ultimoMsgUs >= 50000) { ultimoMsgUs = agoraMsgUs; msgTimer--; }
    }

    // ---- menu de opções (Triângulo), vindo de baixo
    if (showOpcoes && totalOpcoes > 0) {
        rtEscurecer(p);
        hnAlvoRegistrar(0, 0, W, H, 0, 3);   // tocar fora fecha
        int lh = rtE(124), maxL = (int)(H * 0.62f) / lh; if (maxL < 1) maxL = 1;
        int linhas = totalOpcoes < maxL ? totalOpcoes : maxL;
        int sh = rtE(130) + linhas * lh, sy = H - sh;
        rtRet(p, 0, sy, W, sh + rtE(30), 0xFF1A2029, rtE(30));
        rtRet(p, W / 2 - rtE(60), sy + rtE(18), rtE(120), rtE(10), 0xFF3A4452, rtE(5));
        rtTexto(p, "Opções", rtE(44), mx + rtE(10), sy + rtE(44), W - 2 * mx, BRANCO);
        hnAlvoRegistrar(0, sy, W, sh, 0, 5);   // a folha em si não fecha
        if (selOpcao >= totalOpcoes) selOpcao = 0;
        if (selOpcao < offOpcao) offOpcao = selOpcao;
        if (selOpcao >= offOpcao + linhas) offOpcao = selOpcao - linhas + 1;
        for (int k = 0; k < linhas && offOpcao + k < totalOpcoes; k++) {
            int g = offOpcao + k, y = sy + rtE(120) + k * lh;
            bool s = g == selOpcao;
            rtRet(p, mx, y, W - 2 * mx, lh - rtE(12), s ? SELEC : CARTAO, rtE(22));
            rtTexto(p, listaOpcoes[g], rtE(40), mx + rtE(34), y + rtE(30), W - 2 * mx - rtE(68), BRANCO);
            hnAlvoRegistrar(mx, y, W - 2 * mx, lh - rtE(12), g, 2);
        }
    }
}

// ---- peças comuns para outras telas em pé (Ferramentas, Gravador...): mesmo visual do menu
void hnRtIniciar(int W, int H) { rtW = W; rtH = H; rtS = W / 1080.0f; }
int hnRtE(float v) { return rtE(v); }
void hnRtRet(uint32_t* p, int x, int y, int w, int h, uint32_t cor, int raio) { rtRet(p, x, y, w, h, cor, raio); }
void hnRtTexto(uint32_t* p, const char* t, int tam, int x, int y, int maxW, uint32_t cor, bool centro) { rtTexto(p, t, tam, x, y, maxW, cor, centro); }
void hnRtLinha(uint32_t* p, float x0, float y0, float x1, float y1, int esp, uint32_t cor) { rtLinha(p, x0, y0, x1, y1, esp, cor); }
void hnRtEscurecer(uint32_t* p) { rtEscurecer(p); }
// Fundo, cabeçalho com voltar (Bolinha), título, hora e uma linha opcional embaixo. Devolve a altura.
int hnRtCabecalho(uint32_t* p, const char* titulo, const char* sub) {
    const uint32_t FUNDO = 0xFF0E1217, BARRA = 0xFF161B22, CINZA = 0xFF9AA4B2, BRANCO = 0xFFF2F5F8;
    rtRet(p, 0, 0, rtW, rtH, FUNDO);
    int hh = rtE(176);
    rtRet(p, 0, 0, rtW, hh, BARRA);
    float cx = rtE(70), cy = hh / 2.0f, t = rtE(22);
    rtLinha(p, cx + t * 0.5f, cy - t, cx - t * 0.5f, cy, rtE(9), BRANCO);
    rtLinha(p, cx - t * 0.5f, cy, cx + t * 0.5f, cy + t, rtE(9), BRANCO);
    hnAlvoRegistrar(0, 0, rtE(150), hh, 0, 3);
    int tx = rtE(140);
    time_t agora = time(NULL); struct tm* lt = localtime(&agora);
    char hora[16]; snprintf(hora, sizeof(hora), "%02d:%02d", lt ? lt->tm_hour : 0, lt ? lt->tm_min : 0);
    int wh = medirLarguraTexto(hora, rtE(40));
    desenharTexto(p, hora, rtE(40), rtW - rtE(40) - wh, rtE(66), CINZA);
    rtTexto(p, titulo, rtE(60), tx, sub ? rtE(30) : rtE(52), rtW - tx - wh - rtE(70), BRANCO);
    if (sub) rtTexto(p, sub, rtE(28), tx, rtE(112), rtW - tx - rtE(40), CINZA);
    return hh;
}
// Rodapé: esq (Triângulo) e dir (Bolinha); sem esq, um botão só. Devolve onde começa.
int hnRtRodape(uint32_t* p, const char* esq, const char* dir) {
    const uint32_t BARRA = 0xFF161B22, BRANCO = 0xFFF2F5F8;
    int fh = rtE(150), fy = rtH - fh;
    rtRet(p, 0, fy, rtW, fh, BARRA);
    int bh = rtE(100), by = fy + (fh - bh) / 2;
    if (esq) {
        int bw = (rtW - rtE(28) * 3) / 2;
        rtRet(p, rtE(28), by, bw, bh, 0xFF232B36, rtE(24));
        rtTexto(p, esq, rtE(40), rtE(28), by + rtE(26), bw, BRANCO, true);
        hnAlvoRegistrar(rtE(28), by, bw, bh, 0, 4);
        rtRet(p, rtE(56) + bw, by, bw, bh, 0xFF232B36, rtE(24));
        rtTexto(p, dir, rtE(40), rtE(56) + bw, by + rtE(26), bw, BRANCO, true);
        hnAlvoRegistrar(rtE(56) + bw, by, bw, bh, 0, 3);
    }
    else {
        rtRet(p, rtE(28), by, rtW - rtE(56), bh, 0xFF232B36, rtE(24));
        rtTexto(p, dir, rtE(40), rtE(28), by + rtE(26), rtW - rtE(56), BRANCO, true);
        hnAlvoRegistrar(rtE(28), by, rtW - rtE(56), bh, 0, 3);
    }
    return fy;
}
// Aviso (msgStatus) logo acima de y.
void hnRtAviso(uint32_t* p, int y) {
    if (msgTimer <= 0) return;
    int mx = rtE(28), ay = y - rtE(130);
    rtRet(p, mx, ay, rtW - 2 * mx, rtE(110), 0xF0262E3A, rtE(24));
    rtTexto(p, msgStatus, rtE(34), mx + rtE(30), ay + rtE(34), rtW - 2 * mx - rtE(60), msgStatusColor ? msgStatusColor : 0xFFF2F5F8);
    static uint64_t ultimoMsgUs = 0;
    uint64_t agoraMsgUs = sceKernelGetProcessTime();
    if (agoraMsgUs - ultimoMsgUs >= 50000) { ultimoMsgUs = agoraMsgUs; msgTimer--; }
}

// Chamado pelo main.cpp a cada quadro do menu: desenha em pé quando dá (e avisa a plataforma).
bool hnRetratoQuadro(uint32_t* p) {
    int W, H;
    if (!hnPlatRetratoDims(&W, &H) || !rtSuporta()) { hnPlatQuadroRetrato(0, 0); return false; }
    hnQuadroW = W; hnQuadroH = H;
    if (menuAtual == MENU_FERRAMENTAS) {
        extern void ferramentasRenderizarRetrato(uint32_t* p, int W, int H);
        frameContadorGlobal++;
        hnRtIniciar(W, H);
        ferramentasRenderizarRetrato(p, W, H);
    }
    else hnDesenharRetrato(p, W, H);
    hnQuadroW = 1920; hnQuadroH = 1080;
    hnPlatQuadroRetrato(W, H);
    return true;
}
#endif
