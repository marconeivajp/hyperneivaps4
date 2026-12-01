// Hyper Neiva - incluído no fim do network.cpp (a lista de módulos do build.bat não pode mudar).
//  - EXTRA > Controles: este aparelho (volume, mídia, entradas da TV), PC (HyperNeivaPC), outros Hyper
//    Neiva na rede (celular, TV, PS4: volume, mídia, texto e o controle inteiro espelhado), Roku e TVs
//    DLNA/UPnP (volume e mudo). Aparelhos achados por SSDP ou digitados pelo IP.
//  - EXTRA > Apps instalados (Android): grade com ícones; abrir, informações e desinstalar.
//  - Navegador ao lado (Android): WebView na metade direita, com menu no Triângulo (copiar, colar,
//    pegar api_id/api_hash do my.telegram.org, código do Telegram).
//  - Atualização: 90 s depois de abrir, olha o último release no GitHub e oferece atualizar.
//  - Rota /aparelho do servidor (porta 8000): o que os outros Hyper Neiva pedem a este.
// Tudo que é do Android fica sob HN_ANDROID; no PS4 as opções aparecem com o aviso de que não há suporte.
#pragma once

#ifdef HN_ANDROID
extern "C" {
void hnPlatVolume(int acao);
int hnPlatVolumeAtual(void);
void hnPlatTeclaMidia(int codigoAndroid);
int hnPlatEntradas(char* saida, int tam);
bool hnPlatTrocarEntrada(const char* id);
bool hnPlatAbrirConfiguracoes(const char* acao);
int hnPlatApps(char* saida, int tam);
bool hnPlatAbrirApp(const char* pacote);
bool hnPlatDesinstalarApp(const char* pacote);
bool hnPlatInfoApp(const char* pacote);
bool hnPlatIconeApp(const char* pacote, uint32_t* px, int lado);
bool hnPlatToqueTap(int* x, int* y);
int hnPlatToqueRolar(int* horizontal);
bool hnPlatPadLivre(uint32_t botoes);
void hnPlatPadInjetar(uint32_t botoes);
void hnPlatNavegadorAbrir(const char* url, int x, int y, int w, int h);
void hnPlatNavegadorFechar(void);
void hnPlatNavegadorFoco(bool pagina);
bool hnPlatNavegadorFocado(void);
void hnPlatNavegadorAcao(int acao);
int hnPlatNavegadorJs(const char* js);
int hnPlatNavegadorResultado(int pedido, char* saida, int tam);
int hnPlatAreaTransferencia(char* saida, int tam);
void hnPlatCopiarTexto(const char* texto);
void hnPlatInstalarApk(const char* caminho);
void hnPlatIrParaInicio(void);
}
#endif

// ======================================================================= teclado para outros módulos
// (bloco de notas): o texto inicial e o resultado em UTF-8. hnTecladoResultado: 1 OK (mesmo vazio),
// 0 cancelado, -1 ainda aberto.
bool hnTecladoAbrir(int32_t usuario, const char* titulo, int limite, const char* inicial) { return iaAbrirTecladoBase(usuario, titulo, limite, inicial); }
int hnTecladoResultado(char* texto, int tam) {
    int status = (int)hnImeStatus();
    if (status == 0 || status == 1) return -1;
    OrbisDialogResult resultado; memset(&resultado, 0, sizeof(resultado));
    hnImeResult(&resultado);
    int botao = *(int32_t*)&resultado;
    iaUtf16ParaUtf8(iaImeTexto, texto, tam);
    sceImeDialogTerm();
    return botao == 0 ? 1 : 0;
}

// ======================================================================= utilidades
static void ctxCaixa(uint32_t* p, int x, int y, int w, int h, uint32_t cor) { telaRet(p, x, y, w, h, cor); }
static void ctxBorda(uint32_t* p, int x, int y, int w, int h, uint32_t cor, int e) {
    telaRet(p, x, y, w, e, cor); telaRet(p, x, y + h - e, w, e, cor); telaRet(p, x, y, e, h, cor); telaRet(p, x + w - e, y, e, h, cor);
}
// Valor de texto do JSON (desfaz \n, \", \\ e \uXXXX básico).
static void ctxJsonTexto(const char* json, char* saida, int tam) {
    int n = 0;
    const char* p = json;
    while (*p == ' ') p++;
    if (*p == '"') p++;
    for (; *p && *p != '"' && n < tam - 4; p++) {
        if (*p == '\\' && p[1]) {
            p++;
            if (*p == 'n') saida[n++] = '\n';
            else if (*p == 't') saida[n++] = '\t';
            else if (*p == 'u' && p[1] && p[2] && p[3] && p[4]) {
                char h[5] = { p[1], p[2], p[3], p[4], 0 }; unsigned cp = (unsigned)strtoul(h, NULL, 16); p += 4;
                if (cp < 0x80) saida[n++] = (char)cp;
                else if (cp < 0x800) { saida[n++] = (char)(0xC0 | (cp >> 6)); saida[n++] = (char)(0x80 | (cp & 63)); }
                else { saida[n++] = (char)(0xE0 | (cp >> 12)); saida[n++] = (char)(0x80 | ((cp >> 6) & 63)); saida[n++] = (char)(0x80 | (cp & 63)); }
            }
            else saida[n++] = *p;
        }
        else saida[n++] = *p;
    }
    saida[n] = 0;
}

// ======================================================================= versão e atualização
static char hnVersaoTexto[16] = "";
const char* hnVersaoApp() {
    if (hnVersaoTexto[0]) return hnVersaoTexto;
#ifdef HN_VERSAO_NUM
    snprintf(hnVersaoTexto, sizeof(hnVersaoTexto), "%d.%02d", HN_VERSAO_NUM / 100, HN_VERSAO_NUM % 100);
#else
    // PS4: APP_VER do param.sfo do próprio pacote.
    FILE* f = fopen("/app0/sce_sys/param.sfo", "rb");
    if (f) {
        static unsigned char s[16384];
        size_t n = fread(s, 1, sizeof(s), f);
        fclose(f);
        if (n > 20 && !memcmp(s, "\0PSF", 4)) {
            uint32_t chaves = s[8] | s[9] << 8 | s[10] << 16 | (uint32_t)s[11] << 24, dados = s[12] | s[13] << 8 | s[14] << 16 | (uint32_t)s[15] << 24;
            uint32_t total = s[16] | s[17] << 8 | s[18] << 16 | (uint32_t)s[19] << 24;
            for (uint32_t i = 0; i < total && 20 + i * 16 + 16 <= n; i++) {
                const unsigned char* e = s + 20 + i * 16;
                uint32_t k = e[0] | e[1] << 8, d = e[12] | e[13] << 8 | e[14] << 16 | (uint32_t)e[15] << 24;
                if (chaves + k < n && !strcmp((const char*)s + chaves + k, "APP_VER") && dados + d + 6 <= n) {
                    snprintf(hnVersaoTexto, sizeof(hnVersaoTexto), "%.5s", (const char*)s + dados + d);
                    break;
                }
            }
        }
    }
    if (!hnVersaoTexto[0]) snprintf(hnVersaoTexto, sizeof(hnVersaoTexto), "0.00");
#endif
    // "04.24" -> "4.24"
    while (hnVersaoTexto[0] == '0' && hnVersaoTexto[1] && hnVersaoTexto[1] != '.') memmove(hnVersaoTexto, hnVersaoTexto + 1, strlen(hnVersaoTexto));
    return hnVersaoTexto;
}
static double hnVersaoNumero(const char* v) { while (*v && (*v < '0' || *v > '9')) v++; return atof(v); }

#define ATU_REPO "marconeivajp/hyperneivaps4"
static volatile int atuEstado = 0;   // 0 nada, 1 verificando, 2 tem versão nova, 3 baixando, 4 pronto, 5 erro, 6 em dia
static char atuVersao[24] = "", atuNome[160] = "", atuUrlNavegador[600] = "", atuUrlApi[300] = "", atuAviso[220] = "";
static volatile long long atuFeito = 0, atuTotal = 0;
static bool atuPerguntaAberta = false, atuJaPerguntou = false;
static int atuPerguntaSel = 0;
static uint64_t atuInicioMs = 0;
static void* atuThreadVerificar(void*) {
    char* r = NULL; size_t tam = 0;
    int st = httpGetCompleto("https://api.github.com/repos/" ATU_REPO "/releases/latest", "Accept: application/vnd.github+json\nUser-Agent: HyperNeiva", NULL, &r, &tam, NULL);
    if (st != 200 || !r) { remotoLog("ATUALIZACAO: GitHub HTTP %d", st); free(r); atuEstado = 5; return NULL; }
    char tag[40] = ""; jsonCampo(r, r + tam, "tag_name", tag, sizeof(tag));
#ifdef HN_ANDROID
    const char* extensao = ".apk";
#else
    const char* extensao = ".pkg";
#endif
    // Cada asset começa com "url": ".../releases/assets/ID", seguido de "name" e, mais adiante, "browser_download_url".
    bool achou = false;
    for (const char* p = strstr(r, "/releases/assets/"); p && !achou; p = strstr(p + 1, "/releases/assets/")) {
        const char* aspasIni = p; while (aspasIni > r && *aspasIni != '"') aspasIni--;
        const char* aspasFim = strchr(p, '"');
        const char* fim = strstr(p + 1, "/releases/assets/"); if (!fim) fim = r + tam;
        char nome[160] = "", bdu[600] = "";
        jsonCampo(p, fim, "name", nome, sizeof(nome));
        jsonCampo(p, fim, "browser_download_url", bdu, sizeof(bdu));
        size_t ln = strlen(nome), le = strlen(extensao);
        if (ln > le && !strcasecmp(nome + ln - le, extensao) && aspasFim && aspasFim > aspasIni + 1) {
            snprintf(atuUrlApi, sizeof(atuUrlApi), "%.*s", (int)(aspasFim - aspasIni - 1), aspasIni + 1);
            snprintf(atuNome, sizeof(atuNome), "%s", nome);
            snprintf(atuUrlNavegador, sizeof(atuUrlNavegador), "%s", bdu);
            achou = true;
        }
    }
    free(r);
    snprintf(atuVersao, sizeof(atuVersao), "%s", tag[0] == 'v' || tag[0] == 'V' ? tag + 1 : tag);
    double nova = hnVersaoNumero(atuVersao), atual = hnVersaoNumero(hnVersaoApp());
    remotoLog("ATUALIZACAO: atual %s, release %s, arquivo %s", hnVersaoApp(), atuVersao, achou ? atuNome : "(nenhum)");
    atuEstado = (nova > atual + 0.0001 && achou) ? 2 : 6;
    return NULL;
}
static void* atuThreadBaixar(void*) {
#ifdef HN_ANDROID
    char destino[500];
    remotoCriarPastas(REMOTO_RAIZ "/baixado");
    snprintf(destino, sizeof(destino), REMOTO_RAIZ "/baixado/%s", atuNome);
    atuFeito = 0;
    int st = httpGetCompleto(atuUrlNavegador, "User-Agent: HyperNeiva", destino, NULL, NULL, &atuFeito);
    if (st == 200) { atuEstado = 4; snprintf(atuAviso, sizeof(atuAviso), "Baixado. Confirme a instalacao na tela do Android."); hnPlatInstalarApk(destino); }
    else { atuEstado = 5; snprintf(atuAviso, sizeof(atuAviso), "Falhou o download da versao %s (HTTP %d).", atuVersao, st); }
#endif
    return NULL;
}
static void atuComecarDownload() {
#ifdef HN_ANDROID
    atuEstado = 3;
    snprintf(atuAviso, sizeof(atuAviso), "Baixando %s...", atuNome);
    if (!remotoCriarThread(atuThreadBaixar, NULL)) { atuEstado = 5; snprintf(atuAviso, sizeof(atuAviso), "Nao consegui iniciar o download."); }
#else
    // PS4: o downloader do menu GitHub (segue o redirecionamento do GitHub e instala o PKG no fim).
    extern char githubNomeDownload[128];
    extern void iniciarDownload(const char* url);
    extern MenuLevel menuAtual;
    snprintf(githubNomeDownload, sizeof(githubNomeDownload), "%s", atuNome);
    MenuLevel antes = menuAtual;
    menuAtual = MENU_BAIXAR_GITHUB_ARQUIVOS;
    iniciarDownload(atuUrlApi);
    menuAtual = antes;
    atuEstado = 4;
    snprintf(atuAviso, sizeof(atuAviso), "Baixando %s: o PS4 instala ao terminar.", atuNome);
#endif
}
// Chamado a cada quadro (controles): começa a verificar 90 s depois de abrir o app.
static void atuTick() {
    uint64_t agora = remotoAgoraMs();
    if (!atuInicioMs) atuInicioMs = agora;
    if (atuEstado == 0 && agora - atuInicioMs > 90000) {
        atuEstado = 1;
        if (!remotoCriarThread(atuThreadVerificar, NULL)) atuEstado = 5;
    }
    extern MenuLevel menuAtual;
    extern bool showOpcoes;
    if (atuEstado == 2 && !atuJaPerguntou && menuAtual == ROOT && !showOpcoes) { atuJaPerguntou = true; atuPerguntaAberta = true; atuPerguntaSel = 0; }
}
void atualizacaoVerificarAgora() { if (atuEstado != 1 && atuEstado != 3) { atuEstado = 1; atuJaPerguntou = false; if (!remotoCriarThread(atuThreadVerificar, NULL)) atuEstado = 5; } }

// ======================================================================= navegador ao lado
static bool navAberto = false, navMenuAberto = false;
static bool navSelecionado = false;   // Direita destaca o navegador; X/OK passa o controle para a página
static int navMenuSel = 0, navPedido = 0, navPedidoTipo = 0, navImeModo = 0;
static MenuLevel navMenuDono = ROOT;
static char navAviso[220] = "";
static char navUrl[600] = "";
#define NAV_X 960
#define NAV_Y 64
#define NAV_W 960
#define NAV_H 1016
void hnNavegadorAbrirLado(const char* url) {
    extern MenuLevel menuAtual;
#ifdef HN_ANDROID
    snprintf(navUrl, sizeof(navUrl), "%s", url ? url : "");
    hnPlatNavegadorAbrir(navUrl, NAV_X, NAV_Y, NAV_W, NAV_H);
    navAberto = true; navMenuAberto = false; navSelecionado = false; navMenuDono = menuAtual;
    snprintf(navAviso, sizeof(navAviso), "Direita seleciona, OK usa   Triangulo: opcoes");
#else
    (void)url;
    snprintf(msgStatus, sizeof(msgStatus), "Navegador ao lado so no Android");
    msgTimer = 200;
#endif
}
void hnNavegadorFecharLado() {
#ifdef HN_ANDROID
    if (navAberto) hnPlatNavegadorFechar();
#endif
    navAberto = false; navMenuAberto = false; navSelecionado = false;
}
bool hnNavegadorAbertoLado() { return navAberto; }
static const char* NAV_ITENS[] = {
    "Usar a pagina (Voltar devolve o controle)", "Voltar pagina", "Recarregar", "Copiar texto selecionado",
    "Colar no campo da pagina", "Colar o codigo do Telegram", "Pegar api_id e api_hash (my.telegram.org)",
    "Abrir endereco...", "Fechar navegador" };
#define NAV_N ((int)(sizeof(NAV_ITENS) / sizeof(NAV_ITENS[0])))
#ifdef HN_ANDROID
static void navJs(int tipo, const char* js) { navPedidoTipo = tipo; navPedido = hnPlatNavegadorJs(js); }
// Coloca texto no campo com foco da página (inputs e campos editáveis), avisando a página da mudança.
static void navColar(const char* texto) {
    static char js[3000], esc[2400];
    int n = 0;
    for (const char* c = texto; *c && n < (int)sizeof(esc) - 8; c++) {
        if (*c == '\\' || *c == '\'') { esc[n++] = '\\'; esc[n++] = *c; }
        else if (*c == '\n') { esc[n++] = '\\'; esc[n++] = 'n'; }
        else if (*c != '\r') esc[n++] = *c;
    }
    esc[n] = 0;
    snprintf(js, sizeof(js), "(function(t){var e=document.activeElement;if(!e)return 'sem campo';"
        "if(e.isContentEditable){document.execCommand('insertText',false,t);return 'ok';}"
        "if('value' in e){var i=e.selectionStart||e.value.length;e.value=e.value.slice(0,i)+t+e.value.slice(e.selectionEnd||i);"
        "e.dispatchEvent(new Event('input',{bubbles:true}));e.dispatchEvent(new Event('change',{bubbles:true}));return 'ok';}"
        "return 'sem campo';})('%s')", esc);
    navJs(2, js);
}
#endif
static void navAcao(int i) {
#ifdef HN_ANDROID
    navMenuAberto = false;
    if (i == 0) { hnPlatNavegadorFoco(true); snprintf(navAviso, sizeof(navAviso), "Controle na pagina. Voltar devolve ao app."); }
    else if (i == 1) hnPlatNavegadorAcao(0);
    else if (i == 2) hnPlatNavegadorAcao(1);
    else if (i == 3) navJs(1, "window.getSelection().toString()");
    else if (i == 4) {
        static char t[2048]; hnPlatAreaTransferencia(t, sizeof(t));
        if (!t[0]) snprintf(navAviso, sizeof(navAviso), "A area de transferencia esta vazia.");
        else navColar(t);
    }
    else if (i == 5) {
        extern bool tgUltimoCodigo(char* saida, int tam);
        char c[16];
        if (tgUltimoCodigo(c, sizeof(c))) { hnPlatCopiarTexto(c); navColar(c); snprintf(navAviso, sizeof(navAviso), "Codigo %s colado.", c); }
        else snprintf(navAviso, sizeof(navAviso), "Nenhum codigo na conversa aberta do Telegram.");
    }
    // O site novo mostra o api_hash mascarado (••••): os valores reais ficam nos botões de copiar (data-copy) e em
    // #api_hash_value (data-value). Eles vêm primeiro; o texto da página fica de reserva (site antigo).
    else if (i == 6) navJs(3, "(function(){var s='';var c=document.querySelectorAll('.cred');"
        "for(var k=0;k<c.length;k++){var n=c[k].querySelector('.k'),b=c[k].querySelector('[data-copy]');"
        "if(n&&b)s+=(/hash/i.test(n.textContent)?'api_hash ':'api_id ')+b.getAttribute('data-copy')+'\\n';}"
        "var h=document.getElementById('api_hash_value');if(h&&h.getAttribute('data-value'))s+='api_hash '+h.getAttribute('data-value')+'\\n';"
        "return s+'\\n'+(document.body?document.body.innerText:'');})()");
    else if (i == 7) { extern int globalUserId; if (iaAbrirTecladoBase(globalUserId, "Endereco (site)", 500, navUrl)) navImeModo = 1; }
    else hnNavegadorFecharLado();
#else
    (void)i;
#endif
}
static void navTick(int32_t usuario) {
    (void)usuario;
#ifdef HN_ANDROID
    extern MenuLevel menuAtual;
    if (navAberto && menuAtual != navMenuDono) { hnNavegadorFecharLado(); return; }
    static bool focadaAntes = false;
    bool focada = navAberto && hnPlatNavegadorFocado();
    // Voltou da página (Voltar ou Esquerda na beira): o controle fica na tela do app; Direita + OK entra de novo.
    if (focadaAntes && !focada) { navSelecionado = false; snprintf(navAviso, sizeof(navAviso), "De volta ao app. Direita seleciona, OK usa   Triangulo: opcoes"); }
    focadaAntes = focada;
    if (navImeModo) {
        static char t[600];
        int r = iaTecladoResultado(t, sizeof(t));
        if (r >= 0) {
            navImeModo = 0;
            if (r == 1 && t[0]) {
                char url[620];
                snprintf(url, sizeof(url), "%s%s", strstr(t, "://") ? "" : (strchr(t, '.') && !strchr(t, ' ') ? "https://" : "https://www.google.com/search?q="), t);
                for (char* c = url; *c; c++) if (*c == ' ') *c = '+';
                snprintf(navUrl, sizeof(navUrl), "%s", url);
                hnPlatNavegadorAbrir(navUrl, NAV_X, NAV_Y, NAV_W, NAV_H);
            }
        }
    }
    if (navPedido) {
        static char r[16384];
        int n = hnPlatNavegadorResultado(navPedido, r, sizeof(r));
        if (n >= 0) {
            static char t[16384];
            ctxJsonTexto(r, t, sizeof(t));
            int tipo = navPedidoTipo; navPedido = 0;
            if (tipo == 1) {
                if (t[0]) { hnPlatCopiarTexto(t); snprintf(navAviso, sizeof(navAviso), "Copiado: %.80s", t); }
                else snprintf(navAviso, sizeof(navAviso), "Nada selecionado. Segure o texto na pagina para selecionar.");
            }
            else if (tipo == 2) snprintf(navAviso, sizeof(navAviso), !strcmp(t, "ok") ? "Colado na pagina." : "Escolha um campo na pagina antes (Usar a pagina).");
            else if (tipo == 3) {
                // my.telegram.org/apps: "App api_id:" e "App api_hash:" seguidos dos valores.
                const char* a = strstr(t, "api_id"), *h = strstr(t, "api_hash");
                char id[24] = "", hash[40] = "";
                if (a) { a += 6; while (*a && (*a < '0' || *a > '9')) { if (*a == '\n' && a[1] == '\n') break; a++; } int k = 0; while (*a >= '0' && *a <= '9' && k < 20) id[k++] = *a++; id[k] = 0; }
                if (h) { h += 8; while (*h && !isxdigit((unsigned char)*h)) h++; int k = 0; while (isxdigit((unsigned char)*h) && k < 32) hash[k++] = *h++; hash[k] = 0; if (k != 32) hash[0] = 0; }
                if (id[0] && hash[0]) {
                    const char* e1 = chaveGravar(chaveAchar("telegram_id"), id);
                    const char* e2 = chaveGravar(chaveAchar("telegram_hash"), hash);
                    snprintf(navAviso, sizeof(navAviso), (e1 || e2) ? "Nao consegui salvar as chaves." : "Chaves do Telegram salvas: api_id %s.", id);
                }
                else snprintf(navAviso, sizeof(navAviso), "Nao achei api_id e api_hash. Abra my.telegram.org > API development tools.");
            }
        }
    }
#endif
}
static bool navControles(uint32_t novos) {
    if (!navAberto) return false;
#ifdef HN_ANDROID
    if (hnPlatNavegadorFocado()) return false;
#endif
    if (navMenuAberto) {
        if (novos & ORBIS_PAD_BUTTON_UP) navMenuSel = (navMenuSel + NAV_N - 1) % NAV_N;
        if (novos & ORBIS_PAD_BUTTON_DOWN) navMenuSel = (navMenuSel + 1) % NAV_N;
        if (novos & ORBIS_PAD_BUTTON_CROSS) navAcao(navMenuSel);
        if (novos & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_TRIANGLE)) navMenuAberto = false;
        return true;
    }
    if (novos & ORBIS_PAD_BUTTON_TRIANGLE) { navMenuAberto = true; navMenuSel = 0; return true; }
    // Direita seleciona o navegador; com ele selecionado, X/OK entra na página e Esquerda/Bolinha volta à tela.
    if (navSelecionado) {
        if (novos & ORBIS_PAD_BUTTON_CROSS) { navAcao(0); return true; }
        if (novos & (ORBIS_PAD_BUTTON_LEFT | ORBIS_PAD_BUTTON_CIRCLE)) {
            navSelecionado = false;
            snprintf(navAviso, sizeof(navAviso), "Direita seleciona, OK usa   Triangulo: opcoes");
        }
        return true;
    }
    if (novos & ORBIS_PAD_BUTTON_RIGHT) {
        navSelecionado = true;
        snprintf(navAviso, sizeof(navAviso), "Selecionado: OK usa a pagina   Esquerda volta");
        return true;
    }
    return false;
}
static void navDesenhar(uint32_t* p) {
    if (!navAberto) return;
    ctxCaixa(p, NAV_X, 0, NAV_W, NAV_Y, navSelecionado ? 0xFF1D4ED8 : 0xFF1F2937);
    if (navSelecionado) ctxCaixa(p, NAV_X - 10, 0, 10, 1080, 0xFF60A5FA);   // faixa de destaque à esquerda da página
    desenharTexto(p, "NAVEGADOR", 24, NAV_X + 20, 18, navSelecionado ? 0xFFFFFFFF : 0xFF60A5FA);
    desenharTexto(p, navAviso[0] ? navAviso : "Triangulo: opcoes", 18, NAV_X + 170, 22, 0xFFE5E7EB);
    if (!navMenuAberto) return;
    int x = 120, y = 180, w = 760, h = 70 + NAV_N * 62;
    ctxCaixa(p, x, y, w, h, 0xF0111827);
    ctxBorda(p, x, y, w, h, 0xFF60A5FA, 3);
    desenharTexto(p, "Navegador - opcoes", 28, x + 30, y + 20, 0xFFFFFFFF);
    for (int i = 0; i < NAV_N; i++) {
        int yy = y + 70 + i * 62;
        if (i == navMenuSel) ctxCaixa(p, x + 16, yy, w - 32, 54, 0xFF1D4ED8);
        desenharTexto(p, NAV_ITENS[i], 24, x + 36, yy + 14, i == navMenuSel ? 0xFFFFFFFF : 0xFFD1D5DB);
    }
}

// ======================================================================= controles (Extra > Controles)
enum { APA_ESTE = 0, APA_PC, APA_HYPER, APA_ROKU, APA_DLNA };
struct Aparelho { int tipo; char nome[96]; char ip[64]; int porta; char controle[300]; bool salvo; };
#define APA_MAX 40
static Aparelho apa[APA_MAX];
static int apaN = 0, apaSel = 0, ctlFoco = 0, ctlAcao = 0, ctlImeModo = 0, ctlEntradaN = 0, ctlEntradaSel = 0;
static bool ctlEntradasAbertas = false, ctlEspelho = false;
static volatile bool ctlProcurando = false;
static char ctlAviso[240] = "";
static char ctlEntradaId[16][160], ctlEntradaNome[16][96];
static pthread_mutex_t apaTrava = PTHREAD_MUTEX_INITIALIZER;
#define APA_ARQ REMOTO_RAIZ "/configuracao/controles_aparelhos.txt"

struct CtlAcao { const char* nome; const char* cmd; };
// Este aparelho (Android). cmd: comandos da rota /aparelho.
static const CtlAcao CTL_ESTE[] = {
    { "Volume +", "vol_mais" }, { "Volume -", "vol_menos" }, { "Mudo", "mudo" }, { "Play / Pausa", "midia_play" },
    { "Anterior", "midia_ant" }, { "Proxima", "midia_prox" }, { "Parar", "midia_parar" }, { "Voltar 10 s", "midia_volta" },
    { "Avancar 10 s", "midia_avanca" }, { "Entradas (HDMI, TV)", "entradas" }, { "Configuracoes", "config" }, { "Wi-Fi", "config_wifi" },
    { "Bluetooth", "config_bt" }, { "Som", "config_som" }, { "Tela e imagem", "config_tela" }, { "Apps instalados", "apps" },
    { "Tela inicial", "inicio" } };
// PC (HyperNeivaPC): teclas virtuais do Windows.
static const CtlAcao CTL_PC[] = {
    { "Volume +", "175" }, { "Volume -", "174" }, { "Mudo", "173" }, { "Play / Pausa", "179" }, { "Anterior", "177" }, { "Proxima", "176" },
    { "Parar", "178" }, { "Cima", "38" }, { "Baixo", "40" }, { "Esquerda", "37" }, { "Direita", "39" }, { "Enter", "13" },
    { "Esc", "27" }, { "Espaco", "32" }, { "Tab", "9" }, { "Apagar", "8" }, { "Tela cheia (F11)", "122" }, { "Alt + Tab", "alt_tab" },
    { "Fechar janela (Alt+F4)", "alt_f4" }, { "Menu Iniciar", "91" }, { "Area de trabalho (Win+D)", "win_d" }, { "Bloquear (Win+L)", "win_l" },
    { "Digitar texto", "texto" } };
// Outro Hyper Neiva (celular, TV, PS4).
static const CtlAcao CTL_HYPER[] = {
    { "Volume +", "vol_mais" }, { "Volume -", "vol_menos" }, { "Mudo", "mudo" }, { "Play / Pausa", "midia_play" }, { "Anterior", "midia_ant" },
    { "Proxima", "midia_prox" }, { "Parar", "midia_parar" }, { "Controle inteiro (espelhar)", "espelho" }, { "Digitar texto", "texto" },
    { "Entradas da TV", "entradas" }, { "Configuracoes", "config" }, { "Tela inicial", "inicio" } };
// Roku (ECP, porta 8060).
static const CtlAcao CTL_ROKU[] = {
    { "Ligar / Desligar", "Power" }, { "Desligar", "PowerOff" }, { "Volume +", "VolumeUp" }, { "Volume -", "VolumeDown" }, { "Mudo", "VolumeMute" },
    { "Canal +", "ChannelUp" }, { "Canal -", "ChannelDown" }, { "TV (antena)", "InputTuner" }, { "HDMI 1", "InputHDMI1" }, { "HDMI 2", "InputHDMI2" },
    { "HDMI 3", "InputHDMI3" }, { "AV", "InputAV1" }, { "Inicio", "Home" }, { "Voltar", "Back" }, { "OK", "Select" }, { "Cima", "Up" },
    { "Baixo", "Down" }, { "Esquerda", "Left" }, { "Direita", "Right" }, { "Play / Pausa", "Play" }, { "Voltar video", "Rev" },
    { "Avancar video", "Fwd" }, { "Digitar texto", "texto" } };
// TV ou caixa DLNA/UPnP (RenderingControl e AVTransport).
static const CtlAcao CTL_DLNA[] = {
    { "Volume +", "vol_mais" }, { "Volume -", "vol_menos" }, { "Mudo", "mudo" }, { "Play", "Play" }, { "Pausa", "Pause" }, { "Parar", "Stop" },
    { "Proxima", "Next" }, { "Anterior", "Previous" } };
static const CtlAcao* ctlLista(int tipo, int* n) {
#define CTL_N(a) ((int)(sizeof(a) / sizeof(a[0])))
    if (tipo == APA_ESTE) { *n = CTL_N(CTL_ESTE); return CTL_ESTE; }
    if (tipo == APA_PC) { *n = CTL_N(CTL_PC); return CTL_PC; }
    if (tipo == APA_HYPER) { *n = CTL_N(CTL_HYPER); return CTL_HYPER; }
    if (tipo == APA_ROKU) { *n = CTL_N(CTL_ROKU); return CTL_ROKU; }
    *n = CTL_N(CTL_DLNA); return CTL_DLNA;
}
static const char* ctlTipoNome(int t) { return t == APA_ESTE ? "Este aparelho" : t == APA_PC ? "PC" : t == APA_HYPER ? "Hyper Neiva" : t == APA_ROKU ? "Roku" : "TV / som DLNA"; }

static void apaSalvar() {
    remotoCriarPastas(REMOTO_RAIZ "/configuracao");
    FILE* f = fopen(APA_ARQ, "w");
    if (!f) return;
    for (int i = 0; i < apaN; i++) if (apa[i].salvo) fprintf(f, "%d|%s|%s|%d|%s\n", apa[i].tipo, apa[i].nome, apa[i].ip, apa[i].porta, apa[i].controle);
    fclose(f);
}
static int apaAdicionar(int tipo, const char* nome, const char* ip, int porta, const char* controle, bool salvo) {
    pthread_mutex_lock(&apaTrava);
    int achou = -1;
    for (int i = 0; i < apaN; i++) if (apa[i].tipo == tipo && !strcmp(apa[i].ip, ip) && apa[i].porta == porta) achou = i;
    if (achou < 0 && apaN < APA_MAX) {
        achou = apaN++;
        memset(&apa[achou], 0, sizeof(Aparelho));
        apa[achou].tipo = tipo; apa[achou].porta = porta;
        snprintf(apa[achou].ip, sizeof(apa[achou].ip), "%s", ip);
    }
    if (achou >= 0) {
        if (nome && nome[0]) snprintf(apa[achou].nome, sizeof(apa[achou].nome), "%s", nome);
        if (controle && controle[0]) snprintf(apa[achou].controle, sizeof(apa[achou].controle), "%s", controle);
        if (salvo) apa[achou].salvo = true;
    }
    pthread_mutex_unlock(&apaTrava);
    return achou;
}
static void apaCarregar() {
    pthread_mutex_lock(&apaTrava);
    apaN = 0;
    memset(&apa[apaN], 0, sizeof(Aparelho)); apa[apaN].tipo = APA_ESTE; snprintf(apa[apaN].nome, sizeof(apa[0].nome), "Este aparelho"); apaN++;
    memset(&apa[apaN], 0, sizeof(Aparelho)); apa[apaN].tipo = APA_PC; snprintf(apa[apaN].nome, sizeof(apa[0].nome), "PC (HyperNeivaPC.exe)"); apaN++;
    pthread_mutex_unlock(&apaTrava);
    FILE* f = fopen(APA_ARQ, "r");
    if (!f) return;
    char l[600];
    while (fgets(l, sizeof(l), f)) {
        l[strcspn(l, "\r\n")] = 0;
        char* c[5] = { l, NULL, NULL, NULL, NULL };
        for (int k = 1; k < 5; k++) { c[k] = c[k - 1] ? strchr(c[k - 1], '|') : NULL; if (c[k]) *c[k]++ = 0; }
        if (!c[2]) continue;
        apaAdicionar(atoi(c[0]), c[1], c[2], c[3] ? atoi(c[3]) : 0, c[4] ? c[4] : "", true);
    }
    fclose(f);
}

// Descobre aparelhos por SSDP (M-SEARCH) por 4 s; depois busca o nome de cada um.
static void ctlUrlPartes(const char* url, char* host, int th, int* porta, char* caminho, int tc) {
    const char* h = strstr(url, "://"); h = h ? h + 3 : url;
    const char* barra = strchr(h, '/');
    const char* dois = strchr(h, ':');
    int lh = (int)((dois && (!barra || dois < barra)) ? dois - h : (barra ? barra - h : (int)strlen(h)));
    snprintf(host, th, "%.*s", lh, h);
    *porta = (dois && (!barra || dois < barra)) ? atoi(dois + 1) : 80;
    snprintf(caminho, tc, "%s", barra ? barra : "/");
}
static void ctlXmlCampo(const char* xml, const char* tag, char* saida, int tam) {
    saida[0] = 0;
    char a[64]; snprintf(a, sizeof(a), "<%s>", tag);
    const char* p = strstr(xml, a); if (!p) return;
    p += strlen(a);
    const char* f = strchr(p, '<'); if (!f) return;
    snprintf(saida, tam, "%.*s", (int)(f - p), p);
}
// GET HTTP simples para a rede local, com 2 s de limite (as descrições UPnP; um aparelho mudo não trava a busca).
static int ctlHttpRapido(const char* url, char* saida, int max) {
    char host[64], cam[300]; int porta;
    ctlUrlPartes(url, host, sizeof(host), &porta, cam, sizeof(cam));
    saida[0] = 0;
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return -1;
    struct timeval tv = { 2, 0 };
    setsockopt(s, SOL_SOCKET, HN_SO_RCVTIMEO, (const char*)&tv, sizeof(tv));
#ifdef SO_SNDTIMEO
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&tv, sizeof(tv));
#endif
    struct sockaddr_in d; memset(&d, 0, sizeof(d));
    d.sin_family = AF_INET; d.sin_port = htons((uint16_t)porta);
    unsigned a, b, c, e;
    if (sscanf(host, "%u.%u.%u.%u", &a, &b, &c, &e) != 4) { close(s); return -1; }
    d.sin_addr.s_addr = htonl((a << 24) | (b << 16) | (c << 8) | e);
    if (connect(s, (struct sockaddr*)&d, sizeof(d)) != 0) { close(s); return -1; }
    char ped[512];
    int n = snprintf(ped, sizeof(ped), "GET %s HTTP/1.0\r\nHost: %s:%d\r\nConnection: close\r\n\r\n", cam, host, porta);
    send(s, ped, n, 0);
    int total = 0, r;
    uint64_t fim = remotoAgoraMs() + 3000;
    while (total < max - 1 && (r = recv(s, saida + total, max - 1 - total, 0)) > 0 && remotoAgoraMs() < fim) total += r;
    saida[total] = 0;
    close(s);
    return total;
}
static void* ctlThreadProcurar(void*) {
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    char meu[64] = ""; remotoMeuIp(meu, sizeof(meu));
    if (s >= 0) {
        struct sockaddr_in d; memset(&d, 0, sizeof(d));
        d.sin_family = AF_INET; d.sin_port = htons(1900); d.sin_addr.s_addr = htonl(0xEFFFFFFAu);   // 239.255.255.250
        const char* buscas[] = { "ssdp:all", "roku:ecp", "urn:schemas-upnp-org:service:RenderingControl:1", "urn:schemas-upnp-org:device:MediaRenderer:1" };
        for (int k = 0; k < 4; k++) {
            char m[300];
            int n = snprintf(m, sizeof(m), "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\nST: %s\r\n\r\n", buscas[k]);
            sendto(s, m, n, 0, (struct sockaddr*)&d, sizeof(d));
        }
        struct timeval tv = { 0, 300000 };
        setsockopt(s, SOL_SOCKET, HN_SO_RCVTIMEO, (const char*)&tv, sizeof(tv));
        uint64_t fim = remotoAgoraMs() + 4000;
        static char locs[APA_MAX][300]; static int tiposLoc[APA_MAX]; int nl = 0;
        while (remotoAgoraMs() < fim) {
            char r[1500];
            int n = recv(s, r, sizeof(r) - 1, 0);
            if (n <= 0) continue;
            r[n] = 0;
            char loc[300] = "", st[200] = "", serv[200] = "";
            for (char* l = r; l && *l; ) {
                char* e = strstr(l, "\r\n"); if (e) *e = 0;
                if (!strncasecmp(l, "LOCATION:", 9)) { const char* v = l + 9; while (*v == ' ') v++; snprintf(loc, sizeof(loc), "%s", v); }
                else if (!strncasecmp(l, "ST:", 3)) { const char* v = l + 3; while (*v == ' ') v++; snprintf(st, sizeof(st), "%s", v); }
                else if (!strncasecmp(l, "SERVER:", 7)) { const char* v = l + 7; while (*v == ' ') v++; snprintf(serv, sizeof(serv), "%s", v); }
                l = e ? e + 2 : NULL;
            }
            if (!loc[0]) continue;
            char host[64], cam[200]; int porta;
            ctlUrlPartes(loc, host, sizeof(host), &porta, cam, sizeof(cam));
            int tipo = strstr(serv, "HyperNeiva") ? APA_HYPER : strstr(st, "roku") ? APA_ROKU : (strstr(st, "RenderingControl") || strstr(st, "MediaRenderer")) ? APA_DLNA : -1;
            if (tipo < 0 || (tipo == APA_HYPER && !strcmp(host, meu))) continue;
            bool repetido = false;
            for (int i = 0; i < nl; i++) if (!strcmp(locs[i], loc) || (tiposLoc[i] == tipo && strstr(locs[i], host))) repetido = true;
            if (repetido || nl >= APA_MAX) continue;
            snprintf(locs[nl], sizeof(locs[0]), "%s", loc); tiposLoc[nl] = tipo; nl++;
        }
        close(s);
        // Primeiro aparecem todos (nome provisório); depois cada um ganha o nome da descrição.
        for (int i = 0; i < nl; i++) {
            char host[64], cam[200]; int porta;
            ctlUrlPartes(locs[i], host, sizeof(host), &porta, cam, sizeof(cam));
            char nome[96]; snprintf(nome, sizeof(nome), "%s %s", ctlTipoNome(tiposLoc[i]), host);
            apaAdicionar(tiposLoc[i], nome, host, tiposLoc[i] == APA_HYPER ? REMOTO_PORTA : tiposLoc[i] == APA_ROKU ? 8060 : porta, "", false);
        }
        snprintf(ctlAviso, sizeof(ctlAviso), nl ? "%d aparelho(s) na rede. Buscando os nomes..." : "Nenhum aparelho respondeu. Adicione pelo IP (Quadrado).", nl);
        ctlProcurando = false;
        static char xml[65536];
        for (int i = 0; i < nl; i++) {
            char host[64], cam[200]; int porta;
            ctlUrlPartes(locs[i], host, sizeof(host), &porta, cam, sizeof(cam));
            char* x = xml;
            char nome[96] = "", modelo[96] = "", controle[300] = "";
            if (ctlHttpRapido(locs[i], xml, sizeof(xml)) > 0) {
                ctlXmlCampo(x, "friendlyName", nome, sizeof(nome));
                ctlXmlCampo(x, "modelName", modelo, sizeof(modelo));
                if (tiposLoc[i] == APA_DLNA) {
                    // controlURL do RenderingControl e do AVTransport ("rc|av"), relativos à base.
                    char rc[200] = "", av[200] = "";
                    const char* p = strstr(x, "service:RenderingControl"); if (p) ctlXmlCampo(p, "controlURL", rc, sizeof(rc));
                    p = strstr(x, "service:AVTransport"); if (p) ctlXmlCampo(p, "controlURL", av, sizeof(av));
                    snprintf(controle, sizeof(controle), "%s|%s", rc, av);
                }
            }
            if (!nome[0]) snprintf(nome, sizeof(nome), "%s %s", ctlTipoNome(tiposLoc[i]), host);
            if (modelo[0] && !strstr(nome, modelo) && strlen(nome) + strlen(modelo) < 90) { strcat(nome, " - "); strcat(nome, modelo); }
            int portaUsar = tiposLoc[i] == APA_HYPER ? REMOTO_PORTA : tiposLoc[i] == APA_ROKU ? 8060 : porta;
            apaAdicionar(tiposLoc[i], nome, host, portaUsar, controle, false);
        }
        if (nl) snprintf(ctlAviso, sizeof(ctlAviso), "Busca terminada: %d aparelho(s).", nl);
    }
    else snprintf(ctlAviso, sizeof(ctlAviso), "Nao consegui procurar na rede.");
    ctlProcurando = false;
    return NULL;
}
static void ctlProcurar() {
    if (ctlProcurando) return;
    ctlProcurando = true;
    snprintf(ctlAviso, sizeof(ctlAviso), "Procurando aparelhos na rede...");
    if (!remotoCriarThread(ctlThreadProcurar, NULL)) ctlProcurando = false;
}

// ---- envio dos comandos (thread, para a tela não travar esperando a rede)
struct CtlPedido { int tipo; char ip[64]; int porta; char controle[300]; char cmd[64]; char texto[600]; };
static CtlPedido ctlFila[32];
static int ctlFilaN = 0;
static pthread_mutex_t ctlFilaTrava = PTHREAD_MUTEX_INITIALIZER;
static volatile bool ctlEnviando = false;
static int ctlSoap(const char* ip, int porta, const char* caminho, const char* servico, const char* acao, const char* args, char** resp) {
    char url[400]; snprintf(url, sizeof(url), "http://%s:%d%s%s", ip, porta, caminho[0] == '/' ? "" : "/", caminho);
    char corpo[1200];
    snprintf(corpo, sizeof(corpo), "<?xml version=\"1.0\" encoding=\"utf-8\"?><s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
        "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:%s xmlns:u=\"urn:schemas-upnp-org:service:%s:1\">"
        "<InstanceID>0</InstanceID>%s</u:%s></s:Body></s:Envelope>", acao, servico, args, acao);
    char cab[200]; snprintf(cab, sizeof(cab), "SOAPACTION: \"urn:schemas-upnp-org:service:%s:1#%s\"", servico, acao);
    size_t tam = 0; char* r = NULL;
    int st = iaHttpPost(url, cab, "text/xml; charset=\"utf-8\"", corpo, strlen(corpo), &r, &tam);
    if (resp) *resp = r; else free(r);
    return st;
}
static void ctlExecutar(const CtlPedido* q) {
    char url[800]; char* r = NULL; size_t tr = 0; int st = 0;
    if (q->tipo == APA_PC) {
        if (!pcOnline()) { snprintf(ctlAviso, sizeof(ctlAviso), "O PC nao esta conectado: abra o HyperNeivaPC.exe no PC."); return; }
        char l[700];
        if (!strcmp(q->cmd, "texto")) { snprintf(l, sizeof(l), "texto\t%s", q->texto); pcPedir(l); }
        else if (!strcmp(q->cmd, "alt_tab") || !strcmp(q->cmd, "alt_f4") || !strcmp(q->cmd, "win_d") || !strcmp(q->cmd, "win_l")) {
            int mod = q->cmd[0] == 'a' ? 18 : 91, tecla = !strcmp(q->cmd, "alt_tab") ? 9 : !strcmp(q->cmd, "alt_f4") ? 115 : !strcmp(q->cmd, "win_d") ? 68 : 76;
            snprintf(l, sizeof(l), "tecla\t%d\t1", mod); pcPedir(l);
            snprintf(l, sizeof(l), "tecla\t%d\t1", tecla); pcPedir(l);
            snprintf(l, sizeof(l), "tecla\t%d\t0", tecla); pcPedir(l);
            snprintf(l, sizeof(l), "tecla\t%d\t0", mod); pcPedir(l);
        }
        else { snprintf(l, sizeof(l), "tecla\t%s\t1", q->cmd); pcPedir(l); snprintf(l, sizeof(l), "tecla\t%s\t0", q->cmd); pcPedir(l); }
        snprintf(ctlAviso, sizeof(ctlAviso), "Enviado ao PC.");
        return;
    }
    if (q->tipo == APA_HYPER) {
        if (!strcmp(q->cmd, "texto")) {
            snprintf(url, sizeof(url), "http://%s:%d/t", q->ip, q->porta);
            st = iaHttpPost(url, "", "text/plain; charset=utf-8", q->texto, strlen(q->texto), &r, &tr);
            snprintf(ctlAviso, sizeof(ctlAviso), st == 200 && r && strstr(r, "true") ? "Texto enviado." : "O outro aparelho precisa estar com o teclado aberto (HTTP %d).", st);
        }
        else if (!strncmp(q->cmd, "botoes", 6)) {
            snprintf(url, sizeof(url), "http://%s:%d/b?%s", q->ip, q->porta, q->texto);
            st = iaHttpGet(url, &r, &tr);
            if (st != 200) snprintf(ctlAviso, sizeof(ctlAviso), "Sem resposta de %s (HTTP %d).", q->ip, st);
        }
        else {
            snprintf(url, sizeof(url), "http://%s:%d/aparelho?c=%s%s%s", q->ip, q->porta, q->cmd, q->texto[0] ? "&v=" : "", q->texto);
            st = iaHttpGet(url, &r, &tr);
            if (st == 200 && r && strstr(r, "\"ok\":true")) snprintf(ctlAviso, sizeof(ctlAviso), "Feito em %s.", q->ip);
            else if (st == 200) snprintf(ctlAviso, sizeof(ctlAviso), "O aparelho nao suporta isso (o PS4 nao tem volume pelo app).");
            else snprintf(ctlAviso, sizeof(ctlAviso), "Sem resposta de %s (HTTP %d). O Hyper Neiva esta aberto la?", q->ip, st);
            if (!strcmp(q->cmd, "entradas") && st == 200 && r) {
                // "id\tnome\n" por entrada, no corpo da resposta depois da primeira linha.
                pthread_mutex_lock(&apaTrava);
                ctlEntradaN = 0;
                const char* p = strchr(r, '\n');
                while (p && *++p && ctlEntradaN < 16) {
                    const char* tab = strchr(p, '\t'); const char* fim = strchr(p, '\n'); if (!fim) fim = p + strlen(p);
                    if (tab && tab < fim) {
                        snprintf(ctlEntradaId[ctlEntradaN], sizeof(ctlEntradaId[0]), "%.*s", (int)(tab - p), p);
                        snprintf(ctlEntradaNome[ctlEntradaN], sizeof(ctlEntradaNome[0]), "%.*s", (int)(fim - tab - 1), tab + 1);
                        ctlEntradaN++;
                    }
                    p = *fim ? fim : NULL;
                }
                pthread_mutex_unlock(&apaTrava);
                if (ctlEntradaN) { ctlEntradasAbertas = true; ctlEntradaSel = 0; }
                else snprintf(ctlAviso, sizeof(ctlAviso), "Esse aparelho nao tem entradas de TV.");
            }
        }
        free(r);
        return;
    }
    if (q->tipo == APA_ROKU) {
        if (!strcmp(q->cmd, "texto")) {
            for (const char* c = q->texto; *c; c++) {
                char ch[8]; if (*c == ' ') snprintf(ch, sizeof(ch), "%%20"); else if (isalnum((unsigned char)*c)) snprintf(ch, sizeof(ch), "%c", *c); else snprintf(ch, sizeof(ch), "%%%02X", (unsigned char)*c);
                snprintf(url, sizeof(url), "http://%s:%d/keypress/Lit_%s", q->ip, q->porta, ch);
                st = iaHttpPost(url, "", "text/plain", "", 0, &r, &tr); free(r); r = NULL;
            }
        }
        else {
            snprintf(url, sizeof(url), "http://%s:%d/keypress/%s", q->ip, q->porta, q->cmd);
            st = iaHttpPost(url, "", "text/plain", "", 0, &r, &tr); free(r);
        }
        snprintf(ctlAviso, sizeof(ctlAviso), st == 200 ? "Enviado ao Roku." : "O Roku nao respondeu (HTTP %d). Ative o controle pela rede nele.", st);
        return;
    }
    if (q->tipo == APA_DLNA) {
        char rc[200] = "", av[200] = "";
        const char* bar = strchr(q->controle, '|');
        if (bar) { snprintf(rc, sizeof(rc), "%.*s", (int)(bar - q->controle), q->controle); snprintf(av, sizeof(av), "%s", bar + 1); }
        if (!strncmp(q->cmd, "vol_", 4)) {
            if (!rc[0]) { snprintf(ctlAviso, sizeof(ctlAviso), "Esse aparelho nao aceita volume pela rede."); return; }
            st = ctlSoap(q->ip, q->porta, rc, "RenderingControl", "GetVolume", "<Channel>Master</Channel>", &r);
            int v = -1; if (st == 200 && r) { const char* p = strstr(r, "CurrentVolume>"); if (p) v = atoi(p + 14); }
            free(r); r = NULL;
            if (v < 0) { snprintf(ctlAviso, sizeof(ctlAviso), "Nao li o volume (HTTP %d).", st); return; }
            v += !strcmp(q->cmd, "vol_mais") ? 4 : -4; if (v < 0) v = 0; if (v > 100) v = 100;
            char a[120]; snprintf(a, sizeof(a), "<Channel>Master</Channel><DesiredVolume>%d</DesiredVolume>", v);
            st = ctlSoap(q->ip, q->porta, rc, "RenderingControl", "SetVolume", a, NULL);
            snprintf(ctlAviso, sizeof(ctlAviso), st == 200 ? "Volume %d." : "A TV recusou o volume (HTTP %d).", st == 200 ? v : st);
        }
        else if (!strcmp(q->cmd, "mudo")) {
            if (!rc[0]) { snprintf(ctlAviso, sizeof(ctlAviso), "Esse aparelho nao aceita mudo pela rede."); return; }
            st = ctlSoap(q->ip, q->porta, rc, "RenderingControl", "GetMute", "<Channel>Master</Channel>", &r);
            bool mudo = st == 200 && r && (strstr(r, "CurrentMute>1") || strstr(r, "CurrentMute>true"));
            free(r); r = NULL;
            char a[120]; snprintf(a, sizeof(a), "<Channel>Master</Channel><DesiredMute>%d</DesiredMute>", mudo ? 0 : 1);
            st = ctlSoap(q->ip, q->porta, rc, "RenderingControl", "SetMute", a, NULL);
            snprintf(ctlAviso, sizeof(ctlAviso), st == 200 ? (mudo ? "Som ligado." : "Mudo.") : "A TV recusou (HTTP %d).", st);
        }
        else {
            if (!av[0]) { snprintf(ctlAviso, sizeof(ctlAviso), "Esse aparelho nao aceita play/pausa pela rede."); return; }
            st = ctlSoap(q->ip, q->porta, av, "AVTransport", q->cmd, !strcmp(q->cmd, "Play") ? "<Speed>1</Speed>" : "", NULL);
            snprintf(ctlAviso, sizeof(ctlAviso), st == 200 ? "Feito." : "O aparelho recusou (HTTP %d).", st);
        }
        return;
    }
}
static void* ctlThreadEnvio(void*) {
    for (;;) {
        CtlPedido q;
        pthread_mutex_lock(&ctlFilaTrava);
        if (!ctlFilaN) { ctlEnviando = false; pthread_mutex_unlock(&ctlFilaTrava); return NULL; }
        q = ctlFila[0];
        memmove(ctlFila, ctlFila + 1, sizeof(CtlPedido) * (ctlFilaN - 1));
        ctlFilaN--;
        pthread_mutex_unlock(&ctlFilaTrava);
        ctlExecutar(&q);
    }
}
static void ctlEnfileirar(const Aparelho* a, const char* cmd, const char* texto) {
    pthread_mutex_lock(&ctlFilaTrava);
    // Botões do espelho: só o estado mais novo importa.
    if (!strncmp(cmd, "botoes", 6)) for (int i = 0; i < ctlFilaN; i++) if (!strncmp(ctlFila[i].cmd, "botoes", 6) && !strstr(ctlFila[i].texto, "t=") ) { memmove(ctlFila + i, ctlFila + i + 1, sizeof(CtlPedido) * (ctlFilaN - i - 1)); ctlFilaN--; i--; }
    if (ctlFilaN < 32) {
        CtlPedido* q = &ctlFila[ctlFilaN++];
        memset(q, 0, sizeof(*q));
        q->tipo = a->tipo; q->porta = a->porta;
        snprintf(q->ip, sizeof(q->ip), "%s", a->ip);
        snprintf(q->controle, sizeof(q->controle), "%s", a->controle);
        snprintf(q->cmd, sizeof(q->cmd), "%s", cmd);
        snprintf(q->texto, sizeof(q->texto), "%s", texto ? texto : "");
    }
    bool iniciar = !ctlEnviando;
    if (iniciar) ctlEnviando = true;
    pthread_mutex_unlock(&ctlFilaTrava);
    if (iniciar && !remotoCriarThread(ctlThreadEnvio, NULL)) ctlEnviando = false;
}

// Comandos deste aparelho (também o que chega pela rota /aparelho). Devolve false se não houver suporte.
static bool ctlLocal(const char* c, const char* v, char* extra, int tamExtra) {
    if (extra && tamExtra) extra[0] = 0;
#ifdef HN_ANDROID
    if (!strcmp(c, "vol_mais")) hnPlatVolume(1);
    else if (!strcmp(c, "vol_menos")) hnPlatVolume(-1);
    else if (!strcmp(c, "mudo")) hnPlatVolume(0);
    else if (!strcmp(c, "midia_play")) hnPlatTeclaMidia(85);
    else if (!strcmp(c, "midia_parar")) hnPlatTeclaMidia(86);
    else if (!strcmp(c, "midia_prox")) hnPlatTeclaMidia(87);
    else if (!strcmp(c, "midia_ant")) hnPlatTeclaMidia(88);
    else if (!strcmp(c, "midia_volta")) hnPlatTeclaMidia(89);
    else if (!strcmp(c, "midia_avanca")) hnPlatTeclaMidia(90);
    else if (!strcmp(c, "config")) hnPlatAbrirConfiguracoes("");
    else if (!strcmp(c, "config_wifi")) hnPlatAbrirConfiguracoes("android.settings.WIFI_SETTINGS");
    else if (!strcmp(c, "config_bt")) hnPlatAbrirConfiguracoes("android.settings.BLUETOOTH_SETTINGS");
    else if (!strcmp(c, "config_som")) hnPlatAbrirConfiguracoes("android.settings.SOUND_SETTINGS");
    else if (!strcmp(c, "config_tela")) hnPlatAbrirConfiguracoes("android.settings.DISPLAY_SETTINGS");
    else if (!strcmp(c, "inicio")) hnPlatIrParaInicio();
    else if (!strcmp(c, "entrada") && v) return hnPlatTrocarEntrada(v);
    else if (!strcmp(c, "entradas")) { if (extra) hnPlatEntradas(extra, tamExtra); return extra && extra[0]; }
    else return false;
    return true;
#else
    (void)c; (void)v;
    return false;
#endif
}
// Rota do servidor: GET /aparelho?c=comando[&v=valor]
static bool aparelhoRota(int fd, const char* query) {
    char c[40] = "", v[200] = "";
    remotoParam(query, "c", c, sizeof(c));
    remotoParam(query, "v", v, sizeof(v));
    if (!strcmp(c, "info")) {
        char j[300];
#ifdef HN_ANDROID
        snprintf(j, sizeof(j), "{\"ok\":true,\"versao\":\"%s\",\"volume\":%d,\"android\":true}", hnVersaoApp(), hnPlatVolumeAtual());
#else
        snprintf(j, sizeof(j), "{\"ok\":true,\"versao\":\"%s\",\"android\":false}", hnVersaoApp());
#endif
        return remotoJson(fd, "200 OK", j);
    }
    static char extra[4096];
    bool ok = ctlLocal(c, v, extra, sizeof(extra));
    if (!strcmp(c, "entradas")) {
        static char corpo[4200];
        int n = snprintf(corpo, sizeof(corpo), "{\"ok\":%s}\n", ok ? "true" : "false");
        // id\tnome por linha (o tipo fica de fora).
        for (const char* p = extra; *p && n < (int)sizeof(corpo) - 200; ) {
            const char* fim = strchr(p, '\n'); if (!fim) fim = p + strlen(p);
            const char* t1 = (const char*)memchr(p, '\t', fim - p);
            const char* t2 = t1 ? (const char*)memchr(t1 + 1, '\t', fim - t1 - 1) : NULL;
            if (t1) n += snprintf(corpo + n, sizeof(corpo) - n, "%.*s\n", (int)((t2 ? t2 : fim) - p), p);
            p = *fim ? fim + 1 : fim;
        }
        return remotoResponder(fd, "200 OK", "text/plain; charset=utf-8", corpo, n);
    }
    return remotoJson(fd, "200 OK", ok ? "{\"ok\":true}" : "{\"ok\":false}");
}

void controlesAbrir() {
    extern MenuLevel menuAtual;
    apaCarregar();
    apaSel = 0; ctlFoco = 0; ctlAcao = 0; ctlEntradasAbertas = false; ctlEspelho = false;
    ctlAviso[0] = 0;
    menuAtual = MENU_CONTROLES;
    ctlProcurar();
}
static void ctlAbrirEntradasLocal() {
#ifdef HN_ANDROID
    static char e[4096];
    hnPlatEntradas(e, sizeof(e));
    ctlEntradaN = 0;
    for (char* p = e; *p && ctlEntradaN < 16; ) {
        char* fim = strchr(p, '\n'); if (fim) *fim = 0;
        char* t1 = strchr(p, '\t');
        if (t1) {
            *t1 = 0; char* t2 = strchr(t1 + 1, '\t'); if (t2) *t2 = 0;
            snprintf(ctlEntradaId[ctlEntradaN], sizeof(ctlEntradaId[0]), "%s", p);
            snprintf(ctlEntradaNome[ctlEntradaN], sizeof(ctlEntradaNome[0]), "%s", t1 + 1);
            ctlEntradaN++;
        }
        if (!fim) break;
        p = fim + 1;
    }
    if (ctlEntradaN) { ctlEntradasAbertas = true; ctlEntradaSel = 0; }
    else snprintf(ctlAviso, sizeof(ctlAviso), "Este aparelho nao e uma TV com entradas (HDMI).");
#endif
}
static void ctlAcionar(int i) {
    Aparelho a = apa[apaSel];
    int n; const CtlAcao* l = ctlLista(a.tipo, &n);
    if (i < 0 || i >= n) return;
    const char* cmd = l[i].cmd;
    if (!strcmp(cmd, "texto")) { extern int globalUserId; if (iaAbrirTecladoBase(globalUserId, "Texto para digitar no aparelho", 500, NULL)) ctlImeModo = 1; return; }
    if (a.tipo == APA_ESTE) {
        if (!strcmp(cmd, "entradas")) { ctlAbrirEntradasLocal(); return; }
        if (!strcmp(cmd, "apps")) { extern void appsAbrir(); appsAbrir(); return; }
        if (!ctlLocal(cmd, NULL, NULL, 0)) snprintf(ctlAviso, sizeof(ctlAviso), "No PS4 o volume e a midia ficam no menu do sistema (botao PS).");
        else snprintf(ctlAviso, sizeof(ctlAviso), "%s", l[i].nome);
        return;
    }
    if (a.tipo == APA_HYPER && !strcmp(cmd, "espelho")) { ctlEspelho = true; snprintf(ctlAviso, sizeof(ctlAviso), "Espelhando o controle em %s. Segure O por 2 s para sair.", a.nome); return; }
    ctlEnfileirar(&a, cmd, NULL);
}

// Espelho: o que se aperta aqui vai para o outro Hyper Neiva (/b). Segurar Bolinha 2 s sai.
static uint32_t ctlEspelhoUltimo = 0;
static uint64_t ctlBolinhaDesde = 0, ctlEspelhoEnviadoMs = 0;
static void ctlEspelhoTick(uint32_t botoes, uint32_t novos) {
    uint64_t agora = remotoAgoraMs();
    if (botoes & ORBIS_PAD_BUTTON_CIRCLE) { if (!ctlBolinhaDesde) ctlBolinhaDesde = agora; else if (agora - ctlBolinhaDesde > 2000) { ctlEspelho = false; ctlBolinhaDesde = 0; snprintf(ctlAviso, sizeof(ctlAviso), "Espelho do controle encerrado."); return; } }
    else ctlBolinhaDesde = 0;
    if (botoes != ctlEspelhoUltimo || novos || (botoes && agora - ctlEspelhoEnviadoMs > 250)) {
        char q[80]; snprintf(q, sizeof(q), "m=%u&t=%u", botoes, novos);
        ctlEnfileirar(&apa[apaSel], novos ? "botoes_t" : "botoes", q);
        ctlEspelhoUltimo = botoes; ctlEspelhoEnviadoMs = agora;
    }
}

bool controlesControles(uint32_t botoes, uint32_t antigos, int32_t usuario) {
    uint32_t n = botoes & ~antigos;
    if (ctlImeModo) {
        static char t[600];
        int r = iaTecladoResultado(t, sizeof(t));
        if (r >= 0) {
            int modo = ctlImeModo; ctlImeModo = 0;
            if (r == 1 && t[0]) {
                if (modo == 1) { Aparelho a = apa[apaSel]; ctlEnfileirar(&a, "texto", t); }
                else if (modo == 2) {
                    // "IP" ou "IP tipo": tipo h (Hyper Neiva, padrão), r (Roku).
                    char ip[64] = "", tp[8] = "h"; sscanf(t, "%63s %7s", ip, tp);
                    int tipo = tp[0] == 'r' ? APA_ROKU : APA_HYPER;
                    char nome[96]; snprintf(nome, sizeof(nome), "%s %s", ctlTipoNome(tipo), ip);
                    int k = apaAdicionar(tipo, nome, ip, tipo == APA_ROKU ? 8060 : REMOTO_PORTA, "", true);
                    apaSalvar();
                    if (k >= 0) apaSel = k;
                    snprintf(ctlAviso, sizeof(ctlAviso), "Adicionado: %s", nome);
                }
            }
        }
        return false;
    }
    if (ctlEspelho) { ctlEspelhoTick(botoes, n); return false; }
    if (ctlEntradasAbertas) {
        if (n & ORBIS_PAD_BUTTON_UP) ctlEntradaSel = (ctlEntradaSel + ctlEntradaN - 1) % ctlEntradaN;
        if (n & ORBIS_PAD_BUTTON_DOWN) ctlEntradaSel = (ctlEntradaSel + 1) % ctlEntradaN;
        if (n & ORBIS_PAD_BUTTON_CROSS) {
            ctlEntradasAbertas = false;
            if (apa[apaSel].tipo == APA_ESTE) {
#ifdef HN_ANDROID
                snprintf(ctlAviso, sizeof(ctlAviso), hnPlatTrocarEntrada(ctlEntradaId[ctlEntradaSel]) ? "Trocando para %s." : "A TV nao deixou trocar para %s.", ctlEntradaNome[ctlEntradaSel]);
#endif
            }
            else { Aparelho a = apa[apaSel]; char v[200]; capaUrlCodificar(ctlEntradaId[ctlEntradaSel], v, sizeof(v)); ctlEnfileirar(&a, "entrada", v); }
        }
        if (n & ORBIS_PAD_BUTTON_CIRCLE) ctlEntradasAbertas = false;
        return false;
    }
    if (n & ORBIS_PAD_BUTTON_CIRCLE) { if (ctlFoco == 1) { ctlFoco = 0; return false; } return true; }
    if (apaSel >= apaN) apaSel = apaN - 1;
    int total; const CtlAcao* l = ctlLista(apa[apaSel].tipo, &total); (void)l;
    const int colunas = 4;
    if (ctlFoco == 0) {
        if (n & ORBIS_PAD_BUTTON_UP) { apaSel = (apaSel + apaN - 1) % apaN; ctlAcao = 0; }
        if (n & ORBIS_PAD_BUTTON_DOWN) { apaSel = (apaSel + 1) % apaN; ctlAcao = 0; }
        if (n & (ORBIS_PAD_BUTTON_RIGHT | ORBIS_PAD_BUTTON_CROSS)) ctlFoco = 1;
        if (n & ORBIS_PAD_BUTTON_SQUARE) { if (iaAbrirTecladoBase(usuario, "IP do aparelho (ex.: 192.168.1.50  ou  192.168.1.60 r para Roku)", 80, NULL)) ctlImeModo = 2; }
        if (n & ORBIS_PAD_BUTTON_TRIANGLE) ctlProcurar();
        if ((n & ORBIS_PAD_BUTTON_L1) && apa[apaSel].tipo != APA_ESTE && apa[apaSel].tipo != APA_PC) {
            pthread_mutex_lock(&apaTrava);
            for (int i = apaSel; i < apaN - 1; i++) apa[i] = apa[i + 1];
            apaN--; if (apaSel >= apaN) apaSel = apaN - 1;
            pthread_mutex_unlock(&apaTrava);
            apaSalvar();
            snprintf(ctlAviso, sizeof(ctlAviso), "Aparelho tirado da lista.");
        }
        return false;
    }
    if (n & ORBIS_PAD_BUTTON_LEFT) { if (ctlAcao % colunas == 0) ctlFoco = 0; else ctlAcao--; }
    if (n & ORBIS_PAD_BUTTON_RIGHT) { if (ctlAcao + 1 < total && (ctlAcao + 1) % colunas) ctlAcao++; }
    if (n & ORBIS_PAD_BUTTON_UP) { if (ctlAcao >= colunas) ctlAcao -= colunas; }
    if (n & ORBIS_PAD_BUTTON_DOWN) { if (ctlAcao + colunas < total) ctlAcao += colunas; else if (ctlAcao / colunas < (total - 1) / colunas) ctlAcao = total - 1; }
    if (n & ORBIS_PAD_BUTTON_CROSS) ctlAcionar(ctlAcao);
    if (n & ORBIS_PAD_BUTTON_TRIANGLE) ctlProcurar();
    return false;
}

// Controle no estilo do PS4, desenhado (aparece no espelho; os botões acendem).
static void ctlDesenharControle(uint32_t* p, int cx, int cy, uint32_t b) {
    uint32_t corpo = 0xFF2B2F36, aceso = 0xFF3B82F6;
    for (int y = -150; y <= 150; y++) for (int x = -330; x <= 330; x++) {
        bool dentro = (x * x) / (330.0 * 330) + (y * y) / (150.0 * 150) <= 1.0;
        bool alca = ((x + 230) * (x + 230)) / (110.0 * 110) + ((y - 120) * (y - 120)) / (90.0 * 90) <= 1.0 || ((x - 230) * (x - 230)) / (110.0 * 110) + ((y - 120) * (y - 120)) / (90.0 * 90) <= 1.0;
        int px = cx + x, py = cy + y + (alca && y > 100 ? 40 : 0);
        if ((dentro || alca) && px >= 0 && px < 1920 && py >= 0 && py < 1080) p[py * 1920 + px] = corpo;
    }
    struct { int x, y, w, h; uint32_t bt; const char* r; } bs[] = {
        { -230, -55, 40, 40, ORBIS_PAD_BUTTON_UP, "^" }, { -230, 25, 40, 40, ORBIS_PAD_BUTTON_DOWN, "v" }, { -270, -15, 40, 40, ORBIS_PAD_BUTTON_LEFT, "<" }, { -190, -15, 40, 40, ORBIS_PAD_BUTTON_RIGHT, ">" },
        { 210, -60, 44, 44, ORBIS_PAD_BUTTON_TRIANGLE, "/\\" }, { 210, 30, 44, 44, ORBIS_PAD_BUTTON_CROSS, "X" }, { 165, -15, 44, 44, ORBIS_PAD_BUTTON_SQUARE, "[]" }, { 255, -15, 44, 44, ORBIS_PAD_BUTTON_CIRCLE, "O" },
        { -270, -150, 120, 26, ORBIS_PAD_BUTTON_L1, "L1" }, { 150, -150, 120, 26, ORBIS_PAD_BUTTON_R1, "R1" }, { -270, -185, 120, 26, ORBIS_PAD_BUTTON_L2, "L2" }, { 150, -185, 120, 26, ORBIS_PAD_BUTTON_R2, "R2" },
        { -120, -90, 240, 90, ORBIS_PAD_BUTTON_TOUCH_PAD, "touchpad" }, { 110, -95, 34, 22, ORBIS_PAD_BUTTON_OPTIONS, "OPT" },
        { -110, 40, 60, 60, ORBIS_PAD_BUTTON_L3, "L3" }, { 50, 40, 60, 60, ORBIS_PAD_BUTTON_R3, "R3" } };
    for (size_t i = 0; i < sizeof(bs) / sizeof(bs[0]); i++) {
        bool on = (b & bs[i].bt) != 0;
        ctxCaixa(p, cx + bs[i].x, cy + bs[i].y, bs[i].w, bs[i].h, on ? aceso : 0xFF454B55);
        desenharTexto(p, bs[i].r, 16, cx + bs[i].x + 6, cy + bs[i].y + (bs[i].h - 16) / 2, 0xFFFFFFFF);
    }
}
void controlesRenderizar(uint32_t* p) {
    telaFundo(p, 0xFF0F172A);
    desenharTexto(p, "Controles", 42, 60, 30, 0xFFFFFFFF);
    desenharTexto(p, "TV, PC, celular e outros aparelhos da rede", 20, 60, 84, 0xFF94A3B8);
    // Aparelhos.
    ctxCaixa(p, 40, 130, 600, 860, 0xFF111C33);
    desenharTexto(p, ctlProcurando ? "APARELHOS (procurando...)" : "APARELHOS", 22, 64, 146, ctlFoco == 0 ? 0xFFFFE08A : 0xFF94A3B8);
    pthread_mutex_lock(&apaTrava);
    for (int i = 0; i < apaN && i < 15; i++) {
        int y = 190 + i * 52;
        if (i == apaSel) ctxCaixa(p, 52, y - 6, 576, 46, ctlFoco == 0 ? 0xFF2F6AA8 : 0xFF24456B);
        char linha[160];
        snprintf(linha, sizeof(linha), "%s", apa[i].nome);
        desenharTexto(p, linha, 22, 70, y, 0xFFFFFFFF);
        const char* estado = apa[i].tipo == APA_PC ? (pcOnline() ? "conectado" : "desligado") : apa[i].tipo == APA_ESTE ? "" : apa[i].ip;
        desenharTexto(p, estado, 16, 460, y + 4, 0xFF94A3B8);
    }
    Aparelho a = apa[apaSel < apaN ? apaSel : 0];
    pthread_mutex_unlock(&apaTrava);
    // Ações do aparelho escolhido.
    int total; const CtlAcao* l = ctlLista(a.tipo, &total);
    int x0 = 680;
    char tit[200]; snprintf(tit, sizeof(tit), a.tipo == APA_ESTE ? "%s" : "%s  -  %s", a.nome, ctlTipoNome(a.tipo));
    desenharTexto(p, tit, 28, x0, 136, 0xFFFFFFFF);
#ifdef HN_ANDROID
    if (a.tipo == APA_ESTE) { int v = hnPlatVolumeAtual(); char vt[40]; snprintf(vt, sizeof(vt), v < 0 ? "Volume: mudo" : "Volume: %d%%", v); desenharTexto(p, vt, 20, x0 + 900, 142, 0xFF93C5FD); }
#endif
    if (ctlEspelho) {
        desenharTexto(p, "Tudo que voce apertar vai para o outro aparelho. Segure O por 2 s para sair.", 22, x0, 190, 0xFFFFE08A);
        ctlDesenharControle(p, x0 + 560, 560, ctlEspelhoUltimo);
    }
    else {
        const int colunas = 4, w = 290, h = 86;
        for (int i = 0; i < total; i++) {
            int x = x0 + (i % colunas) * (w + 14), y = 190 + (i / colunas) * (h + 14);
            bool s = ctlFoco == 1 && i == ctlAcao;
            ctxCaixa(p, x, y, w, h, s ? 0xFF1D4ED8 : 0xFF1E293B);
            if (s) ctxBorda(p, x, y, w, h, 0xFFFFE08A, 3);
            desenharTexto(p, l[i].nome, 22, x + 16, y + 30, 0xFFFFFFFF);
        }
    }
    if (ctlEntradasAbertas) {
        int x = 760, y = 220, w = 760, h = 80 + ctlEntradaN * 58;
        ctxCaixa(p, x, y, w, h, 0xF0111827); ctxBorda(p, x, y, w, h, 0xFF60A5FA, 3);
        desenharTexto(p, "ENTRADAS", 28, x + 30, y + 20, 0xFFFFFFFF);
        for (int i = 0; i < ctlEntradaN; i++) {
            int yy = y + 70 + i * 58;
            if (i == ctlEntradaSel) ctxCaixa(p, x + 16, yy, w - 32, 50, 0xFF1D4ED8);
            desenharTexto(p, ctlEntradaNome[i], 24, x + 36, yy + 12, 0xFFFFFFFF);
        }
    }
    if (ctlAviso[0]) desenharTexto(p, ctlAviso, 20, x0, 980, 0xFFFFE08A);
    desenharTexto(p, ctlFoco == 0 ? "Cima/Baixo aparelho   X ou Direita: comandos   Triangulo procura   Quadrado adiciona pelo IP   L1 tira   O volta"
                                  : "Setas escolhem   X aciona   Esquerda volta aos aparelhos   O volta", 18, 60, 1040, 0xFF94A3B8);
}

// ======================================================================= apps instalados
struct AppItem { char pacote[160]; char nome[96]; uint32_t* icone; bool tentouIcone; };
#define APPS_MAX 400
#define APPS_ICONE 120
static AppItem* appsLista = NULL;
static int appsN = 0, appsSel = 0, appsOff = 0, appsMenuSel = 0;
static bool appsMenu = false;
static char appsAviso[200] = "";
void appsAbrir() {
    extern MenuLevel menuAtual;
#ifdef HN_ANDROID
    if (!appsLista) appsLista = (AppItem*)calloc(APPS_MAX, sizeof(AppItem));
    if (!appsLista) return;
    for (int i = 0; i < appsN; i++) { free(appsLista[i].icone); appsLista[i].icone = NULL; appsLista[i].tentouIcone = false; }
    static char t[65536];
    hnPlatApps(t, sizeof(t));
    appsN = 0;
    for (char* p = t; *p && appsN < APPS_MAX; ) {
        char* fim = strchr(p, '\n'); if (fim) *fim = 0;
        char* tab = strchr(p, '\t');
        if (tab) { *tab = 0; snprintf(appsLista[appsN].pacote, sizeof(appsLista[0].pacote), "%s", p); snprintf(appsLista[appsN].nome, sizeof(appsLista[0].nome), "%s", tab + 1); appsN++; }
        if (!fim) break;
        p = fim + 1;
    }
    appsSel = 0; appsOff = 0; appsMenu = false;
    snprintf(appsAviso, sizeof(appsAviso), "%d apps", appsN);
    menuAtual = MENU_APPS;
#else
    // PS4: a lista de jogos e apps do console (JOGAR > PS4 NATIVO).
    extern void acaoCross_Root();
    extern int sel;
    menuAtual = MENU_TIPO_JOGO; sel = 0;
    acaoCross_Root();
#endif
}
static const char* APPS_OPCOES[] = { "Abrir", "Informacoes do app", "Desinstalar", "Cancelar" };
bool appsControles(uint32_t botoes, uint32_t antigos, int32_t usuario) {
    (void)usuario;
    uint32_t n = botoes & ~antigos;
    if (appsMenu) {
        if (n & ORBIS_PAD_BUTTON_UP) appsMenuSel = (appsMenuSel + 3) % 4;
        if (n & ORBIS_PAD_BUTTON_DOWN) appsMenuSel = (appsMenuSel + 1) % 4;
        if (n & ORBIS_PAD_BUTTON_CIRCLE) appsMenu = false;
        if (n & ORBIS_PAD_BUTTON_CROSS) {
            appsMenu = false;
#ifdef HN_ANDROID
            const char* pk = appsLista[appsSel].pacote;
            if (appsMenuSel == 0) { if (!hnPlatAbrirApp(pk)) snprintf(appsAviso, sizeof(appsAviso), "Nao abriu %s.", appsLista[appsSel].nome); }
            else if (appsMenuSel == 1) hnPlatInfoApp(pk);
            else if (appsMenuSel == 2) hnPlatDesinstalarApp(pk);
#endif
        }
        return false;
    }
    if (n & ORBIS_PAD_BUTTON_CIRCLE) return true;
    if (appsN <= 0) return false;
    const int colunas = 6;
    if (n & ORBIS_PAD_BUTTON_LEFT) { if (appsSel % colunas) appsSel--; }
    if (n & ORBIS_PAD_BUTTON_RIGHT) { if (appsSel + 1 < appsN && (appsSel + 1) % colunas) appsSel++; }
    if (n & ORBIS_PAD_BUTTON_UP) { if (appsSel >= colunas) appsSel -= colunas; }
    if (n & ORBIS_PAD_BUTTON_DOWN) { if (appsSel + colunas < appsN) appsSel += colunas; else if (appsSel / colunas < (appsN - 1) / colunas) appsSel = appsN - 1; }
    if (n & (ORBIS_PAD_BUTTON_TRIANGLE | ORBIS_PAD_BUTTON_SQUARE)) { appsMenu = true; appsMenuSel = 0; }
#ifdef HN_ANDROID
    if (n & ORBIS_PAD_BUTTON_CROSS) { if (!hnPlatAbrirApp(appsLista[appsSel].pacote)) snprintf(appsAviso, sizeof(appsAviso), "Nao abriu %s.", appsLista[appsSel].nome); }
#endif
    return false;
}
void appsRenderizar(uint32_t* p) {
    telaFundo(p, 0xFF0F172A);
    desenharTexto(p, "Apps instalados", 42, 60, 30, 0xFFFFFFFF);
    desenharTexto(p, appsAviso, 20, 60, 84, 0xFF94A3B8);
    const int colunas = 6, lx = 290, ly = 270, x0 = (1920 - colunas * lx) / 2, y0 = 130, linhasVis = 3;
    int linha = appsSel / colunas;
    if (linha < appsOff) appsOff = linha;
    if (linha >= appsOff + linhasVis) appsOff = linha - linhasVis + 1;
    int carregados = 0;
    for (int r = 0; r < linhasVis; r++) for (int c = 0; c < colunas; c++) {
        int i = (appsOff + r) * colunas + c;
        if (i >= appsN) break;
        AppItem* it = &appsLista[i];
        int x = x0 + c * lx, y = y0 + r * ly;
        bool s = i == appsSel;
        ctxCaixa(p, x + 10, y + 10, lx - 20, ly - 20, s ? 0xFF1D4ED8 : 0xFF1E293B);
        if (s) ctxBorda(p, x + 10, y + 10, lx - 20, ly - 20, 0xFFFFE08A, 3);
#ifdef HN_ANDROID
        // Ícones carregam aos poucos (2 por quadro) para a tela não travar.
        if (!it->tentouIcone && carregados < 2) {
            it->tentouIcone = true; carregados++;
            it->icone = (uint32_t*)malloc(APPS_ICONE * APPS_ICONE * 4);
            if (it->icone && !hnPlatIconeApp(it->pacote, it->icone, APPS_ICONE)) { free(it->icone); it->icone = NULL; }
        }
#endif
        int ix = x + (lx - APPS_ICONE) / 2, iy = y + 34;
        if (it->icone) {
            for (int yy = 0; yy < APPS_ICONE; yy++) for (int xx = 0; xx < APPS_ICONE; xx++) {
                uint32_t c2 = it->icone[yy * APPS_ICONE + xx], a = c2 >> 24;
                if (!a) continue;
                uint32_t* d = &p[(iy + yy) * 1920 + ix + xx];
                if (a == 255) *d = c2;
                else {
                    uint32_t rb = ((c2 & 0xFF00FF) * a + (*d & 0xFF00FF) * (255 - a)) >> 8 & 0xFF00FF, g = ((c2 & 0xFF00) * a + (*d & 0xFF00) * (255 - a)) >> 8 & 0xFF00;
                    *d = 0xFF000000 | rb | g;
                }
            }
        }
        else ctxCaixa(p, ix, iy, APPS_ICONE, APPS_ICONE, 0xFF334155);
        char nome[40]; snprintf(nome, sizeof(nome), "%.22s", it->nome);
        int lw = medirLarguraTexto(nome, 20);
        desenharTexto(p, nome, 20, x + (lx - lw) / 2, y + 190, 0xFFFFFFFF);
    }
    if (appsMenu && appsN > 0) {
        int x = 660, y = 380, w = 600, h = 80 + 4 * 60;
        ctxCaixa(p, x, y, w, h, 0xF0111827); ctxBorda(p, x, y, w, h, 0xFF60A5FA, 3);
        desenharTexto(p, appsLista[appsSel].nome, 26, x + 30, y + 22, 0xFFFFFFFF);
        for (int i = 0; i < 4; i++) {
            int yy = y + 76 + i * 60;
            if (i == appsMenuSel) ctxCaixa(p, x + 16, yy, w - 32, 52, 0xFF1D4ED8);
            desenharTexto(p, APPS_OPCOES[i], 24, x + 36, yy + 13, 0xFFFFFFFF);
        }
    }
    desenharTexto(p, "Setas escolhem   X abre   Triangulo (ou segure OK) opcoes: informacoes e desinstalar   O volta", 18, 60, 1040, 0xFF94A3B8);
}

// ======================================================================= camada global (cada quadro)
// Controles: atualização e navegador. Devolve true se usou os botões (a tela de baixo não recebe).
// A camada global tem algo aberto por cima (pergunta de atualização, navegador ao lado): a tela fica deitada.
bool hnCamadaOcupada() { return atuPerguntaAberta || navAberto; }
bool hnCamadaControles(uint32_t botoes, uint32_t antigos, int32_t usuario) {
    atuTick();
    navTick(usuario);
    { extern void ftCapturaTick(void); ftCapturaTick(); }   // Gravador: prévia da câmera e estado da captura
#ifdef HN_ANDROID
    // Toque direto (celular): arrastar vira Cima/Baixo (ou Esquerda/Direita); tocar num item da lista
    // seleciona e abre (X). Fora das listas, o toque não faz nada (use o controle virtual).
    {
        // Próximo passo só depois de o app ver o anterior solto: apertos colados viravam um só (a tela em pé
        // da TV leva mais que 70 ms por quadro, e o tempo fixo de 110 ms não bastava).
        static uint64_t ultimoPasso = 0;
        const uint32_t setas = ORBIS_PAD_BUTTON_UP | ORBIS_PAD_BUTTON_DOWN | ORBIS_PAD_BUTTON_LEFT | ORBIS_PAD_BUTTON_RIGHT;
        if (remotoAgoraMs() - ultimoPasso >= 40 && hnPlatPadLivre(setas) && !(botoes & setas)) {
            int horizontal = 0, passo = hnPlatToqueRolar(&horizontal);
            extern bool hnFerramentasRolar(int passo);
            if (passo && !horizontal && hnFerramentasRolar(passo)) { ultimoPasso = remotoAgoraMs(); passo = 0; }   // formulário em pé rola a tela
            if (passo) {
                hnPlatPadInjetar(horizontal ? (passo > 0 ? ORBIS_PAD_BUTTON_RIGHT : ORBIS_PAD_BUTTON_LEFT)
                                            : (passo > 0 ? ORBIS_PAD_BUTTON_DOWN : ORBIS_PAD_BUTTON_UP));
                ultimoPasso = remotoAgoraMs();
            }
        }
        int tx, ty;
        extern int hnToqueNaLista(int x, int y);
        if (hnPlatToqueTap(&tx, &ty)) {
            int acao = hnToqueNaLista(tx, ty);
            if (acao == 1) hnPlatPadInjetar(ORBIS_PAD_BUTTON_CROSS);
            else if (acao == 2) hnPlatPadInjetar(ORBIS_PAD_BUTTON_CIRCLE);
            else if (acao == 3) hnPlatPadInjetar(ORBIS_PAD_BUTTON_TRIANGLE);
            else if (acao == 4) hnPlatPadInjetar(ORBIS_PAD_BUTTON_SQUARE);
            else if (acao == 5) hnPlatPadInjetar(ORBIS_PAD_BUTTON_UP);
            else if (acao == 6) hnPlatPadInjetar(ORBIS_PAD_BUTTON_DOWN);
            else if (acao == 7) hnPlatPadInjetar(ORBIS_PAD_BUTTON_LEFT);
            else if (acao == 8) hnPlatPadInjetar(ORBIS_PAD_BUTTON_RIGHT);
            else if (acao == 9) hnPlatPadInjetar(ORBIS_PAD_BUTTON_L1);
            else if (acao == 10) hnPlatPadInjetar(ORBIS_PAD_BUTTON_R1);
            else if (acao == 11) hnPlatPadInjetar(ORBIS_PAD_BUTTON_L2);
            else if (acao == 12) hnPlatPadInjetar(ORBIS_PAD_BUTTON_R2);
        }
    }
#endif
    uint32_t n = botoes & ~antigos;
    if (atuPerguntaAberta) {
        if (n & (ORBIS_PAD_BUTTON_UP | ORBIS_PAD_BUTTON_DOWN)) atuPerguntaSel = 1 - atuPerguntaSel;
        if (n & ORBIS_PAD_BUTTON_CIRCLE) atuPerguntaAberta = false;
        if (n & ORBIS_PAD_BUTTON_CROSS) { atuPerguntaAberta = false; if (atuPerguntaSel == 0) atuComecarDownload(); }
        return true;
    }
    return navControles(n);
}
void hnCamadaDesenhar(uint32_t* p) {
    navDesenhar(p);
    if (atuEstado == 3 || ((atuEstado == 4 || atuEstado == 5) && atuAviso[0])) {
        char t[260];
        if (atuEstado == 3) snprintf(t, sizeof(t), "Atualizando para %s: %.1f MB", atuVersao, atuFeito / 1048576.0);
        else snprintf(t, sizeof(t), "%s", atuAviso);
        int w = medirLarguraTexto(t, 20) + 40;
        ctxCaixa(p, 1920 - w - 30, 1000, w, 44, 0xE0111827);
        desenharTexto(p, t, 20, 1920 - w - 10, 1010, 0xFFFFE08A);
    }
    if (atuPerguntaAberta) {
        int x = 560, y = 330, w = 800, h = 330;
        ctxCaixa(p, x, y, w, h, 0xF8111827); ctxBorda(p, x, y, w, h, 0xFF60A5FA, 4);
        char t[160]; snprintf(t, sizeof(t), "Nova versao do Hyper Neiva: %s", atuVersao);
        desenharTexto(p, t, 32, x + 40, y + 34, 0xFFFFFFFF);
        snprintf(t, sizeof(t), "Voce esta na %s. Arquivo: %.60s", hnVersaoApp(), atuNome);
        desenharTexto(p, t, 20, x + 40, y + 92, 0xFF94A3B8);
        const char* op[2] = { "Atualizar agora", "Depois" };
        for (int i = 0; i < 2; i++) {
            int yy = y + 150 + i * 72;
            ctxCaixa(p, x + 40, yy, w - 80, 60, i == atuPerguntaSel ? 0xFF1D4ED8 : 0xFF1E293B);
            desenharTexto(p, op[i], 26, x + 70, yy + 16, 0xFFFFFFFF);
        }
    }
}
