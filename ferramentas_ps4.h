// HYPER NEIVA - FERRAMENTAS DO PS4
// Calculadora, bloco de notas, relogio (relogio/cronometro/timer/alarme/calendario),
// gravador de audio, afinador, contatos, caixa de entrada, terminal do app, IA,
// QR/WhatsApp/codigo de barras e atalho da previsao do tempo. Tudo em um cabecalho
// para nao criar .cpp novo (o build.bat tem lista fixa de arquivos).
#pragma once

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <ctype.h>
#include <math.h>
#include <time.h>
#include <dirent.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <pthread.h>
#include <orbis/Pad.h>
#include <orbis/libkernel.h>
#include <png.h>

#include "menu.h"
#include "graphics.h"
#include "bloco_de_notas.h"
#include "ImeDialog.h"
#include "remoto_qr.h"

extern int sel;
extern MenuLevel menuAtual;
extern int totalItens;
extern char nomes[3000][256];
extern char msgStatus[128];
extern int msgTimer;
extern int32_t global_uId;
extern void empilharMenu(MenuLevel menu, int selAntes, int offAntes);
extern void iaAbrir();
extern void tempoAbrir();
extern void remotoDesenharQrTexto(uint32_t* p, const char* texto, int x, int y, int modulo);
extern int hnHttpGet(const char* url, char** resp, size_t* tamResp);

#define FT_RAIZ "/data/HyperNeiva"
#define FT_CONF FT_RAIZ "/configuracao"
#define FT_NOTAS FT_RAIZ "/notas"
#define FT_GRAVACOES FT_RAIZ "/gravacoes"
#define FT_BAIXADO FT_RAIZ "/baixado"

#define FT_LARGURA 1920
#define FT_ALTURA 1080

#define FT_COR_FUNDO 0xFF0D1117u
#define FT_COR_TOPO 0xFF161D26u
#define FT_COR_CARTAO 0xFF1C2530u
#define FT_COR_CARTAO_SEL 0xFF0B3A55u
#define FT_COR_AZUL 0xFF00AAFFu
#define FT_COR_BRANCO 0xFFFFFFFFu
#define FT_COR_CINZA 0xFF9AA7B4u
#define FT_COR_VERDE 0xFF42D77Du
#define FT_COR_VERMELHO 0xFFFF5555u
#define FT_COR_AMARELO 0xFFFFD166u

enum {
    FT_TELA_MENU = 0,
    FT_TELA_CALC,
    FT_TELA_RELOGIO,
    FT_TELA_GRAVADOR,
    FT_TELA_AFINADOR,
    FT_TELA_CONTATOS,
    FT_TELA_CAIXA,
    FT_TELA_TERMINAL,
    FT_TELA_QR,
    FT_TELA_AGENDA
};

enum {
    FT_IME_NENHUM = 0,
    FT_IME_CONTATO_NOME,
    FT_IME_CONTATO_FONE,
    FT_IME_MSG_DE,
    FT_IME_MSG_ASSUNTO,
    FT_IME_MSG_TEXTO,
    FT_IME_TERMINAL,
    FT_IME_QR_TEXTO,
    FT_IME_QR_FONE,
    FT_IME_QR_MSG,
    FT_IME_CALC_VALOR,
    FT_IME_QUOTE_BUSCA,
    FT_IME_QUOTE_COPIAR
};

static int ftTela = FT_TELA_MENU;
static int ftSel = 0;
static int ftOff = 0;
// Foco na barra de abas: Cima no topo da tela sobe para as abas, Esq/Dir troca, Baixo (ou X) desce.
static bool ftFocoAbas = false;


// ---------------------------------------------------------------- utilidades
static void ftMkdirs(const char* caminho) {
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", caminho);
    size_t n = strlen(tmp);
    if (n == 0) return;
    for (size_t i = 1; i < n; i++) {
        if (tmp[i] == '/') {
            tmp[i] = 0;
            mkdir(tmp, 0777);
            tmp[i] = '/';
        }
    }
    mkdir(tmp, 0777);
}

static void ftLog(const char* texto) {
    FILE* f = fopen(FT_RAIZ "/ferramentas_log.txt", "a");
    if (!f) return;
    fprintf(f, "%s\n", texto);
    fclose(f);
}

extern int hnQuadroW, hnQuadroH;   // 1920x1080, ou o quadro vertical do celular em pé (graphics.cpp)
static void ftCaixa(uint32_t* p, int x, int y, int w, int h, uint32_t cor) {
    if (!p) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > hnQuadroW) w = hnQuadroW - x;
    if (y + h > hnQuadroH) h = hnQuadroH - y;
    for (int yy = y; yy < y + h; yy++) {
        uint32_t* linha = p + (size_t)yy * hnQuadroW;
        for (int xx = x; xx < x + w; xx++) linha[xx] = cor;
    }
}

static void ftFundo(uint32_t* p) {
    if (!p) return;
    for (int i = 0; i < hnQuadroW * hnQuadroH; i++) p[i] = FT_COR_FUNDO;
}

static void ftTextoCentral(uint32_t* p, const char* texto, int tam, int y, uint32_t cor) {
    int largura = (int)(strlen(texto) * tam * 0.56f);
    desenharTexto(p, texto, tam, (FT_LARGURA - largura) / 2, y, cor);
}

static void ftTopo(uint32_t* p, const char* titulo, const char* dica) {
    ftCaixa(p, 0, 0, FT_LARGURA, 86, FT_COR_TOPO);
    ftCaixa(p, 0, 84, FT_LARGURA, 2, FT_COR_AZUL);
    desenharTexto(p, titulo, 34, 46, 22, FT_COR_BRANCO);
    if (dica && dica[0]) desenharTexto(p, dica, 22, 1240, 32, FT_COR_CINZA);
}

static void ftRodape(uint32_t* p, const char* texto) {
    ftCaixa(p, 0, FT_ALTURA - 58, FT_LARGURA, 58, FT_COR_TOPO);
    desenharTexto(p, texto, 22, 46, FT_ALTURA - 42, FT_COR_CINZA);
}// Aba com foco: amarela e sublinhada.
static void ftAbaDesenhar(uint32_t* p, int x, int y, int w, int h, const char* nome, int tam, bool ativo) {
    bool foco = ativo && ftFocoAbas;
    ftCaixa(p, x, y, w, h, foco ? FT_COR_AMARELO : ativo ? FT_COR_AZUL : FT_COR_CARTAO);
    if (foco) ftCaixa(p, x, y + h + 3, w, 4, FT_COR_AMARELO);
    int largura = (int)(strlen(nome) * tam * 0.56f);
    desenharTexto(p, nome, tam, x + (w - largura) / 2, y + (h - tam) / 2, ativo ? 0xFF001018 : FT_COR_BRANCO);
}

static void ftAviso(const char* texto) {
    snprintf(msgStatus, sizeof(msgStatus), "%s", texto);
    msgTimer = 180;
}

static void ftDataHora(struct tm* saida) {
    time_t agora = time(NULL);
    struct tm* t = localtime(&agora);
    if (t) *saida = *t;
    else memset(saida, 0, sizeof(*saida));
}

static double ftSegundos(void) {
    return (double)sceKernelGetProcessTime() / 1000000.0;
}

static void ftHorario(double segundos, char* texto, int tam, bool centesimos) {
    if (segundos < 0) segundos = 0;
    int total = (int)segundos;
    int h = total / 3600, m = (total / 60) % 60, s = total % 60;
    int cs = (int)((segundos - total) * 100.0);
    if (centesimos) snprintf(texto, tam, "%02d:%02d:%02d.%02d", h, m, s, cs);
    else snprintf(texto, tam, "%02d:%02d:%02d", h, m, s);
}

static void ftListar(const char* pasta, char* saida, int tam) {
    saida[0] = 0;
    DIR* d = opendir(pasta);
    if (!d) { snprintf(saida, tam, "(pasta vazia)"); return; }
    struct dirent* e;
    int n = 0;
    while ((e = readdir(d)) && n < 40) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        if (n) strncat(saida, "  ", tam - strlen(saida) - 1);
        strncat(saida, e->d_name, tam - strlen(saida) - 1);
        n++;
    }
    closedir(d);
    if (!n) snprintf(saida, tam, "(pasta vazia)");
}

// ---------------------------------------------------------------- teclado IME
static bool ftImeAberto = false;
static int ftImeModo = FT_IME_NENHUM;
static uint16_t ftImeBuffer[2048];
static uint16_t ftImeTitulo[96];

static void ftImeResultado(int modo, const char* texto);

static void ftImeAbrir(int modo, const char* titulo, const char* inicial, int maximo) {
    if (ftImeAberto) return;
    if (maximo > 2046) maximo = 2046;
    memset(ftImeBuffer, 0, sizeof(ftImeBuffer));
    if (inicial) {
        for (int i = 0; inicial[i] && i < maximo; i++) ftImeBuffer[i] = (uint8_t)inicial[i];
    }
    memset(ftImeTitulo, 0, sizeof(ftImeTitulo));
    int i = 0;
    for (; titulo && titulo[i] && i < 94; i++) ftImeTitulo[i] = (uint8_t)titulo[i];

    OrbisImeDialogSetting param;
    memset(&param, 0, sizeof(param));
    param.userId = global_uId;
    param.maxTextLength = (uint32_t)maximo;
    param.inputTextBuffer = (wchar_t*)ftImeBuffer;
    param.title = (wchar_t*)ftImeTitulo;
    param.type = (OrbisImeType)0;
    int rc = sceImeDialogInit(&param, NULL);
    if (rc >= 0) {
        ftImeAberto = true;
        ftImeModo = modo;
    }
    else ftAviso("O teclado do PS4 nao abriu.");
}

static void ftImeProcessar(void) {
    if (!ftImeAberto) return;
    int status = (int)sceImeDialogGetStatus();
    if (status == 0 || status == 1) return;

    OrbisDialogResult resultado;
    memset(&resultado, 0, sizeof(resultado));
    sceImeDialogGetResult(&resultado);
    int32_t botao = *(int32_t*)&resultado;

    static char texto[2048];
    int n = 0;
    for (; n < 2047 && ftImeBuffer[n]; n++) texto[n] = (char)ftImeBuffer[n];
    texto[n] = 0;
    sceImeDialogTerm();
    ftImeAberto = false;
    int modo = ftImeModo;
    ftImeModo = FT_IME_NENHUM;
    if (botao == 0 && n > 0) ftImeResultado(modo, texto);
}

// ---------------------------------------------------------------- agenda e contatos (iguais ao PC)
#include "ft_agenda_contatos.h"

// ---------------------------------------------------------------- menu
static const char* ftNomes[] = {
    "CALCULADORA", "BLOCO DE NOTAS", "RELOGIO", "GRAVADOR", "AFINADOR",
    "CONTATOS", "CAIXA DE ENTRADA", "TERMINAL", "IA / GEMINI", "QR / CODIGOS",
    "PREVISAO DO TEMPO", "AGENDA"
};
static const char* ftDesc[] = {
    "Cientifica, conversoes, cotacoes e acoes", "Editar e salvar texto", "Hora, cronometro, timer e alarme",
    "Gravar audio do microfone", "Afine violao e instrumentos", "Tags, campos e ordem",
    "Mensagens recebidas", "Comandos do Hyper Neiva", "Perguntas, voz e imagens",
    "QR, WhatsApp e barras", "Abrir a previsao do tempo", "Eventos, tarefas e lembretes"
};
#define FT_TOTAL 12

static void ftDesenharMenu(uint32_t* p) {
    ftFundo(p);
    ftTopo(p, "FERRAMENTAS", "Tudo o que o Hyper Neiva tem para o dia a dia");
    const int colunas = 5, larg = 330, alt = 190, gapX = 22, gapY = 26;
    const int inicioX = (FT_LARGURA - (colunas * larg + (colunas - 1) * gapX)) / 2;
    const int inicioY = 210;
    for (int i = 0; i < FT_TOTAL; i++) {
        int cx = inicioX + (i % colunas) * (larg + gapX);
        int cy = inicioY + (i / colunas) * (alt + gapY);
        bool escolhido = (i == ftSel);
        ftCaixa(p, cx, cy, larg, alt, escolhido ? FT_COR_CARTAO_SEL : FT_COR_CARTAO);
        ftCaixa(p, cx, cy, 6, alt, escolhido ? FT_COR_AZUL : 0xFF2A3644);
        desenharTexto(p, ftNomes[i], 28, cx + 30, cy + 34, escolhido ? FT_COR_AZUL : FT_COR_BRANCO);
        desenharTexto(p, ftDesc[i], 20, cx + 30, cy + 88, FT_COR_CINZA);
        char numero[16];
        snprintf(numero, sizeof(numero), "%d", i + 1);
        desenharTexto(p, numero, 22, cx + larg - 42, cy + alt - 42, 0xFF536273);
    }
    ftRodape(p, "X abrir   Direcional escolher   Bolinha voltar ao EXTRA");
    if (msgTimer > 0) desenharTexto(p, msgStatus, 24, 120, 960, FT_COR_AMARELO);
}

// ---------------------------------------------------------------- calculadora
#define FT_CALC_MAX_HIST 8
#define FT_CALC_MAX_TECLAS 40
#define FT_CALC_CAMPOS_MAX 8
#define FT_CALC_LINHAS_MAX 5
#define FT_CALC_UNIDADES_MAX 12

enum {
    FT_CT_VALOR = 0,
    FT_CT_LIMPAR,
    FT_CT_APAGAR,
    FT_CT_IGUAL,
    FT_CT_2ND,
    FT_CT_GRAU,
    FT_CT_CIENTIFICA
};

enum {
    FT_CAT_IDADE = 0,
    FT_CAT_AREA,
    FT_CAT_IMC,
    FT_CAT_DADOS,
    FT_CAT_DATA,
    FT_CAT_DESCONTO,
    FT_CAT_COMPRIMENTO,
    FT_CAT_MASSA,
    FT_CAT_BASE,
    FT_CAT_VELOCIDADE,
    FT_CAT_TEMPERATURA,
    FT_CAT_TEMPO,
    FT_CAT_VOLUME,
    FT_CAT_MOEDA,
    FT_CAT_CRIPTO,
    FT_CAT_INVESTIMENTO,
    FT_CAT_EMPRESTIMO,
    FT_CAT_TOTAL
};

struct FtCalcTecla {
    char rotulo[20];
    char token[24];
    int x, y, w, h;
    int tipo;
};

struct FtCalcUnidade {
    const char* nome;
    double fator;
};

typedef struct {
    const char* s;
    int i;
    bool graus;
    bool erro;
} FtCalcParser;

static int ftCalcRecurso = 0;
static bool ftCalcCientifica = false;
static bool ftCalc2nd = false;
static bool ftCalcGraus = true;
static char ftCalcExpr[256] = "";
static char ftCalcResultado[64] = "0";
static bool ftCalcTemResultado = false;
static char ftCalcHist[FT_CALC_MAX_HIST][168];
static int ftCalcHistTotal = 0;
static int ftCalcBotao = 0;

static const char* ftCalcCatNomes[FT_CAT_TOTAL] = {
    "Idade", "Area", "IMC", "Dados", "Data", "Desconto", "Comprimento",
    "Massa", "Sistema numerico", "Velocidade", "Temperatura", "Tempo",
    "Volume", "Moeda", "Cripto", "Investimento", "Emprestimo"
};

static double ftCalcCampos[FT_CAT_TOTAL][FT_CALC_CAMPOS_MAX];
static bool ftCalcCamposInit[FT_CAT_TOTAL];
static int ftCalcCategoria = FT_CAT_IDADE;
static int ftCalcCampo = 0;
static int ftCalcImeCat = -1;
static int ftCalcImeCampo = -1;
static bool ftCalcListaAberta = false;
static int ftCalcListaSel = 0;
static int ftCalcListaOffset = 0;

static const FtCalcUnidade ftCalcTabArea[] = {
    { "m2", 1.0 }, { "km2", 1000000.0 }, { "cm2", 0.0001 },
    { "hectare", 10000.0 }, { "acre", 4046.8564224 }, { "ft2", 0.09290304 }
};
static const FtCalcUnidade ftCalcTabDados[] = {
    { "B", 1.0 }, { "KB", 1024.0 }, { "MB", 1048576.0 },
    { "GB", 1073741824.0 }, { "TB", 1099511627776.0 }
};
static const FtCalcUnidade ftCalcTabComprimento[] = {
    { "m", 1.0 }, { "km", 1000.0 }, { "cm", 0.01 }, { "mm", 0.001 },
    { "mi", 1609.344 }, { "ft", 0.3048 }, { "in", 0.0254 }
};
static const FtCalcUnidade ftCalcTabMassa[] = {
    { "kg", 1.0 }, { "g", 0.001 }, { "mg", 0.000001 }, { "ton", 1000.0 },
    { "lb", 0.45359237 }, { "oz", 0.028349523125 }
};
static const FtCalcUnidade ftCalcTabVelocidade[] = {
    { "km/h", 1.0 }, { "m/s", 3.6 }, { "mph", 1.609344 }, { "no", 1.852 }
};
static const FtCalcUnidade ftCalcTabTempo[] = {
    { "seg", 1.0 }, { "min", 60.0 }, { "hora", 3600.0 },
    { "dia", 86400.0 }, { "semana", 604800.0 }
};
static const FtCalcUnidade ftCalcTabVolume[] = {
    { "L", 1.0 }, { "mL", 0.001 }, { "m3", 1000.0 }, { "cm3", 0.001 },
    { "gal", 3.785411784 }, { "fl oz", 0.0295735295625 }
};
static const FtCalcUnidade ftCalcTabMoeda[] = {
    { "BRL", 1.0 }, { "USD", 5.40 }, { "EUR", 5.90 },
    { "GBP", 7.00 }, { "ARS", 0.0055 }, { "JPY", 0.036 }
};
static const FtCalcUnidade ftCalcTabCripto[] = {
    { "BRL", 1.0 }, { "BTC", 350000.0 }, { "ETH", 18000.0 },
    { "USDT", 5.40 }, { "BNB", 3000.0 }, { "SOL", 900.0 },
    { "XRP", 12.0 }, { "ADA", 3.0 }, { "DOGE", 1.20 }, { "LTC", 500.0 }
};
static const char* ftCalcTempNomes[3] = { "C", "F", "K" };

static void ftCalcPular(FtCalcParser* p) {
    while (p->s[p->i] == ' ' || p->s[p->i] == '\t') p->i++;
}

static bool ftCalcComeca(FtCalcParser* p, const char* texto) {
    size_t n = strlen(texto);
    if (strncmp(p->s + p->i, texto, n) != 0) return false;
    p->i += (int)n;
    return true;
}

static bool ftCalcComer(FtCalcParser* p, char c) {
    ftCalcPular(p);
    if (p->s[p->i] != c) return false;
    p->i++;
    return true;
}

static double ftCalcParserExpr(FtCalcParser* p);
static double ftCalcParserTermo(FtCalcParser* p);
static double ftCalcParserPot(FtCalcParser* p);
static double ftCalcParserUnario(FtCalcParser* p);
static double ftCalcParserPos(FtCalcParser* p);
static double ftCalcParserPrimario(FtCalcParser* p);

static bool ftCalcFatorial(double v, double* saida) {
    if (v < 0.0 || v > 170.0 || fabs(v - floor(v + 0.5)) > 0.000001) return false;
    double r = 1.0;
    int n = (int)(v + 0.5);
    for (int i = 2; i <= n; i++) r *= i;
    *saida = r;
    return true;
}

static double ftCalcParserExpr(FtCalcParser* p) {
    double v = ftCalcParserTermo(p);
    while (!p->erro) {
        ftCalcPular(p);
        char c = p->s[p->i];
        if (c != '+' && c != '-') break;
        p->i++;
        double b = ftCalcParserTermo(p);
        if (p->erro) return 0.0;
        if (c == '+') v += b;
        else v -= b;
    }
    return v;
}

static double ftCalcParserTermo(FtCalcParser* p) {
    double v = ftCalcParserPot(p);
    while (!p->erro) {
        ftCalcPular(p);
        char c = p->s[p->i];
        bool implicito = (c == '(' || c == '.' || isdigit((unsigned char)c) || isalpha((unsigned char)c));
        if (c == '*' || c == '/') {
            p->i++;
            double b = ftCalcParserPot(p);
            if (p->erro) return 0.0;
            if (c == '*') v *= b;
            else {
                if (b == 0.0) { p->erro = true; return 0.0; }
                v /= b;
            }
        }
        else if (implicito) {
            double b = ftCalcParserPot(p);
            if (p->erro) return 0.0;
            v *= b;
        }
        else break;
    }
    return v;
}

static double ftCalcParserPot(FtCalcParser* p) {
    double v = ftCalcParserUnario(p);
    if (p->erro) return 0.0;
    ftCalcPular(p);
    if (p->s[p->i] == '^') {
        p->i++;
        double b = ftCalcParserPot(p);
        if (p->erro) return 0.0;
        double r = pow(v, b);
        if (!(r > -1.0e308 && r < 1.0e308)) { p->erro = true; return 0.0; }
        return r;
    }
    return v;
}

static double ftCalcParserUnario(FtCalcParser* p) {
    ftCalcPular(p);
    char c = p->s[p->i];
    if (c == '+' || c == '-') {
        p->i++;
        double v = ftCalcParserUnario(p);
        return c == '-' ? -v : v;
    }
    return ftCalcParserPos(p);
}

static double ftCalcParserPos(FtCalcParser* p) {
    double v = ftCalcParserPrimario(p);
    while (!p->erro) {
        ftCalcPular(p);
        char c = p->s[p->i];
        if (c == '!') {
            p->i++;
            if (!ftCalcFatorial(v, &v)) { p->erro = true; return 0.0; }
        }
        else if (c == '%') {
            p->i++;
            v /= 100.0;
        }
        else break;
    }
    return v;
}

static double ftCalcParserPrimario(FtCalcParser* p) {
    ftCalcPular(p);
    if (p->erro) return 0.0;
    if (ftCalcComer(p, '(')) {
        double v = ftCalcParserExpr(p);
        if (!ftCalcComer(p, ')')) p->erro = true;
        return v;
    }

    static const char* funcoes[] = { "asin", "acos", "atan", "sqrt", "sin", "cos", "tan", "log", "ln", "abs" };
    for (int f = 0; f < 10; f++) {
        if (!ftCalcComeca(p, funcoes[f])) continue;
        if (!ftCalcComer(p, '(')) { p->erro = true; return 0.0; }
        double v = ftCalcParserExpr(p);
        if (!ftCalcComer(p, ')') || p->erro) { p->erro = true; return 0.0; }
        double rad = p->graus ? v * 3.14159265358979323846 / 180.0 : v;
        if (!strcmp(funcoes[f], "sin")) return sin(rad);
        if (!strcmp(funcoes[f], "cos")) return cos(rad);
        if (!strcmp(funcoes[f], "tan")) return tan(rad);
        if (!strcmp(funcoes[f], "asin") || !strcmp(funcoes[f], "acos")) {
            if (v < -1.0 || v > 1.0) { p->erro = true; return 0.0; }
            double r = !strcmp(funcoes[f], "asin") ? asin(v) : acos(v);
            return p->graus ? r * 180.0 / 3.14159265358979323846 : r;
        }
        if (!strcmp(funcoes[f], "atan")) { double r = atan(v); return p->graus ? r * 180.0 / 3.14159265358979323846 : r; }
        if (!strcmp(funcoes[f], "sqrt")) { if (v < 0.0) { p->erro = true; return 0.0; } return sqrt(v); }
        if (!strcmp(funcoes[f], "log") || !strcmp(funcoes[f], "ln")) {
            if (v <= 0.0) { p->erro = true; return 0.0; }
            return !strcmp(funcoes[f], "log") ? log10(v) : log(v);
        }
        return fabs(v);
    }

    if (ftCalcComeca(p, "pi")) return 3.14159265358979323846;
    if (ftCalcComeca(p, "e")) return 2.71828182845904523536;

    char* fim = NULL;
    double v = strtod(p->s + p->i, &fim);
    if (fim == p->s + p->i) { p->erro = true; return 0.0; }
    p->i = (int)(fim - p->s);
    return v;
}

static bool ftCalcAvaliar(const char* texto, double* saida) {
    if (!texto || !texto[0]) return false;
    FtCalcParser p;
    p.s = texto;
    p.i = 0;
    p.graus = ftCalcGraus;
    p.erro = false;
    double v = ftCalcParserExpr(&p);
    ftCalcPular(&p);
    if (p.erro || p.s[p.i] != 0 || !(v > -1.0e308 && v < 1.0e308)) return false;
    *saida = v;
    return true;
}

static void ftCalcNumeroTexto(double v, char* saida, int tam) {
    if (!(v > -1.0e308 && v < 1.0e308)) { snprintf(saida, tam, "Erro"); return; }
    if (fabs(v) < 0.000000000001) v = 0.0;
    snprintf(saida, tam, "%.12g", v);
}

static bool ftCalcTextoNumero(const char* texto, double* saida) {
    char temp[80];
    int n = 0;
    for (int i = 0; texto[i] && n < 79; i++) {
        char c = texto[i];
        if (c == ',') c = '.';
        if (c == ' ' || c == '\t') continue;
        temp[n++] = c;
    }
    temp[n] = 0;
    if (!n) return false;
    char* fim = NULL;
    double v = strtod(temp, &fim);
    if (fim == temp) return false;
    while (*fim == ' ' || *fim == '\t') fim++;
    if (*fim || !(v > -1.0e308 && v < 1.0e308)) return false;
    *saida = v;
    return true;
}

static void ftCalcHistoricoAdicionar(const char* expr, const char* resultado) {
    int limite = ftCalcHistTotal < FT_CALC_MAX_HIST ? ftCalcHistTotal : FT_CALC_MAX_HIST - 1;
    for (int i = limite; i > 0; i--) snprintf(ftCalcHist[i], sizeof(ftCalcHist[i]), "%s", ftCalcHist[i - 1]);
    snprintf(ftCalcHist[0], sizeof(ftCalcHist[0]), "%s = %s", expr, resultado);
    if (ftCalcHistTotal < FT_CALC_MAX_HIST) ftCalcHistTotal++;
}

static void ftCalcAtualizarPrevia(void) {
    if (!ftCalcExpr[0]) { snprintf(ftCalcResultado, sizeof(ftCalcResultado), "0"); return; }
    double v = 0.0;
    if (ftCalcAvaliar(ftCalcExpr, &v)) ftCalcNumeroTexto(v, ftCalcResultado, sizeof(ftCalcResultado));
}

static bool ftCalcEhFuncao(const char* tok) {
    return !strcmp(tok, "sqrt(") || !strcmp(tok, "sin(") || !strcmp(tok, "cos(") ||
           !strcmp(tok, "tan(") || !strcmp(tok, "asin(") || !strcmp(tok, "acos(") ||
           !strcmp(tok, "atan(") || !strcmp(tok, "log(") || !strcmp(tok, "ln(") ||
           !strcmp(tok, "1/(");
}

static void ftCalcInserir(const char* tok) {
    if (!tok || !tok[0]) return;
    bool funcao = ftCalcEhFuncao(tok);
    if (ftCalcTemResultado) {
        if (funcao) {
            char temp[512];
            snprintf(temp, sizeof(temp), "%s%s)", tok, ftCalcResultado);
            snprintf(ftCalcExpr, sizeof(ftCalcExpr), "%s", temp);
            ftCalcTemResultado = false;
            ftCalcAtualizarPrevia();
            return;
        }
        if (isdigit((unsigned char)tok[0]) || tok[0] == '.' || tok[0] == '(' ||
            !strcmp(tok, "pi") || !strcmp(tok, "e")) {
            ftCalcExpr[0] = 0;
            snprintf(ftCalcResultado, sizeof(ftCalcResultado), "0");
        }
        else snprintf(ftCalcExpr, sizeof(ftCalcExpr), "%s", ftCalcResultado);
        ftCalcTemResultado = false;
    }

    size_t n = strlen(ftCalcExpr);
    bool operador = !strcmp(tok, "+") || !strcmp(tok, "-") || !strcmp(tok, "*") ||
                    !strcmp(tok, "/") || !strcmp(tok, "^");
    if (operador && n > 0 && strchr("+-*/^", ftCalcExpr[n - 1])) { ftCalcExpr[n - 1] = 0; n--; }
    if (operador && n == 0) { snprintf(ftCalcExpr, sizeof(ftCalcExpr), "0"); n = 1; }
    if (n + strlen(tok) >= sizeof(ftCalcExpr)) return;
    strncat(ftCalcExpr, tok, sizeof(ftCalcExpr) - n - 1);
    ftCalcAtualizarPrevia();
}

static void ftCalcLimpar(void) {
    ftCalcExpr[0] = 0;
    snprintf(ftCalcResultado, sizeof(ftCalcResultado), "0");
    ftCalcTemResultado = false;
}

static void ftCalcApagar(void) {
    if (ftCalcTemResultado) {
        if (!strcmp(ftCalcResultado, "Erro")) { ftCalcLimpar(); return; }
        snprintf(ftCalcExpr, sizeof(ftCalcExpr), "%s", ftCalcResultado);
        ftCalcTemResultado = false;
    }
    size_t n = strlen(ftCalcExpr);
    if (n > 0) ftCalcExpr[n - 1] = 0;
    if (!ftCalcExpr[0]) snprintf(ftCalcResultado, sizeof(ftCalcResultado), "0");
    else ftCalcAtualizarPrevia();
}

static void ftCalcIgual(void) {
    if (!ftCalcExpr[0]) return;
    char original[256];
    snprintf(original, sizeof(original), "%s", ftCalcExpr);
    double v = 0.0;
    if (ftCalcAvaliar(original, &v)) {
        ftCalcNumeroTexto(v, ftCalcResultado, sizeof(ftCalcResultado));
        ftCalcHistoricoAdicionar(original, ftCalcResultado);
    }
    else snprintf(ftCalcResultado, sizeof(ftCalcResultado), "Erro");
    ftCalcTemResultado = true;
}

static void ftCalcAddTecla(FtCalcTecla* lista, int* n, int max, int x, int y, int w, int h,
                           const char* rotulo, const char* token, int tipo) {
    if (*n >= max) return;
    FtCalcTecla* t = &lista[*n];
    snprintf(t->rotulo, sizeof(t->rotulo), "%s", rotulo ? rotulo : "");
    snprintf(t->token, sizeof(t->token), "%s", token ? token : "");
    t->x = x;
    t->y = y;
    t->w = w;
    t->h = h;
    t->tipo = tipo;
    (*n)++;
}

static int ftCalcMontarTeclas(FtCalcTecla* lista, int max) {
    int n = 0;
    const int colW = 220, gap = 16;
    const int rowH = ftCalcCientifica ? 82 : 104;
    const int rowGap = ftCalcCientifica ? 10 : 14;
    const int y0 = ftCalcCientifica ? 366 : 360;
    const int colunas = ftCalcCientifica ? 5 : 4;
    const int totalW = colunas * colW + (colunas - 1) * gap;
    int startX = 480 + (1380 - totalW) / 2;
    if (startX < 470) startX = 470;
    int baseX = ftCalcCientifica ? startX + colW + gap : startX;

    if (ftCalcCientifica) {
        int extraX = startX;
        int r0 = y0;
        int r1 = y0 + rowH + rowGap;
        ftCalcAddTecla(lista, &n, max, extraX, r0, colW, rowH, ftCalc2nd ? "2nd*" : "2nd", "", FT_CT_2ND);
        ftCalcAddTecla(lista, &n, max, baseX, r0, colW, rowH, ftCalcGraus ? "DEG" : "RAD", "", FT_CT_GRAU);
        ftCalcAddTecla(lista, &n, max, baseX + (colW + gap), r0, colW, rowH, ftCalc2nd ? "sin-1" : "sin", ftCalc2nd ? "asin(" : "sin(", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, baseX + 2 * (colW + gap), r0, colW, rowH, ftCalc2nd ? "cos-1" : "cos", ftCalc2nd ? "acos(" : "cos(", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, baseX + 3 * (colW + gap), r0, colW, rowH, ftCalc2nd ? "tan-1" : "tan", ftCalc2nd ? "atan(" : "tan(", FT_CT_VALOR);

        ftCalcAddTecla(lista, &n, max, extraX, r1, colW, rowH, "x^y", "^", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, baseX, r1, colW, rowH, "lg", "log(", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, baseX + (colW + gap), r1, colW, rowH, "ln", "ln(", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, baseX + 2 * (colW + gap), r1, colW, rowH, "(", "(", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, baseX + 3 * (colW + gap), r1, colW, rowH, ")", ")", FT_CT_VALOR);

        int extraR = r1 + rowH + rowGap;
        ftCalcAddTecla(lista, &n, max, extraX, extraR, colW, rowH, "sqrt", "sqrt(", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, extraX, extraR + (rowH + rowGap), colW, rowH, "x!", "!", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, extraX, extraR + 2 * (rowH + rowGap), colW, rowH, "1/x", "1/(", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, extraX, extraR + 3 * (rowH + rowGap), colW, rowH, "pi", "pi", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, extraX, extraR + 4 * (rowH + rowGap), colW, rowH, "f(x)", "", FT_CT_CIENTIFICA);

        int baseR = extraR;
        ftCalcAddTecla(lista, &n, max, baseX, baseR, colW, rowH, "C", "", FT_CT_LIMPAR);
        ftCalcAddTecla(lista, &n, max, baseX + (colW + gap), baseR, colW, rowH, "DEL", "", FT_CT_APAGAR);
        ftCalcAddTecla(lista, &n, max, baseX + 2 * (colW + gap), baseR, colW, rowH, "%", "%", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, baseX + 3 * (colW + gap), baseR, colW, rowH, "/", "/", FT_CT_VALOR);
        baseR += rowH + rowGap;
        ftCalcAddTecla(lista, &n, max, baseX, baseR, colW, rowH, "7", "7", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, baseX + (colW + gap), baseR, colW, rowH, "8", "8", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, baseX + 2 * (colW + gap), baseR, colW, rowH, "9", "9", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, baseX + 3 * (colW + gap), baseR, colW, rowH, "*", "*", FT_CT_VALOR);
        baseR += rowH + rowGap;
        ftCalcAddTecla(lista, &n, max, baseX, baseR, colW, rowH, "4", "4", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, baseX + (colW + gap), baseR, colW, rowH, "5", "5", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, baseX + 2 * (colW + gap), baseR, colW, rowH, "6", "6", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, baseX + 3 * (colW + gap), baseR, colW, rowH, "-", "-", FT_CT_VALOR);
        baseR += rowH + rowGap;
        ftCalcAddTecla(lista, &n, max, baseX, baseR, colW, rowH, "1", "1", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, baseX + (colW + gap), baseR, colW, rowH, "2", "2", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, baseX + 2 * (colW + gap), baseR, colW, rowH, "3", "3", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, baseX + 3 * (colW + gap), baseR, colW, rowH, "+", "+", FT_CT_VALOR);
        baseR += rowH + rowGap;
        ftCalcAddTecla(lista, &n, max, baseX, baseR, colW, rowH, ftCalc2nd ? "E" : "e", ftCalc2nd ? "*10^(" : "e", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, baseX + (colW + gap), baseR, colW, rowH, "0", "0", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, baseX + 2 * (colW + gap), baseR, colW, rowH, ".", ".", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, baseX + 3 * (colW + gap), baseR, colW, rowH, "=", "=", FT_CT_IGUAL);
    }
    else {
        int row = y0;
        ftCalcAddTecla(lista, &n, max, startX, row, colW, rowH, "C", "", FT_CT_LIMPAR);
        ftCalcAddTecla(lista, &n, max, startX + (colW + gap), row, colW, rowH, "DEL", "", FT_CT_APAGAR);
        ftCalcAddTecla(lista, &n, max, startX + 2 * (colW + gap), row, colW, rowH, "%", "%", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, startX + 3 * (colW + gap), row, colW, rowH, "/", "/", FT_CT_VALOR);
        row += rowH + rowGap;
        ftCalcAddTecla(lista, &n, max, startX, row, colW, rowH, "7", "7", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, startX + (colW + gap), row, colW, rowH, "8", "8", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, startX + 2 * (colW + gap), row, colW, rowH, "9", "9", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, startX + 3 * (colW + gap), row, colW, rowH, "*", "*", FT_CT_VALOR);
        row += rowH + rowGap;
        ftCalcAddTecla(lista, &n, max, startX, row, colW, rowH, "4", "4", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, startX + (colW + gap), row, colW, rowH, "5", "5", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, startX + 2 * (colW + gap), row, colW, rowH, "6", "6", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, startX + 3 * (colW + gap), row, colW, rowH, "-", "-", FT_CT_VALOR);
        row += rowH + rowGap;
        ftCalcAddTecla(lista, &n, max, startX, row, colW, rowH, "1", "1", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, startX + (colW + gap), row, colW, rowH, "2", "2", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, startX + 2 * (colW + gap), row, colW, rowH, "3", "3", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, startX + 3 * (colW + gap), row, colW, rowH, "+", "+", FT_CT_VALOR);
        row += rowH + rowGap;
        ftCalcAddTecla(lista, &n, max, startX, row, colW, rowH, "f(x)", "", FT_CT_CIENTIFICA);
        ftCalcAddTecla(lista, &n, max, startX + (colW + gap), row, colW, rowH, "0", "0", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, startX + 2 * (colW + gap), row, colW, rowH, ".", ".", FT_CT_VALOR);
        ftCalcAddTecla(lista, &n, max, startX + 3 * (colW + gap), row, colW, rowH, "=", "=", FT_CT_IGUAL);
    }
    return n;
}

static bool ftCalcMover(int direcao) {
    FtCalcTecla lista[FT_CALC_MAX_TECLAS];
    int n = ftCalcMontarTeclas(lista, FT_CALC_MAX_TECLAS);
    if (n <= 0) return false;
    if (ftCalcBotao < 0 || ftCalcBotao >= n) ftCalcBotao = 0;
    int cx = lista[ftCalcBotao].x * 2 + lista[ftCalcBotao].w;
    int cy = lista[ftCalcBotao].y * 2 + lista[ftCalcBotao].h;
    int melhor = -1;
    long melhorNota = 0x7FFFFFFF;
    for (int i = 0; i < n; i++) {
        if (i == ftCalcBotao) continue;
        int dx = lista[i].x * 2 + lista[i].w - cx;
        int dy = lista[i].y * 2 + lista[i].h - cy;
        int principal = 0, secundario = 0;
        if (direcao == 0) { if (dx >= 0) continue; principal = -dx; secundario = dy < 0 ? -dy : dy; }
        else if (direcao == 1) { if (dx <= 0) continue; principal = dx; secundario = dy < 0 ? -dy : dy; }
        else if (direcao == 2) { if (dy >= 0) continue; principal = -dy; secundario = dx < 0 ? -dx : dx; }
        else { if (dy <= 0) continue; principal = dy; secundario = dx < 0 ? -dx : dx; }
        long nota = (long)principal + (long)secundario * 3L;
        if (nota < melhorNota) { melhorNota = nota; melhor = i; }
    }
    if (melhor >= 0) ftCalcBotao = melhor;
    return melhor >= 0;
}

static void ftCalcPressionar(void) {
    FtCalcTecla lista[FT_CALC_MAX_TECLAS];
    int n = ftCalcMontarTeclas(lista, FT_CALC_MAX_TECLAS);
    if (n <= 0) return;
    if (ftCalcBotao < 0 || ftCalcBotao >= n) ftCalcBotao = 0;
    FtCalcTecla* t = &lista[ftCalcBotao];
    if (t->tipo == FT_CT_LIMPAR) ftCalcLimpar();
    else if (t->tipo == FT_CT_APAGAR) ftCalcApagar();
    else if (t->tipo == FT_CT_IGUAL) ftCalcIgual();
    else if (t->tipo == FT_CT_2ND) { ftCalc2nd = !ftCalc2nd; ftCalcBotao = 0; }
    else if (t->tipo == FT_CT_GRAU) { ftCalcGraus = !ftCalcGraus; ftCalcAtualizarPrevia(); }
    else if (t->tipo == FT_CT_CIENTIFICA) { ftCalcCientifica = !ftCalcCientifica; ftCalcBotao = 0; }
    else ftCalcInserir(t->token);
}

static void ftCalcIniciarCampos(int cat) {
    if (cat < 0 || cat >= FT_CAT_TOTAL || ftCalcCamposInit[cat]) return;
    double* c = ftCalcCampos[cat];
    for (int i = 0; i < FT_CALC_CAMPOS_MAX; i++) c[i] = 0.0;
    if (cat == FT_CAT_IDADE) { c[0] = 1; c[1] = 1; c[2] = 2000; }
    else if (cat == FT_CAT_IMC) { c[0] = 70; c[1] = 170; }
    else if (cat == FT_CAT_DATA) {
        struct tm t;
        ftDataHora(&t);
        c[0] = t.tm_mday; c[1] = t.tm_mon + 1; c[2] = t.tm_year + 1900;
        c[3] = t.tm_mday; c[4] = t.tm_mon + 1; c[5] = t.tm_year + 1900;
    }
    else if (cat == FT_CAT_DESCONTO) { c[0] = 100; c[1] = 10; }
    else if (cat == FT_CAT_BASE) { c[0] = 10; }
    else if (cat == FT_CAT_TEMPERATURA) { c[0] = 25; c[1] = 0; c[2] = 1; }
    else if (cat == FT_CAT_MOEDA) { c[0] = 100; c[1] = 0; c[2] = 1; }
    else if (cat == FT_CAT_CRIPTO) { c[0] = 1; c[1] = 1; c[2] = 0; }
    else if (cat == FT_CAT_INVESTIMENTO) { c[0] = 1000; c[1] = 100; c[2] = 10; c[3] = 12; }
    else if (cat == FT_CAT_EMPRESTIMO) { c[0] = 10000; c[1] = 2; c[2] = 12; }
    else { c[0] = 1; c[1] = 0; c[2] = 1; }
    ftCalcCamposInit[cat] = true;
}

static void ftCalcSetCampo(int cat, int campo, double valor) {
    if (cat < 0 || cat >= FT_CAT_TOTAL || campo < 0 || campo >= FT_CALC_CAMPOS_MAX) return;
    ftCalcIniciarCampos(cat);
    ftCalcCampos[cat][campo] = valor;
}

static bool ftCalcTemUnidades(int cat) {
    return cat == FT_CAT_AREA || cat == FT_CAT_DADOS || cat == FT_CAT_COMPRIMENTO ||
           cat == FT_CAT_MASSA || cat == FT_CAT_VELOCIDADE || cat == FT_CAT_TEMPERATURA ||
           cat == FT_CAT_TEMPO || cat == FT_CAT_VOLUME || cat == FT_CAT_MOEDA ||
           cat == FT_CAT_CRIPTO;
}

static const FtCalcUnidade* ftCalcTabela(int cat, int* total) {
    *total = 0;
    if (cat == FT_CAT_AREA) { *total = 6; return ftCalcTabArea; }
    if (cat == FT_CAT_DADOS) { *total = 5; return ftCalcTabDados; }
    if (cat == FT_CAT_COMPRIMENTO) { *total = 7; return ftCalcTabComprimento; }
    if (cat == FT_CAT_MASSA) { *total = 6; return ftCalcTabMassa; }
    if (cat == FT_CAT_VELOCIDADE) { *total = 4; return ftCalcTabVelocidade; }
    if (cat == FT_CAT_TEMPO) { *total = 5; return ftCalcTabTempo; }
    if (cat == FT_CAT_VOLUME) { *total = 6; return ftCalcTabVolume; }
    if (cat == FT_CAT_MOEDA) { *total = 6; return ftCalcTabMoeda; }
    if (cat == FT_CAT_CRIPTO) { *total = 10; return ftCalcTabCripto; }
    return NULL;
}

static int ftCalcUnidadeTotal(int cat) {
    if (cat == FT_CAT_TEMPERATURA) return 3;
    int total = 0;
    ftCalcTabela(cat, &total);
    return total;
}

static const char* ftCalcUnidadeNome(int cat, int idx) {
    if (cat == FT_CAT_TEMPERATURA) {
        if (idx < 0 || idx > 2) idx = 0;
        return ftCalcTempNomes[idx];
    }
    int total = 0;
    const FtCalcUnidade* tab = ftCalcTabela(cat, &total);
    if (!tab || total <= 0) return "";
    if (idx < 0 || idx >= total) idx = 0;
    return tab[idx].nome;
}

static double ftCalcConverter(int cat, double valor, int de, int para) {
    if (cat == FT_CAT_TEMPERATURA) {
        if (de < 0 || de > 2) de = 0;
        if (para < 0 || para > 2) para = 1;
        double c = de == 0 ? valor : (de == 1 ? (valor - 32.0) * 5.0 / 9.0 : valor - 273.15);
        if (para == 0) return c;
        if (para == 1) return c * 9.0 / 5.0 + 32.0;
        return c + 273.15;
    }
    int total = 0;
    const FtCalcUnidade* tab = ftCalcTabela(cat, &total);
    if (!tab || total <= 0) return valor;
    if (de < 0 || de >= total) de = 0;
    if (para < 0 || para >= total) para = 0;
    return valor * tab[de].fator / tab[para].fator;
}

static int ftCalcDiasNoMes(int mes, int ano) {
    static const int dias[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (mes < 1 || mes > 12) return 30;
    if (mes == 2 && ((ano % 4 == 0 && ano % 100 != 0) || ano % 400 == 0)) return 29;
    return dias[mes - 1];
}

static bool ftCalcDataValida(int dia, int mes, int ano) {
    return ano >= 1900 && ano <= 2100 && mes >= 1 && mes <= 12 && dia >= 1 && dia <= ftCalcDiasNoMes(mes, ano);
}

static time_t ftCalcDataTm(int dia, int mes, int ano) {
    struct tm t;
    memset(&t, 0, sizeof(t));
    t.tm_mday = dia;
    t.tm_mon = mes - 1;
    t.tm_year = ano - 1900;
    t.tm_hour = 12;
    t.tm_isdst = -1;
    return mktime(&t);
}

static int ftCalcCampoTotal(int cat) {
    if (ftCalcTemUnidades(cat)) return 3;
    if (cat == FT_CAT_IDADE) return 3;
    if (cat == FT_CAT_IMC) return 2;
    if (cat == FT_CAT_DATA) return 6;
    if (cat == FT_CAT_DESCONTO) return 2;
    if (cat == FT_CAT_BASE) return 1;
    if (cat == FT_CAT_INVESTIMENTO) return 4;
    if (cat == FT_CAT_EMPRESTIMO) return 3;
    return 0;
}

static const char* ftCalcCampoRotulo(int cat, int idx) {
    if (ftCalcTemUnidades(cat)) {
        if (idx == 0) return "Valor";
        if (idx == 1) return "De";
        return "Para";
    }
    if (cat == FT_CAT_IDADE) {
        if (idx == 0) return "Dia de nascimento";
        if (idx == 1) return "Mes de nascimento";
        return "Ano de nascimento";
    }
    if (cat == FT_CAT_IMC) return idx == 0 ? "Peso (kg)" : "Altura (cm)";
    if (cat == FT_CAT_DATA) {
        if (idx == 0) return "Dia inicial";
        if (idx == 1) return "Mes inicial";
        if (idx == 2) return "Ano inicial";
        if (idx == 3) return "Dia final";
        if (idx == 4) return "Mes final";
        return "Ano final";
    }
    if (cat == FT_CAT_DESCONTO) return idx == 0 ? "Preco (R$)" : "Desconto (%)";
    if (cat == FT_CAT_BASE) return "Numero decimal";
    if (cat == FT_CAT_INVESTIMENTO) {
        if (idx == 0) return "Valor inicial (R$)";
        if (idx == 1) return "Aporte mensal (R$)";
        if (idx == 2) return "Juros ao ano (%)";
        return "Meses";
    }
    if (cat == FT_CAT_EMPRESTIMO) {
        if (idx == 0) return "Valor emprestado (R$)";
        if (idx == 1) return "Juros ao ano (%)";
        return "Meses";
    }
    return "";
}

static void ftCalcCampoTexto(int cat, int idx, char* saida, int tam) {
    ftCalcIniciarCampos(cat);
    double v = ftCalcCampos[cat][idx];
    if (ftCalcTemUnidades(cat) && idx >= 1) {
        snprintf(saida, tam, "%s", ftCalcUnidadeNome(cat, (int)v));
        return;
    }
    if (cat == FT_CAT_IDADE || cat == FT_CAT_DATA) {
        int pos = (cat == FT_CAT_DATA && idx >= 3) ? idx - 3 : idx;
        int valor = (int)(v + (v >= 0 ? 0.5 : -0.5));
        if (pos == 0) snprintf(saida, tam, "%02d", valor);
        else if (pos == 1) snprintf(saida, tam, "%02d", valor);
        else snprintf(saida, tam, "%04d", valor);
        return;
    }
    if (cat == FT_CAT_IMC) {
        if (idx == 0) snprintf(saida, tam, "%.1f", v);
        else snprintf(saida, tam, "%.0f", v);
        return;
    }
    if (cat == FT_CAT_DESCONTO) {
        if (idx == 0) snprintf(saida, tam, "%.2f", v);
        else snprintf(saida, tam, "%.1f", v);
        return;
    }
    if (cat == FT_CAT_BASE) { snprintf(saida, tam, "%.0f", v); return; }
    if (cat == FT_CAT_INVESTIMENTO) {
        if (idx == 0 || idx == 1) snprintf(saida, tam, "%.2f", v);
        else if (idx == 2) snprintf(saida, tam, "%.2f", v);
        else snprintf(saida, tam, "%.0f", v);
        return;
    }
    if (cat == FT_CAT_EMPRESTIMO) {
        if (idx == 0) snprintf(saida, tam, "%.2f", v);
        else if (idx == 1) snprintf(saida, tam, "%.2f", v);
        else snprintf(saida, tam, "%.0f", v);
        return;
    }
    if (cat == FT_CAT_MOEDA) snprintf(saida, tam, "%.2f", v);
    else snprintf(saida, tam, "%.6g", v);
}

static bool ftCalcCampoNumerico(int cat, int idx) {
    if (ftCalcTemUnidades(cat) && idx >= 1) return false;
    return true;
}

static void ftCalcAjustarCampo(int delta) {
    int cat = ftCalcCategoria;
    ftCalcIniciarCampos(cat);
    int total = ftCalcCampoTotal(cat);
    if (total <= 0) return;
    if (ftCalcCampo < 0 || ftCalcCampo >= total) ftCalcCampo = 0;
    double* c = ftCalcCampos[cat];
    int idx = ftCalcCampo;

    if (ftCalcTemUnidades(cat)) {
        if (idx >= 1) {
            int n = ftCalcUnidadeTotal(cat);
            int u = (int)(c[idx] + (c[idx] >= 0 ? 0.5 : -0.5));
            if (n > 0) u = (u + delta) % n;
            if (u < 0) u += n;
            c[idx] = u;
        }
        else {
            c[0] += delta;
            if (cat == FT_CAT_MOEDA || cat == FT_CAT_CRIPTO) { if (c[0] < 0) c[0] = 0; }
            else if (cat == FT_CAT_TEMPERATURA) { if (c[0] < -273.15) c[0] = -273.15; }
            else if (c[0] < 0) c[0] = 0;
        }
        return;
    }

    if (cat == FT_CAT_IDADE || cat == FT_CAT_DATA) {
        int base = (cat == FT_CAT_DATA && idx >= 3) ? 3 : 0;
        int sub = idx - base;
        int dia = (int)(c[base] + 0.5), mes = (int)(c[base + 1] + 0.5), ano = (int)(c[base + 2] + 0.5);
        if (sub == 0) {
            int maximo = ftCalcDiasNoMes(mes, ano);
            dia += delta;
            if (dia < 1) dia = maximo;
            if (dia > maximo) dia = 1;
            c[base] = dia;
        }
        else if (sub == 1) {
            mes += delta;
            while (mes < 1) mes += 12;
            while (mes > 12) mes -= 12;
            c[base + 1] = mes;
            int maximo = ftCalcDiasNoMes(mes, ano);
            if (dia > maximo) c[base] = maximo;
        }
        else {
            ano += delta;
            if (ano < 1900) ano = 1900;
            if (ano > 2100) ano = 2100;
            c[base + 2] = ano;
            int maximo = ftCalcDiasNoMes(mes, ano);
            if (dia > maximo) c[base] = maximo;
        }
        return;
    }

    if (cat == FT_CAT_IMC) {
        if (idx == 0) { c[0] += delta; if (c[0] < 1) c[0] = 1; if (c[0] > 500) c[0] = 500; }
        else { c[1] += delta; if (c[1] < 30) c[1] = 30; if (c[1] > 250) c[1] = 250; }
        return;
    }
    if (cat == FT_CAT_DESCONTO) {
        if (idx == 0) { c[0] += delta; if (c[0] < 0) c[0] = 0; }
        else { c[1] += delta; if (c[1] < 0) c[1] = 0; if (c[1] > 100) c[1] = 100; }
        return;
    }
    if (cat == FT_CAT_BASE) {
        c[0] += delta;
        if (c[0] < 0) c[0] = 0;
        if (c[0] > 9007199254740992.0) c[0] = 9007199254740992.0;
        return;
    }
    if (cat == FT_CAT_INVESTIMENTO) {
        if (idx == 0 || idx == 1) { c[idx] += delta * (idx == 0 ? 100 : 10); if (c[idx] < 0) c[idx] = 0; }
        else if (idx == 2) { c[idx] += delta * 0.1; if (c[idx] < -99) c[idx] = -99; if (c[idx] > 1000) c[idx] = 1000; }
        else { c[idx] += delta; if (c[idx] < 1) c[idx] = 1; if (c[idx] > 1200) c[idx] = 1200; }
        return;
    }
    if (cat == FT_CAT_EMPRESTIMO) {
        if (idx == 0) { c[idx] += delta * 100; if (c[idx] < 0) c[idx] = 0; }
        else if (idx == 1) { c[idx] += delta * 0.1; if (c[idx] < 0) c[idx] = 0; if (c[idx] > 1000) c[idx] = 1000; }
        else { c[idx] += delta; if (c[idx] < 1) c[idx] = 1; if (c[idx] > 1200) c[idx] = 1200; }
    }
}

static void ftCalcBinario(long long valor, char* saida, int tam) {
    unsigned long long u = valor < 0 ? (unsigned long long)(-valor) : (unsigned long long)valor;
    char temp[80];
    int n = 0;
    if (u == 0) temp[n++] = '0';
    while (u > 0 && n < 78) { temp[n++] = (char)('0' + (u & 1)); u >>= 1; }
    int p = 0;
    if (valor < 0 && p < tam - 1) saida[p++] = '-';
    while (n > 0 && p < tam - 1) saida[p++] = temp[--n];
    saida[p] = 0;
}

static int ftCalcResultados(int cat, char linhas[FT_CALC_LINHAS_MAX][128]) {
    ftCalcIniciarCampos(cat);
    double* c = ftCalcCampos[cat];
    int n = 0;
    if (ftCalcTemUnidades(cat)) {
        int total = ftCalcUnidadeTotal(cat);
        if (total <= 0) return 0;
        int de = (int)(c[1] + (c[1] >= 0 ? 0.5 : -0.5));
        int para = (int)(c[2] + (c[2] >= 0 ? 0.5 : -0.5));
        if (de < 0 || de >= total) de = 0;
        if (para < 0 || para >= total) para = 0;
        double r = ftCalcConverter(cat, c[0], de, para);
        snprintf(linhas[n++], 128, "%.6g %s = %.6g %s", c[0], ftCalcUnidadeNome(cat, de), r, ftCalcUnidadeNome(cat, para));
        if (cat == FT_CAT_MOEDA) snprintf(linhas[n++], 128, "Taxa de referencia; veja COTACOES ao vivo.");
        if (cat == FT_CAT_CRIPTO) snprintf(linhas[n++], 128, "Valor de referencia; veja COTACOES ao vivo.");
        return n;
    }
    if (cat == FT_CAT_IDADE) {
        int dia = (int)(c[0] + 0.5), mes = (int)(c[1] + 0.5), ano = (int)(c[2] + 0.5);
        if (!ftCalcDataValida(dia, mes, ano)) { snprintf(linhas[n++], 128, "Data de nascimento invalida."); return n; }
        struct tm hoje;
        ftDataHora(&hoje);
        int hd = hoje.tm_mday, hm = hoje.tm_mon + 1, ha = hoje.tm_year + 1900;
        if (ano > ha || (ano == ha && (mes > hm || (mes == hm && dia > hd)))) {
            snprintf(linhas[n++], 128, "A data de nascimento esta no futuro.");
            return n;
        }
        int anos = ha - ano, meses = hm - mes, dias = hd - dia;
        if (dias < 0) {
            meses--;
            int pm = hm - 1, pa = ha;
            if (pm == 0) { pm = 12; pa--; }
            dias += ftCalcDiasNoMes(pm, pa);
        }
        if (meses < 0) { anos--; meses += 12; }
        snprintf(linhas[n++], 128, "Idade: %d anos, %d meses e %d dias.", anos, meses, dias);
        snprintf(linhas[n++], 128, "Nascimento: %02d/%02d/%04d", dia, mes, ano);
        time_t t1 = ftCalcDataTm(dia, mes, ano);
        time_t t2 = ftCalcDataTm(hd, hm, ha);
        long long total = (long long)((double)(t2 - t1) / 86400.0 + 0.5);
        if (total >= 0) snprintf(linhas[n++], 128, "Total de dias vividos: %lld", total);
        return n;
    }
    if (cat == FT_CAT_IMC) {
        double peso = c[0], altura = c[1] / 100.0;
        if (peso <= 0 || altura <= 0) { snprintf(linhas[n++], 128, "Informe peso e altura validos."); return n; }
        double imc = peso / (altura * altura);
        const char* classe = "Obesidade grau III";
        if (imc < 18.5) classe = "Abaixo do peso";
        else if (imc < 25.0) classe = "Peso normal";
        else if (imc < 30.0) classe = "Sobrepeso";
        else if (imc < 35.0) classe = "Obesidade grau I";
        else if (imc < 40.0) classe = "Obesidade grau II";
        snprintf(linhas[n++], 128, "IMC: %.1f", imc);
        snprintf(linhas[n++], 128, "Classificacao: %s", classe);
        return n;
    }
    if (cat == FT_CAT_DATA) {
        int d1 = (int)(c[0] + 0.5), m1 = (int)(c[1] + 0.5), a1 = (int)(c[2] + 0.5);
        int d2 = (int)(c[3] + 0.5), m2 = (int)(c[4] + 0.5), a2 = (int)(c[5] + 0.5);
        if (!ftCalcDataValida(d1, m1, a1) || !ftCalcDataValida(d2, m2, a2)) {
            snprintf(linhas[n++], 128, "Data invalida.");
            return n;
        }
        time_t t1 = ftCalcDataTm(d1, m1, a1);
        time_t t2 = ftCalcDataTm(d2, m2, a2);
        long long dias = (long long)((double)(t2 - t1) / 86400.0 + (t2 >= t1 ? 0.5 : -0.5));
        snprintf(linhas[n++], 128, "Diferenca: %lld dias", dias);
        long long absd = dias < 0 ? -dias : dias;
        snprintf(linhas[n++], 128, "Semanas: %lld e %lld dias", absd / 7, absd % 7);
        snprintf(linhas[n++], 128, "%02d/%02d/%04d ate %02d/%02d/%04d", d1, m1, a1, d2, m2, a2);
        return n;
    }
    if (cat == FT_CAT_DESCONTO) {
        double preco = c[0], pct = c[1];
        double final = preco * (1.0 - pct / 100.0);
        snprintf(linhas[n++], 128, "Preco final: R$ %.2f", final);
        snprintf(linhas[n++], 128, "Economia: R$ %.2f", preco - final);
        return n;
    }
    if (cat == FT_CAT_BASE) {
        long long v = (long long)(c[0] + (c[0] >= 0 ? 0.5 : -0.5));
        char bin[96];
        ftCalcBinario(v, bin, sizeof(bin));
        snprintf(linhas[n++], 128, "Decimal: %lld", v);
        snprintf(linhas[n++], 128, "Binario: %s", bin);
        snprintf(linhas[n++], 128, "Octal: %llo", (unsigned long long)v);
        snprintf(linhas[n++], 128, "Hexadecimal: %llx", (unsigned long long)v);
        return n;
    }
    if (cat == FT_CAT_INVESTIMENTO) {
        double inicial = c[0], aporte = c[1], taxaAno = c[2], meses = c[3];
        int m = (int)(meses + 0.5);
        if (m < 1) { snprintf(linhas[n++], 128, "Informe os meses."); return n; }
        double i = taxaAno / 1200.0;
        if (i <= -1.0) { snprintf(linhas[n++], 128, "Taxa invalida."); return n; }
        double fator = pow(1.0 + i, m);
        double montante = fabs(i) < 0.000000000001 ? inicial + aporte * m : inicial * fator + aporte * (fator - 1.0) / i;
        double investido = inicial + aporte * m;
        snprintf(linhas[n++], 128, "Montante: R$ %.2f", montante);
        snprintf(linhas[n++], 128, "Investido: R$ %.2f", investido);
        snprintf(linhas[n++], 128, "Juros: R$ %.2f", montante - investido);
        return n;
    }
    if (cat == FT_CAT_EMPRESTIMO) {
        double valor = c[0], taxaAno = c[1], meses = c[2];
        int m = (int)(meses + 0.5);
        if (valor <= 0 || m < 1) { snprintf(linhas[n++], 128, "Informe valor e meses."); return n; }
        double i = taxaAno / 1200.0;
        if (i <= -1.0) { snprintf(linhas[n++], 128, "Taxa invalida."); return n; }
        double parcela = fabs(i) < 0.000000000001 ? valor / m : valor * i / (1.0 - pow(1.0 + i, -m));
        double total = parcela * m;
        snprintf(linhas[n++], 128, "Parcela: R$ %.2f", parcela);
        snprintf(linhas[n++], 128, "Total: R$ %.2f", total);
        snprintf(linhas[n++], 128, "Juros: R$ %.2f", total - valor);
        return n;
    }
    return n;
}

// ---------------------------------------------------------------- cotacoes e acoes
#define FT_QUOTE_MAX 40
#define FT_QUOTE_PONTOS 512
#define FT_QUOTE_FONTE_YAHOO 0
#define FT_QUOTE_FONTE_COINGECKO 1
#define FT_QUOTE_FONTE_NENHUMA 2

struct FtQuote {
    const char* simbolo;
    const char* nome;
    const char* yahoo;
    int fonte;
    char preco[32];
    char variacao[32];
    double pontos[FT_QUOTE_PONTOS];
    int total;
    double minimo, maximo;
    double quando;
    int erro;
    bool ok;
    volatile bool baixando;
};

struct FtQuoteDef {
    const char* simbolo;
    const char* nome;
    const char* yahoo;
    int grupo;
    int fonte;
};

static const FtQuoteDef ftQuoteDefs[] = {
    { "USD/BRL", "Dolar americano", "BRL=X", 0, FT_QUOTE_FONTE_YAHOO },
    { "EUR/BRL", "Euro", "EURBRL=X", 0, FT_QUOTE_FONTE_YAHOO },
    { "GBP/BRL", "Libra esterlina", "GBPBRL=X", 0, FT_QUOTE_FONTE_YAHOO },
    { "ARS/BRL", "Peso argentino", "ARSBRL=X", 0, FT_QUOTE_FONTE_YAHOO },
    { "JPY/BRL", "Iene", "JPYBRL=X", 0, FT_QUOTE_FONTE_YAHOO },
    { "BNB/BRL", "BNB", "binancecoin", 0, FT_QUOTE_FONTE_COINGECKO },
    { "BTC/BRL", "Bitcoin", "bitcoin", 0, FT_QUOTE_FONTE_COINGECKO },
    { "ETH/BRL", "Ethereum", "ethereum", 0, FT_QUOTE_FONTE_COINGECKO },
    { "SOL/BRL", "Solana", "solana", 0, FT_QUOTE_FONTE_COINGECKO },
    { "XRP/BRL", "XRP", "ripple", 0, FT_QUOTE_FONTE_COINGECKO },
    { "DOGE/BRL", "Dogecoin", "dogecoin", 0, FT_QUOTE_FONTE_COINGECKO },
    { "USDT/BRL", "Tether", "tether", 0, FT_QUOTE_FONTE_COINGECKO },
    { "TTWO", "Take-Two Interactive", "TTWO", 1, FT_QUOTE_FONTE_YAHOO },
    { "ROCKSTAR", "Rockstar (Take-Two)", "TTWO", 1, FT_QUOTE_FONTE_YAHOO },
    { "RBLX", "Roblox", "RBLX", 1, FT_QUOTE_FONTE_YAHOO },
    { "EA", "Electronic Arts", "EA", 1, FT_QUOTE_FONTE_YAHOO },
    { "NTDOY", "Nintendo", "NTDOY", 1, FT_QUOTE_FONTE_YAHOO },
    { "SONY", "Sony", "SONY", 1, FT_QUOTE_FONTE_YAHOO },
    { "U", "Unity", "U", 1, FT_QUOTE_FONTE_YAHOO },
    { "TCEHY", "Tencent", "TCEHY", 1, FT_QUOTE_FONTE_YAHOO },
    { "MSFT", "Microsoft / Xbox", "MSFT", 1, FT_QUOTE_FONTE_YAHOO },
    { "AAPL", "Apple", "AAPL", 1, FT_QUOTE_FONTE_YAHOO },
    { "NVDA", "Nvidia", "NVDA", 1, FT_QUOTE_FONTE_YAHOO },
    { "GOOGL", "Google", "GOOGL", 1, FT_QUOTE_FONTE_YAHOO },
    { "META", "Facebook / Meta", "META", 1, FT_QUOTE_FONTE_YAHOO },
    { "MELI", "Mercado Livre", "MELI", 1, FT_QUOTE_FONTE_YAHOO },
    { "SE", "Sea Ltd (Shopee)", "SE", 1, FT_QUOTE_FONTE_YAHOO },
    { "NU", "Nubank", "NU", 1, FT_QUOTE_FONTE_YAHOO },
    { "BYTEDANCE", "TikTok (ByteDance, privada)", "", 1, FT_QUOTE_FONTE_NENHUMA },
    { "PETR4", "Petrobras PN", "PETR4.SA", 1, FT_QUOTE_FONTE_YAHOO },
    { "VALE3", "Vale ON", "VALE3.SA", 1, FT_QUOTE_FONTE_YAHOO },
    { "ITUB4", "Itau PN", "ITUB4.SA", 1, FT_QUOTE_FONTE_YAHOO },
    { "BBDC4", "Bradesco PN", "BBDC4.SA", 1, FT_QUOTE_FONTE_YAHOO },
    { "BBAS3", "Banco do Brasil", "BBAS3.SA", 1, FT_QUOTE_FONTE_YAHOO },
    { "ABEV3", "Ambev ON", "ABEV3.SA", 1, FT_QUOTE_FONTE_YAHOO },
    { "MGLU3", "Magazine Luiza", "MGLU3.SA", 1, FT_QUOTE_FONTE_YAHOO },
    { "WEGE3", "WEG ON", "WEGE3.SA", 1, FT_QUOTE_FONTE_YAHOO },
    { "TSLA", "Tesla", "TSLA", 1, FT_QUOTE_FONTE_YAHOO }
};

static FtQuote ftQuotes[FT_QUOTE_MAX];
static int ftQuoteAtivos[FT_QUOTE_MAX];
static int ftQuoteAtivosTotal = 0;
static int ftQuoteTotal = 0;
static int ftQuoteSel = 0;
static int ftQuoteOff = 0;
static int ftQuoteGrupo = -1;
static int ftQuotePeriodo = 0;
static int ftQuoteDias = 30;
static long long ftQuoteInicioEpoch = 0;
static long long ftQuoteFimEpoch = 0;
static bool ftQuoteCalAberto = false;
static int ftQuoteCalEtapa = 0;
static int ftQuoteCalAno = 0;
static int ftQuoteCalMes = 0;
static int ftQuoteCalDia = 1;

static int ftQuoteDefTotal(void) {
    return (int)(sizeof(ftQuoteDefs) / sizeof(ftQuoteDefs[0]));
}

static int ftQuoteDefIndex(int grupo, const char* simbolo) {
    if (!simbolo) return -1;
    for (int i = 0; i < ftQuoteDefTotal(); i++) {
        if (ftQuoteDefs[i].grupo == grupo && !strcmp(ftQuoteDefs[i].simbolo, simbolo)) return i;
    }
    return -1;
}

static const char* ftQuoteArquivoLista(int grupo) {
    return grupo == 0 ? FT_CONF "/cotacoes_lista.txt" : FT_CONF "/acoes_lista.txt";
}

static void ftQuoteListaPadrao(int grupo, char lista[FT_QUOTE_MAX][64], int* total) {
    static const char* g0[] = {
        "USD/BRL", "EUR/BRL", "GBP/BRL", "ARS/BRL", "JPY/BRL",
        "BNB/BRL", "BTC/BRL", "ETH/BRL", "SOL/BRL", "XRP/BRL", "DOGE/BRL", "USDT/BRL"
    };
    static const char* g1[] = {
        "TTWO", "ROCKSTAR", "RBLX", "EA", "NTDOY", "SONY", "U", "TCEHY", "MSFT",
        "AAPL", "NVDA", "GOOGL", "META", "MELI", "SE", "NU", "BYTEDANCE"
    };
    const char** src = grupo == 0 ? g0 : g1;
    int n = grupo == 0 ? (int)(sizeof(g0) / sizeof(g0[0])) : (int)(sizeof(g1) / sizeof(g1[0]));
    *total = 0;
    for (int i = 0; i < n && *total < FT_QUOTE_MAX; i++) {
        snprintf(lista[*total], 64, "%s", src[i]);
        (*total)++;
    }
}

static void ftQuoteSalvarLista(int grupo) {
    ftMkdirs(FT_CONF);
    FILE* f = fopen(ftQuoteArquivoLista(grupo), "w");
    if (!f) return;
    for (int i = 0; i < ftQuoteAtivosTotal; i++) {
        int idx = ftQuoteAtivos[i];
        if (idx >= 0 && idx < ftQuoteDefTotal()) fprintf(f, "%s\n", ftQuoteDefs[idx].simbolo);
    }
    fclose(f);
}

static void ftQuoteCarregarLista(int grupo) {
    char lista[FT_QUOTE_MAX][64];
    int total = 0;
    ftQuoteAtivosTotal = 0;
    ftMkdirs(FT_CONF);
    FILE* f = fopen(ftQuoteArquivoLista(grupo), "r");
    if (f) {
        char linha[128];
        while (fgets(linha, sizeof(linha), f) && ftQuoteAtivosTotal < FT_QUOTE_MAX) {
            char* s = linha;
            while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
            char* e = s + strlen(s);
            while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) e--;
            *e = 0;
            int idx = ftQuoteDefIndex(grupo, s);
            if (idx >= 0) ftQuoteAtivos[ftQuoteAtivosTotal++] = idx;
        }
        fclose(f);
    }
    if (ftQuoteAtivosTotal == 0) {
        ftQuoteListaPadrao(grupo, lista, &total);
        for (int i = 0; i < total; i++) {
            int idx = ftQuoteDefIndex(grupo, lista[i]);
            if (idx >= 0) ftQuoteAtivos[ftQuoteAtivosTotal++] = idx;
        }
        ftQuoteSalvarLista(grupo);
    }
}

static void ftQuoteIniciarGrupo(int grupo) {
    int periodo = ftQuotePeriodo, dias = ftQuoteDias;
    ftQuoteGrupo = grupo;
    ftQuoteTotal = 0;
    ftQuoteSel = 0;
    ftQuoteOff = 0;
    ftQuotePeriodo = periodo;
    ftQuoteDias = dias;
    ftQuoteCarregarLista(grupo);
    for (int i = 0; i < ftQuoteAtivosTotal && ftQuoteTotal < FT_QUOTE_MAX; i++) {
        const FtQuoteDef* def = &ftQuoteDefs[ftQuoteAtivos[i]];
        FtQuote* q = &ftQuotes[ftQuoteTotal++];
        memset(q, 0, sizeof(*q));
        q->simbolo = def->simbolo;
        q->nome = def->nome;
        q->yahoo = def->yahoo;
        q->fonte = def->fonte;
        snprintf(q->preco, sizeof(q->preco), "--");
        snprintf(q->variacao, sizeof(q->variacao), "--");
    }
}

static void ftQuoteUrl(const FtQuote* q, char* url, int tam) {
    int dias = ftQuotePeriodo == 0 ? 1 : (ftQuotePeriodo == 1 ? 30 : (ftQuotePeriodo == 2 ? 365 : ftQuoteDias));
    if (ftQuotePeriodo == 3 && ftQuoteInicioEpoch > 0 && ftQuoteFimEpoch > ftQuoteInicioEpoch) {
        long long calculado = (ftQuoteFimEpoch - ftQuoteInicioEpoch) / 86400LL;
        if (calculado > 0) dias = calculado > 3650 ? 3650 : (int)calculado;
    }
    if (dias < 1) dias = 1;
    if (dias > 3650) dias = 3650;
    if (q->fonte == FT_QUOTE_FONTE_COINGECKO) {
        snprintf(url, tam, "https://api.coingecko.com/api/v3/coins/%s/market_chart?vs_currency=brl&days=%d%s", q->yahoo, dias, dias >= 2 ? "&interval=daily" : "");
        return;
    }
    char query[180];
    if (ftQuotePeriodo == 0) snprintf(query, sizeof(query), "range=1d&interval=5m");
    else if (ftQuotePeriodo == 1) snprintf(query, sizeof(query), "range=1mo&interval=1d");
    else if (ftQuotePeriodo == 2) snprintf(query, sizeof(query), "range=1y&interval=1wk");
    else {
        const char* intervalo = dias <= 2 ? "5m" : (dias <= 45 ? "1d" : (dias <= 400 ? "1wk" : "1mo"));
        long long fim = ftQuoteFimEpoch > 0 ? ftQuoteFimEpoch : (long long)time(NULL);
        long long inicio = ftQuoteInicioEpoch > 0 ? ftQuoteInicioEpoch : fim - (long long)dias * 86400LL;
        if (inicio >= fim) inicio = fim - 86400LL;
        snprintf(query, sizeof(query), "period1=%lld&period2=%lld&interval=%s", inicio, fim, intervalo);
    }
    snprintf(url, tam, "https://query1.finance.yahoo.com/v8/finance/chart/%s?%s&includePrePost=false", q->yahoo, query);
}

static bool ftQuoteNumero(const char* base, const char* campo, double* valor) {
    if (!base || !campo) return false;
    const char* p = strstr(base, campo);
    if (!p) return false;
    p += strlen(campo);
    while (*p == ' ' || *p == ':') p++;
    if (strncmp(p, "null", 4) == 0) return false;
    char* fim = NULL;
    double v = strtod(p, &fim);
    if (fim == p) return false;
    *valor = v;
    return true;
}

static void ftQuotePrecoTexto(double v, char* saida, int tam) {
    if (v >= 1000.0) snprintf(saida, tam, "%.2f", v);
    else if (v >= 1.0) snprintf(saida, tam, "%.4f", v);
    else snprintf(saida, tam, "%.6f", v);
}

static void* ftQuoteThread(void* arg) {
    int cod = (int)(intptr_t)arg;
    int grupo = cod >> 8;
    int idx = cod & 255;
    if (grupo != ftQuoteGrupo || idx < 0 || idx >= ftQuoteTotal) return NULL;
    FtQuote* q = &ftQuotes[idx];
    char url[600];
    ftQuoteUrl(q, url, sizeof(url));
    char* r = NULL;
    size_t tam = 0;
    int st = hnHttpGet(url, &r, &tam);
    if (grupo != ftQuoteGrupo) { free(r); return NULL; }
    q->ok = false;
    if (st == 200 && r) {
        q->total = 0;
        q->minimo = 0.0;
        q->maximo = 0.0;
        double preco = 0.0, anterior = 0.0, pct = 0.0;
        bool temPct = false;
        if (q->fonte == 1) {
            const char* prices = strstr(r, "\"prices\":[");
            if (prices) {
                const char* p = prices + 10;
                while (*p && q->total < FT_QUOTE_PONTOS) {
                    while (*p == ' ' || *p == ',' || *p == '[' || *p == '\n' || *p == '\r' ||
                           (*p == ']' && p[1] == ',')) p++;
                    if (!*p || *p == ']') break;
                    char* fim = NULL;
                    double ts = strtod(p, &fim);
                    if (fim == p) break;
                    p = fim;
                    while (*p == ' ' || *p == ',') p++;
                    if (!*p || *p == ']') break;
                    double v = strtod(p, &fim);
                    if (fim == p) break;
                    p = fim;
                    (void)ts;
                    if (q->total == 0) { q->minimo = v; q->maximo = v; }
                    else {
                        if (v < q->minimo) q->minimo = v;
                        if (v > q->maximo) q->maximo = v;
                    }
                    q->pontos[q->total++] = v;
                }
            }
            if (q->total > 0) {
                preco = q->pontos[q->total - 1];
                anterior = q->pontos[0];
            }
        }
        else {
            const char* meta = strstr(r, "\"meta\":{");
            bool temPreco = meta && ftQuoteNumero(meta, "\"regularMarketPrice\"", &preco);
            if (meta) {
                ftQuoteNumero(meta, "\"chartPreviousClose\"", &anterior);
                temPct = ftQuoteNumero(meta, "\"regularMarketChangePercent\"", &pct);
            }
            const char* close = strstr(r, "\"close\":[");
            if (close) {
                const char* p = close + 9;
                while (*p && *p != ']' && q->total < FT_QUOTE_PONTOS) {
                    while (*p == ' ' || *p == ',' || *p == '\n' || *p == '\r' || *p == '\t') p++;
                    if (!*p || *p == ']') break;
                    if (strncmp(p, "null", 4) == 0) { p += 4; continue; }
                    char* fim = NULL;
                    double v = strtod(p, &fim);
                    if (fim == p) break;
                    p = fim;
                    if (q->total == 0) { q->minimo = v; q->maximo = v; }
                    else {
                        if (v < q->minimo) q->minimo = v;
                        if (v > q->maximo) q->maximo = v;
                    }
                    q->pontos[q->total++] = v;
                }
            }
            if (!temPreco && q->total > 0) preco = q->pontos[q->total - 1];
        }
        if (preco > 0.0) {
            ftQuotePrecoTexto(preco, q->preco, sizeof(q->preco));
            if (temPct) snprintf(q->variacao, sizeof(q->variacao), "%+.2f%%", pct);
            else if (anterior > 0.0) snprintf(q->variacao, sizeof(q->variacao), "%+.2f%%", (preco - anterior) * 100.0 / anterior);
            else snprintf(q->variacao, sizeof(q->variacao), "--");
            q->ok = true;
        }
        q->erro = q->ok ? 0 : -1;
    }
    else {
        q->erro = st;
        q->ok = false;
    }
    free(r);
    q->quando = ftSegundos();
    q->baixando = false;
    return NULL;
}

static void ftQuoteAtualizar(int idx) {
    if (idx < 0 || idx >= ftQuoteTotal || ftQuotes[idx].baixando) return;
    FtQuote* q = &ftQuotes[idx];
    if (q->fonte == FT_QUOTE_FONTE_NENHUMA) {
        q->quando = ftSegundos();
        q->ok = false;
        q->erro = 0;
        return;
    }
    q->baixando = true;
    q->erro = 0;
    int cod = (ftQuoteGrupo << 8) | idx;
    pthread_t th;
    if (pthread_create(&th, NULL, ftQuoteThread, (void*)(intptr_t)cod) != 0) q->baixando = false;
    else pthread_detach(th);
}

static void ftQuoteAtualizarTodos(void) {
    for (int i = 0; i < ftQuoteTotal; i++) ftQuoteAtualizar(i);
}

static void ftQuoteRecarregar(int grupo) {
    int sel = ftQuoteSel;
    int periodo = ftQuotePeriodo, dias = ftQuoteDias;
    ftQuoteSalvarLista(grupo);
    ftQuoteIniciarGrupo(grupo);
    ftQuotePeriodo = periodo;
    ftQuoteDias = dias;
    if (sel < 0) sel = 0;
    if (sel >= ftQuoteTotal) sel = ftQuoteTotal - 1;
    ftQuoteSel = sel;
    ftQuoteAtualizarTodos();
}

static uint32_t* ftTelaPixels = NULL;
static char ftQuoteClipboard[256] = "";
static char ftQuoteAviso[160] = "";

enum {
    FT_QMENU_NENHUM = 0,
    FT_QMENU_COPIAR,
    FT_QMENU_OPCOES,
    FT_QMENU_BUSCA
};

static int ftQuoteMenu = FT_QMENU_NENHUM;
static int ftQuoteMenuSel = 0;
static bool ftQuotePrintPendente = false;
static char ftQuoteBuscaTexto[64] = "";
static int ftQuoteBuscaRes[FT_QUOTE_MAX];
static int ftQuoteBuscaTotal = 0;
static int ftQuoteBuscaSel = 0;

static bool ftQuoteContemSemCaixa(const char* texto, const char* procurado) {
    if (!texto || !procurado || !procurado[0]) return true;
    char a[128], b[64];
    int n = 0;
    for (; texto[n] && n < 127; n++) a[n] = (char)tolower((unsigned char)texto[n]);
    a[n] = 0;
    n = 0;
    for (; procurado[n] && n < 63; n++) b[n] = (char)tolower((unsigned char)procurado[n]);
    b[n] = 0;
    return strstr(a, b) != NULL;
}

static void ftQuoteCopiarAtual(void) {
    if (ftQuoteSel < 0 || ftQuoteSel >= ftQuoteTotal) return;
    FtQuote* q = &ftQuotes[ftQuoteSel];
    if (q->ok) snprintf(ftQuoteClipboard, sizeof(ftQuoteClipboard), "%s - %s: R$ %s (%s)", q->simbolo, q->nome, q->preco, q->variacao);
    else snprintf(ftQuoteClipboard, sizeof(ftQuoteClipboard), "%s - %s: sem cotacao", q->simbolo, q->nome);
    snprintf(ftQuoteAviso, sizeof(ftQuoteAviso), "Copiado: %.120s", ftQuoteClipboard);
}

static bool ftQuotePrintTela(void) {
    if (!ftTelaPixels) {
        snprintf(ftQuoteAviso, sizeof(ftQuoteAviso), "Print indisponivel neste quadro.");
        return false;
    }
    ftMkdirs(FT_BAIXADO);
    struct tm t;
    ftDataHora(&t);
    char nome[80], caminho[320];
    snprintf(nome, sizeof(nome), "print_%04d%02d%02d_%02d%02d%02d.png",
             t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec);
    snprintf(caminho, sizeof(caminho), "%s/%s", FT_BAIXADO, nome);
    png_image imagem;
    memset(&imagem, 0, sizeof(imagem));
    imagem.version = PNG_IMAGE_VERSION;
    imagem.width = FT_LARGURA;
    imagem.height = FT_ALTURA;
    imagem.format = PNG_FORMAT_BGRA;
    int ok = png_image_write_to_file(&imagem, caminho, 0, ftTelaPixels, FT_LARGURA * 4, NULL);
    if (ok) snprintf(ftQuoteAviso, sizeof(ftQuoteAviso), "Print salvo em baixado/%s", nome);
    else snprintf(ftQuoteAviso, sizeof(ftQuoteAviso), "Falha ao salvar o print.");
    return ok != 0;
}

static void ftQuoteBuscarTitulos(const char* texto) {
    snprintf(ftQuoteBuscaTexto, sizeof(ftQuoteBuscaTexto), "%s", texto ? texto : "");
    ftQuoteBuscaTotal = 0;
    ftQuoteBuscaSel = 0;
    for (int i = 0; i < ftQuoteDefTotal() && ftQuoteBuscaTotal < FT_QUOTE_MAX; i++) {
        const FtQuoteDef* d = &ftQuoteDefs[i];
        if (d->grupo != ftQuoteGrupo) continue;
        if (ftQuoteContemSemCaixa(d->nome, texto) || ftQuoteContemSemCaixa(d->simbolo, texto)) {
            ftQuoteBuscaRes[ftQuoteBuscaTotal++] = i;
        }
    }
    if (ftQuoteBuscaTotal > 0) ftQuoteMenu = FT_QMENU_BUSCA;
    else {
        ftQuoteMenu = FT_QMENU_NENHUM;
        snprintf(ftQuoteAviso, sizeof(ftQuoteAviso), "Nenhum titulo encontrado.");
    }
}

static void ftQuoteAdicionarDef(int defIdx) {
    if (defIdx < 0 || defIdx >= ftQuoteDefTotal()) return;
    int jaTem = 0;
    for (int i = 0; i < ftQuoteAtivosTotal; i++) if (ftQuoteAtivos[i] == defIdx) jaTem = 1;
    if (jaTem) {
        snprintf(ftQuoteAviso, sizeof(ftQuoteAviso), "Esse titulo ja esta na lista.");
        return;
    }
    if (ftQuoteAtivosTotal >= FT_QUOTE_MAX) {
        snprintf(ftQuoteAviso, sizeof(ftQuoteAviso), "Lista cheia. Remova algum titulo.");
        return;
    }
    ftQuoteAtivos[ftQuoteAtivosTotal++] = defIdx;
    int novo = ftQuoteAtivosTotal - 1;
    ftQuoteRecarregar(ftQuoteGrupo);
    ftQuoteSel = novo;
    snprintf(ftQuoteAviso, sizeof(ftQuoteAviso), "Adicionado: %s", ftQuoteDefs[defIdx].simbolo);
}

static void ftQuoteRemoverAtual(void) {
    if (ftQuoteSel < 0 || ftQuoteSel >= ftQuoteAtivosTotal) return;
    int removido = ftQuoteAtivos[ftQuoteSel];
    for (int i = ftQuoteSel; i + 1 < ftQuoteAtivosTotal; i++) ftQuoteAtivos[i] = ftQuoteAtivos[i + 1];
    ftQuoteAtivosTotal--;
    ftQuoteRecarregar(ftQuoteGrupo);
    snprintf(ftQuoteAviso, sizeof(ftQuoteAviso), "Removido: %s", ftQuoteDefs[removido].simbolo);
}

static void ftQuoteMoverAtual(int delta) {
    if (ftQuoteSel < 0 || ftQuoteSel >= ftQuoteAtivosTotal) return;
    int novo = ftQuoteSel + delta;
    if (novo < 0 || novo >= ftQuoteAtivosTotal) return;
    int tmp = ftQuoteAtivos[ftQuoteSel];
    ftQuoteAtivos[ftQuoteSel] = ftQuoteAtivos[novo];
    ftQuoteAtivos[novo] = tmp;
    ftQuoteRecarregar(ftQuoteGrupo);
    ftQuoteSel = novo;
    snprintf(ftQuoteAviso, sizeof(ftQuoteAviso), "Posicao: %d de %d", novo + 1, ftQuoteAtivosTotal);
}

static int ftQuoteDiasNoMes(int ano, int mes) {
    while (mes < 0) { mes += 12; ano--; }
    while (mes > 11) { mes -= 12; ano++; }
    if (mes == 3 || mes == 5 || mes == 8 || mes == 10) return 30;
    if (mes == 1) return ((ano % 4 == 0 && ano % 100 != 0) || ano % 400 == 0) ? 29 : 28;
    return 31;
}

static long long ftQuoteEpochData(int ano, int mes, int dia) {
    while (mes < 0) { mes += 12; ano--; }
    while (mes > 11) { mes -= 12; ano++; }
    int maximo = ftQuoteDiasNoMes(ano, mes);
    if (dia < 1) dia = 1;
    if (dia > maximo) dia = maximo;
    struct tm t;
    memset(&t, 0, sizeof(t));
    t.tm_year = ano - 1900;
    t.tm_mon = mes;
    t.tm_mday = dia;
    t.tm_hour = 12;
    t.tm_isdst = -1;
    return (long long)mktime(&t);
}

static void ftQuoteEpochParaDatas(long long epoch, int* ano, int* mes, int* dia) {
    time_t bruto = (time_t)epoch;
    struct tm* t = localtime(&bruto);
    if (t) {
        *ano = t->tm_year + 1900;
        *mes = t->tm_mon;
        *dia = t->tm_mday;
    }
    else {
        struct tm agora;
        ftDataHora(&agora);
        *ano = agora.tm_year + 1900;
        *mes = agora.tm_mon;
        *dia = agora.tm_mday;
    }
}

static void ftQuoteTmParaCal(const struct tm* t) {
    ftQuoteCalAno = t->tm_year + 1900;
    ftQuoteCalMes = t->tm_mon;
    ftQuoteCalDia = t->tm_mday;
}

static void ftQuoteEpochParaCal(long long epoch) {
    time_t bruto = (time_t)epoch;
    struct tm* t = localtime(&bruto);
    if (t) ftQuoteTmParaCal(t);
    else {
        struct tm agora;
        ftDataHora(&agora);
        ftQuoteTmParaCal(&agora);
    }
}

static void ftQuoteFormatarData(long long epoch, char* saida, int tam) {
    time_t bruto = (time_t)epoch;
    struct tm* t = localtime(&bruto);
    if (t) snprintf(saida, tam, "%02d/%02d/%04d", t->tm_mday, t->tm_mon + 1, t->tm_year + 1900);
    else snprintf(saida, tam, "--/--/----");
}

static void ftQuoteAbrirCalendario(int etapa) {
    long long epoch;
    if (etapa == 0) {
        epoch = ftQuoteInicioEpoch;
        if (epoch <= 0) epoch = (long long)time(NULL) - (long long)ftQuoteDias * 86400LL;
    }
    else {
        epoch = ftQuoteFimEpoch;
        if (epoch <= 0) epoch = ftQuoteInicioEpoch > 0 ? ftQuoteInicioEpoch : (long long)time(NULL);
    }
    ftQuoteCalEtapa = etapa;
    ftQuoteEpochParaCal(epoch);
    ftQuoteCalAberto = true;
    ftQuoteMenu = FT_QMENU_NENHUM;
    snprintf(ftQuoteAviso, sizeof(ftQuoteAviso), "Escolha a data de %s.", etapa == 0 ? "inicio" : "fim");
}

static void ftQuoteCalMover(int tipo, int delta) {
    if (tipo == 0) {
        long long epoch = ftQuoteEpochData(ftQuoteCalAno, ftQuoteCalMes, ftQuoteCalDia) + (long long)delta * 86400LL;
        ftQuoteEpochParaCal(epoch);
    }
    else if (tipo == 1) {
        ftQuoteCalMes += delta;
        while (ftQuoteCalMes < 0) { ftQuoteCalMes += 12; ftQuoteCalAno--; }
        while (ftQuoteCalMes > 11) { ftQuoteCalMes -= 12; ftQuoteCalAno++; }
        int maximo = ftQuoteDiasNoMes(ftQuoteCalAno, ftQuoteCalMes);
        if (ftQuoteCalDia > maximo) ftQuoteCalDia = maximo;
    }
    else {
        ftQuoteCalAno += delta;
        if (ftQuoteCalAno < 2000) ftQuoteCalAno = 2000;
        if (ftQuoteCalAno > 2100) ftQuoteCalAno = 2100;
        int maximo = ftQuoteDiasNoMes(ftQuoteCalAno, ftQuoteCalMes);
        if (ftQuoteCalDia > maximo) ftQuoteCalDia = maximo;
    }
}

static void ftQuoteCalConfirmar(void) {
    long long epoch = ftQuoteEpochData(ftQuoteCalAno, ftQuoteCalMes, ftQuoteCalDia);
    char data[32];
    ftQuoteFormatarData(epoch, data, sizeof(data));
    if (ftQuoteCalEtapa == 0) {
        ftQuoteInicioEpoch = epoch;
        if (ftQuoteFimEpoch > 0 && ftQuoteFimEpoch <= epoch) ftQuoteFimEpoch = 0;
        ftQuoteAbrirCalendario(1);
        return;
    }
    if (ftQuoteInicioEpoch <= 0 || epoch <= ftQuoteInicioEpoch) {
        snprintf(ftQuoteAviso, sizeof(ftQuoteAviso), "A data de fim deve ser maior que a de inicio.");
        return;
    }
    ftQuoteFimEpoch = epoch;
    ftQuoteDias = (int)((ftQuoteFimEpoch - ftQuoteInicioEpoch) / 86400LL);
    if (ftQuoteDias < 1) ftQuoteDias = 1;
    if (ftQuoteDias > 3650) ftQuoteDias = 3650;
    ftQuoteCalAberto = false;
    char inicio[32];
    ftQuoteFormatarData(ftQuoteInicioEpoch, inicio, sizeof(inicio));
    snprintf(ftQuoteAviso, sizeof(ftQuoteAviso), "Periodo: %s ate %s", inicio, data);
    ftQuoteAtualizar(ftQuoteSel);
}

static void ftQuoteAbrir(int grupo) {
    if (grupo != ftQuoteGrupo) {
        ftQuoteIniciarGrupo(grupo);
        ftQuoteAtualizarTodos();
        return;
    }
    if (ftQuoteTotal <= 0) return;
    if (ftQuoteSel < 0 || ftQuoteSel >= ftQuoteTotal) ftQuoteSel = 0;
    if (!ftQuotes[ftQuoteSel].baixando && ftSegundos() - ftQuotes[ftQuoteSel].quando > 60.0) ftQuoteAtualizar(ftQuoteSel);
}

static int ftCalcCategoriaInicio(void) {
    return ftCalcRecurso == 2 ? FT_CAT_MOEDA : (ftCalcRecurso == 1 ? FT_CAT_IDADE : 0);
}

static int ftCalcCategoriaTotal(void) {
    if (ftCalcRecurso == 1) return 13;
    if (ftCalcRecurso == 2) return 4;
    return 0;
}

static void ftCalcTrocarRecurso(int passo) {
    ftCalcRecurso = (ftCalcRecurso + passo + 5) % 5;
    ftCalcListaAberta = false;
    ftQuoteMenu = FT_QMENU_NENHUM;
    if (ftCalcRecurso == 1) ftCalcCategoria = FT_CAT_IDADE;
    else if (ftCalcRecurso == 2) ftCalcCategoria = FT_CAT_MOEDA;
    else ftCalcCategoria = FT_CAT_IDADE;
    ftCalcCampo = 0;
    if (ftCalcRecurso == 3) ftQuoteAbrir(0);
    else if (ftCalcRecurso == 4) ftQuoteAbrir(1);
    ftCalcIniciarCampos(ftCalcCategoria);
}

static void ftCalcTrocarCategoria(int passo) {
    int inicio = ftCalcCategoriaInicio();
    int total = ftCalcCategoriaTotal();
    if (total <= 0) return;
    int atual = ftCalcCategoria - inicio;
    if (atual < 0 || atual >= total) atual = 0;
    atual = (atual + passo + total) % total;
    ftCalcCategoria = inicio + atual;
    ftCalcCampo = 0;
    ftCalcIniciarCampos(ftCalcCategoria);
}

static void ftCalcAbrirLista(void) {
    int cat = ftCalcCategoria;
    if (!ftCalcTemUnidades(cat) || ftCalcCampo < 1) return;
    ftCalcIniciarCampos(cat);
    int total = ftCalcUnidadeTotal(cat);
    if (total <= 0) return;
    int sel = (int)(ftCalcCampos[cat][ftCalcCampo] + 0.5);
    if (sel < 0 || sel >= total) sel = 0;
    ftCalcListaSel = sel;
    ftCalcListaOffset = sel > 4 ? sel - 4 : 0;
    if (ftCalcListaOffset + 9 > total) ftCalcListaOffset = total > 9 ? total - 9 : 0;
    ftCalcListaAberta = true;
}

static void ftCalcListaMover(int delta) {
    int total = ftCalcUnidadeTotal(ftCalcCategoria);
    if (total <= 0) return;
    ftCalcListaSel = (ftCalcListaSel + delta + total) % total;
    if (ftCalcListaSel < ftCalcListaOffset) ftCalcListaOffset = ftCalcListaSel;
    if (ftCalcListaSel >= ftCalcListaOffset + 9) ftCalcListaOffset = ftCalcListaSel - 8;
}

static void ftCalcListaConfirmar(void) {
    int cat = ftCalcCategoria;
    int total = ftCalcUnidadeTotal(cat);
    if (total > 0 && ftCalcCampo >= 1) {
        ftCalcCampos[cat][ftCalcCampo] = ftCalcListaSel;
    }
    ftCalcListaAberta = false;
}

static void ftCalcEditarCampo(void) {
    int cat = ftCalcCategoria;
    int total = ftCalcCampoTotal(cat);
    if (total <= 0) return;
    if (ftCalcCampo < 0 || ftCalcCampo >= total) ftCalcCampo = 0;
    if (!ftCalcCampoNumerico(cat, ftCalcCampo)) { ftCalcAbrirLista(); return; }
    char inicial[40];
    ftCalcCampoTexto(cat, ftCalcCampo, inicial, sizeof(inicial));
    ftCalcImeCat = cat;
    ftCalcImeCampo = ftCalcCampo;
    ftImeAbrir(FT_IME_CALC_VALOR, "Digite o valor", inicial, 24);
}

static void ftCalcDesenharLimitado(uint32_t* p, const char* texto, int tam, int x, int y, int largura, uint32_t cor) {
    if (!texto || !texto[0]) return;
    int maximo = (int)(largura / (tam * 0.56f));
    if (maximo < 1) maximo = 1;
    char temp[256];
    snprintf(temp, sizeof(temp), "%s", texto);
    size_t n = strlen(temp);
    if ((int)n > maximo) {
        if (maximo > 3) temp[maximo - 3] = '.'; temp[maximo - 2] = '.'; temp[maximo - 1] = '.';
        temp[maximo] = 0;
    }
    desenharTexto(p, temp, tam, x, y, cor);
}

static void ftCalcDesenharAbas(uint32_t* p) {
    const char* nomes[5] = { "BASICA", "CONVERSOES", "FINANCEIRO", "COTACOES", "ACOES" };
    for (int i = 0; i < 5; i++) ftAbaDesenhar(p, 60 + i * 300, 98, 286, 44, nomes[i], 22, i == ftCalcRecurso);
    desenharTexto(p, ftFocoAbas ? "Esq/Dir troca   Baixo volta" : "Cima (no topo) ou R1/L1: abas", 18, 1580, 110, ftFocoAbas ? FT_COR_AMARELO : 0xFF536273);
}

static void ftCalcDesenharPadrao(uint32_t* p) {
    ftCaixa(p, 60, 176, 360, 812, FT_COR_CARTAO);
    desenharTexto(p, "HISTORICO", 28, 84, 198, FT_COR_AZUL);
    if (ftCalcHistTotal == 0) {
        desenharTexto(p, "Sem contas ainda.", 20, 84, 260, FT_COR_CINZA);
        desenharTexto(p, "As contas resolvidas", 18, 84, 300, FT_COR_CINZA);
        desenharTexto(p, "aparecem aqui.", 18, 84, 326, FT_COR_CINZA);
    }
    else {
        for (int i = 0; i < ftCalcHistTotal && i < FT_CALC_MAX_HIST; i++) {
            int y = 246 + i * 92;
            if (i > 0) ftCaixa(p, 84, y - 14, 312, 1, 0xFF2A3644);
            ftCalcDesenharLimitado(p, ftCalcHist[i], 18, 84, y, 312, i == 0 ? FT_COR_BRANCO : FT_COR_CINZA);
        }
    }

    ftCaixa(p, 460, 176, 1400, 150, FT_COR_CARTAO);
    if (ftCalcExpr[0]) ftCalcDesenharLimitado(p, ftCalcExpr, 24, 484, 194, 1360, FT_COR_CINZA);
    else desenharTexto(p, "Digite uma conta", 24, 484, 194, FT_COR_CINZA);
    ftCalcDesenharLimitado(p, ftCalcResultado, 60, 484, 230, 1340, ftCalcResultado[0] == 'E' ? FT_COR_VERMELHO : FT_COR_BRANCO);
    desenharTexto(p, ftCalcGraus ? "DEG" : "RAD", 22, 1770, 194, FT_COR_CINZA);
    if (ftCalc2nd) desenharTexto(p, "2nd", 22, 1770, 222, FT_COR_AMARELO);

    FtCalcTecla lista[FT_CALC_MAX_TECLAS];
    int n = ftCalcMontarTeclas(lista, FT_CALC_MAX_TECLAS);
    for (int i = 0; i < n; i++) {
        FtCalcTecla* t = &lista[i];
        bool escolhido = (i == ftCalcBotao);
        uint32_t cor = FT_COR_CARTAO;
        if (t->tipo == FT_CT_IGUAL) cor = 0xFF1F7A4D;
        else if (t->tipo == FT_CT_LIMPAR) cor = 0xFF4A2733;
        else if (t->tipo == FT_CT_APAGAR) cor = 0xFF2A3644;
        else if (t->tipo == FT_CT_2ND || t->tipo == FT_CT_GRAU || t->tipo == FT_CT_CIENTIFICA) cor = 0xFF23384D;
        if (escolhido) cor = FT_COR_AZUL;
        ftCaixa(p, t->x, t->y, t->w, t->h, cor);
        int tam = 36;
        size_t len = strlen(t->rotulo);
        if (len > 6) tam = 22;
        else if (len > 4) tam = 26;
        else if (len > 2) tam = 30;
        int largura = (int)(len * tam * 0.56f);
        desenharTexto(p, t->rotulo, tam, t->x + (t->w - largura) / 2, t->y + (t->h - tam) / 2, escolhido ? 0xFF001018 : FT_COR_BRANCO);
    }
    ftRodape(p, "Setas escolhem   X aperta   DEL apaga   Quadrado cientifica   R1/L1 recursos   Bolinha volta");
}

static void ftCalcDesenharLista(uint32_t* p) {
    int cat = ftCalcCategoria;
    int total = ftCalcUnidadeTotal(cat);
    if (!ftCalcListaAberta || total <= 0) return;
    const int x = 1010, y = 250, w = 690, h = 570;
    ftCaixa(p, x - 4, y - 4, w + 8, h + 8, FT_COR_AZUL);
    ftCaixa(p, x, y, w, h, 0xFF111A24);
    desenharTexto(p, "ESCOLHA A UNIDADE", 26, x + 24, y + 18, FT_COR_AZUL);
    for (int i = 0; i < 9; i++) {
        int idx = ftCalcListaOffset + i;
        if (idx >= total) break;
        int ly = y + 68 + i * 50;
        bool ativo = (idx == ftCalcListaSel);
        if (ativo) ftCaixa(p, x + 16, ly - 5, w - 32, 42, FT_COR_CARTAO_SEL);
        ftCalcDesenharLimitado(p, ftCalcUnidadeNome(cat, idx), 26, x + 34, ly, w - 70, ativo ? FT_COR_AZUL : FT_COR_BRANCO);
    }
    desenharTexto(p, "Cima/Baixo escolhe   X confirma   Bolinha fecha", 18, x + 24, y + h - 32, FT_COR_CINZA);
}

static void ftCalcDesenharRecurso(uint32_t* p) {
    ftCaixa(p, 60, 176, 380, 812, FT_COR_CARTAO);
    desenharTexto(p, ftCalcRecurso == 2 ? "FINANCAS" : "CALCULOS", 28, 84, 198, FT_COR_AZUL);
    int inicio = ftCalcCategoriaInicio();
    int total = ftCalcCategoriaTotal();
    for (int i = 0; i < total; i++) {
        int cat = inicio + i;
        int y = 246 + i * 55;
        bool ativo = (cat == ftCalcCategoria);
        if (ativo) ftCaixa(p, 80, y - 6, 340, 44, FT_COR_CARTAO_SEL);
        ftCalcDesenharLimitado(p, ftCalcCatNomes[cat], 22, 96, y, 310, ativo ? FT_COR_AZUL : FT_COR_CINZA);
    }

    int cat = ftCalcCategoria;
    ftCalcIniciarCampos(cat);
    ftCaixa(p, 460, 176, 1400, 812, FT_COR_CARTAO);
    desenharTexto(p, ftCalcCatNomes[cat], 40, 490, 196, FT_COR_BRANCO);
    desenharTexto(p, "L2/R2 categoria   Cima/Baixo campo   Esq/Dir muda   X lista/digitar", 20, 490, 242, FT_COR_CINZA);

    int campos = ftCalcCampoTotal(cat);
    for (int i = 0; i < campos; i++) {
        int y = 284 + i * 72;
        bool ativo = (i == ftCalcCampo);
        if (ativo) ftCaixa(p, 490, y - 8, 1340, 60, FT_COR_CARTAO_SEL);
        if (ativo) ftCaixa(p, 490, y - 8, 6, 60, FT_COR_AZUL);
        desenharTexto(p, ftCalcCampoRotulo(cat, i), 24, 514, y + 8, ativo ? FT_COR_BRANCO : FT_COR_CINZA);
        char valor[64];
        ftCalcCampoTexto(cat, i, valor, sizeof(valor));
        ftCalcDesenharLimitado(p, valor, 30, 1240, y, 560, ativo ? FT_COR_AZUL : FT_COR_BRANCO);
    }

    int resultadoY = 284 + campos * 72 + 18;
    if (resultadoY < 534) resultadoY = 534;
    if (resultadoY > 744) resultadoY = 744;
    ftCaixa(p, 490, resultadoY, 1340, 960 - resultadoY, 0xFF16212C);
    desenharTexto(p, "RESULTADO", 24, 514, resultadoY + 14, FT_COR_VERDE);
    char linhas[FT_CALC_LINHAS_MAX][128];
    for (int i = 0; i < FT_CALC_LINHAS_MAX; i++) linhas[i][0] = 0;
    int nl = ftCalcResultados(cat, linhas);
    for (int i = 0; i < nl && i < FT_CALC_LINHAS_MAX; i++) {
        ftCalcDesenharLimitado(p, linhas[i], 28, 514, resultadoY + 52 + i * 38, 1280, FT_COR_BRANCO);
    }
    if (nl == 0) desenharTexto(p, "Sem resultado.", 24, 514, resultadoY + 52, FT_COR_CINZA);

    ftCalcDesenharLista(p);
    ftRodape(p, "L2/R2 calculo   Cima/Baixo campo   Esq/Dir muda   X lista/digitar   Quadrado zera   R1/L1 aba");
}

static void ftQuoteLinha(uint32_t* p, int x0, int y0, int x1, int y1, uint32_t cor) {
    if (!p) return;
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        if (x0 >= 0 && x0 < FT_LARGURA && y0 >= 0 && y0 < FT_ALTURA) p[(size_t)y0 * FT_LARGURA + x0] = cor;
        if (x0 == x1 && y0 == y1) break;
        int e2 = err * 2;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void ftQuoteCalDesenharUm(uint32_t* p, const char* titulo, int ano, int mes, int selecionado, int x, int y, bool ativo) {
    static const char* meses[] = { "JANEIRO", "FEVEREIRO", "MARCO", "ABRIL", "MAIO", "JUNHO", "JULHO", "AGOSTO", "SETEMBRO", "OUTUBRO", "NOVEMBRO", "DEZEMBRO" };
    static const char* semana[] = { "D", "S", "T", "Q", "Q", "S", "S" };
    ftCaixa(p, x, y, 450, 430, ativo ? 0xFF102A3D : 0xFF0B1118);
    ftCaixa(p, x, y, 450, 4, ativo ? FT_COR_AZUL : 0xFF24303B);
    ftCalcDesenharLimitado(p, titulo, 24, x + 20, y + 18, 410, ativo ? FT_COR_AMARELO : FT_COR_CINZA);
    while (mes < 0) { mes += 12; ano--; }
    while (mes > 11) { mes -= 12; ano++; }
    char cabecalho[80];
    snprintf(cabecalho, sizeof(cabecalho), "%s %d", meses[mes], ano);
    ftCalcDesenharLimitado(p, cabecalho, 22, x + 20, y + 54, 410, FT_COR_BRANCO);
    for (int c = 0; c < 7; c++) desenharTexto(p, semana[c], 20, x + 22 + c * 60, y + 92, FT_COR_CINZA);
    long long primeiro = ftQuoteEpochData(ano, mes, 1);
    time_t bruto = (time_t)primeiro;
    struct tm* tmPrimeiro = localtime(&bruto);
    int inicio = tmPrimeiro ? tmPrimeiro->tm_wday : 0;
    int total = ftQuoteDiasNoMes(ano, mes);
    for (int d = 1; d <= total; d++) {
        int pos = inicio + d - 1;
        int cx = x + 16 + (pos % 7) * 60;
        int cy = y + 124 + (pos / 7) * 44;
        bool marcado = (d == selecionado);
        if (marcado) ftCaixa(p, cx, cy, 48, 34, ativo ? FT_COR_AZUL : 0xFF24303B);
        char num[8];
        snprintf(num, sizeof(num), "%d", d);
        desenharTexto(p, num, 22, cx + 12, cy + 5, marcado && ativo ? 0xFF001018 : FT_COR_BRANCO);
    }
    ftCalcDesenharLimitado(p, ativo ? "CALENDARIO ATIVO" : "", 18, x + 20, y + 396, 410, ativo ? FT_COR_VERDE : FT_COR_CINZA);
}

static void ftQuoteDesenharCalendario(uint32_t* p) {
    if (!ftQuoteCalAberto) return;
    ftCaixa(p, 330, 140, 1260, 540, FT_COR_FUNDO);
    ftCaixa(p, 330, 140, 1260, 4, FT_COR_AZUL);
    ftCalcDesenharLimitado(p, "PERSONALIZADO - DATA DE INICIO E DATA DE FIM", 28, 360, 162, 1200, FT_COR_BRANCO);

    long long agora = (long long)time(NULL);
    long long ini = ftQuoteInicioEpoch > 0 ? ftQuoteInicioEpoch : agora - (long long)ftQuoteDias * 86400LL;
    long long fim = ftQuoteFimEpoch > 0 ? ftQuoteFimEpoch : agora;
    int ai, mi, di, af, mf, df;
    ftQuoteEpochParaDatas(ini, &ai, &mi, &di);
    ftQuoteEpochParaDatas(fim, &af, &mf, &df);
    if (ftQuoteCalEtapa == 0) {
        ai = ftQuoteCalAno; mi = ftQuoteCalMes; di = ftQuoteCalDia;
    }
    else {
        af = ftQuoteCalAno; mf = ftQuoteCalMes; df = ftQuoteCalDia;
    }
    ftQuoteCalDesenharUm(p, "INICIO", ai, mi, di, 360, 210, ftQuoteCalEtapa == 0);
    ftQuoteCalDesenharUm(p, "FIM", af, mf, df, 1110, 210, ftQuoteCalEtapa == 1);
    ftCalcDesenharLimitado(p, "X confirma   Bolinha cancela   Esq/Dir mes   Cima/Baixo semana   L2/R2 ano", 20, 360, 650, 1200, FT_COR_CINZA);
}

static void ftQuoteDesenharMenu(uint32_t* p) {
    if (ftQuoteMenu == FT_QMENU_NENHUM) return;
    char rotulos[FT_QUOTE_MAX][96];
    int total = 0;
    const char* titulo = "MENU";
    const char* dica = "Cima/Baixo escolhe   X confirma   Bolinha volta";

    if (ftQuoteMenu == FT_QMENU_COPIAR) {
        titulo = "COPIAR / PRINT";
        snprintf(rotulos[total++], 96, "COPIAR TITULO E VALOR");
        snprintf(rotulos[total++], 96, "PRINT DA TELA");
        snprintf(rotulos[total++], 96, "ABRIR TECLADO COM O TEXTO");
        snprintf(rotulos[total++], 96, "VOLTAR");
    }
    else if (ftQuoteMenu == FT_QMENU_OPCOES) {
        titulo = "ATUALIZAR / BUSCA / LISTA";
        snprintf(rotulos[total++], 96, "ATUALIZAR");
        snprintf(rotulos[total++], 96, "BUSCAR E ADICIONAR");
        snprintf(rotulos[total++], 96, "REMOVER ATUAL");
        snprintf(rotulos[total++], 96, "SUBIR NA LISTA");
        snprintf(rotulos[total++], 96, "DESCER NA LISTA");
        snprintf(rotulos[total++], 96, "VOLTAR");
    }
    else if (ftQuoteMenu == FT_QMENU_BUSCA) {
        titulo = ftQuoteBuscaTexto;
        dica = "Cima/Baixo escolhe   X adiciona   Bolinha volta";
        for (int i = 0; i < ftQuoteBuscaTotal && total < FT_QUOTE_MAX; i++) {
            const FtQuoteDef* d = &ftQuoteDefs[ftQuoteBuscaRes[i]];
            snprintf(rotulos[total++], 96, "%s - %s", d->simbolo, d->nome);
        }
    }
    if (total == 0) return;

    const int x = 350, y = 150, w = 1220, h = 730;
    ftCaixa(p, x, y, w, h, FT_COR_FUNDO);
    ftCaixa(p, x, y, w, 4, FT_COR_AZUL);
    ftCaixa(p, x, y + 4, w, 66, FT_COR_TOPO);
    ftCalcDesenharLimitado(p, titulo, 30, x + 30, y + 26, w - 60, FT_COR_BRANCO);

    int sel = ftQuoteMenuSel;
    if (sel < 0) sel = 0;
    if (sel >= total) sel = total - 1;
    const int visiveis = 8;
    int off = 0;
    if (sel >= visiveis) off = sel - visiveis + 1;
    for (int i = 0; i < visiveis && off + i < total; i++) {
        int idx = off + i;
        int ly = y + 92 + i * 70;
        uint32_t cor = idx == sel ? FT_COR_AZUL : FT_COR_TOPO;
        ftCaixa(p, x + 24, ly, w - 48, 58, cor);
        ftCalcDesenharLimitado(p, rotulos[idx], 24, x + 44, ly + 17, w - 88, FT_COR_BRANCO);
    }
    ftCalcDesenharLimitado(p, dica, 20, x + 30, y + h - 50, w - 60, FT_COR_CINZA);
}

static void ftQuoteDesenhar(uint32_t* p) {
    int grupo = ftCalcRecurso == 4 ? 1 : 0;
    if (ftQuoteGrupo != grupo || ftQuoteTotal <= 0) ftQuoteAbrir(grupo);
    if (ftQuoteTotal <= 0) return;
    if (ftQuoteSel < 0 || ftQuoteSel >= ftQuoteTotal) ftQuoteSel = 0;
    FtQuote* q = &ftQuotes[ftQuoteSel];

    ftCaixa(p, 60, 176, 520, 812, FT_COR_CARTAO);
    desenharTexto(p, grupo == 0 ? "COTACOES" : "ACOES", 28, 84, 198, FT_COR_AZUL);
    desenharTexto(p, grupo == 0 ? "Dolar, euro e cripto" : "Bolsa e tecnologia", 18, 84, 226, FT_COR_CINZA);
    for (int i = 0; i < ftQuoteTotal; i++) {
        FtQuote* a = &ftQuotes[i];
        int y = 258 + i * 58;
        bool ativo = (i == ftQuoteSel);
        if (ativo) ftCaixa(p, 80, y - 8, 480, 50, FT_COR_CARTAO_SEL);
        if (ativo) ftCaixa(p, 80, y - 8, 5, 50, FT_COR_AZUL);
        desenharTexto(p, a->simbolo, 22, 96, y - 2, ativo ? FT_COR_AZUL : FT_COR_BRANCO);
        desenharTexto(p, a->nome, 16, 96, y + 22, FT_COR_CINZA);
        if (a->baixando) desenharTexto(p, "baixando", 17, 360, y + 8, FT_COR_AMARELO);
        else if (a->ok) {
            char valor[64];
            snprintf(valor, sizeof(valor), "R$ %s", a->preco);
            desenharTexto(p, valor, 20, 330, y - 2, FT_COR_BRANCO);
            uint32_t cor = a->variacao[0] == '-' ? FT_COR_VERMELHO : FT_COR_VERDE;
            desenharTexto(p, a->variacao, 17, 430, y + 20, cor);
        }
        else desenharTexto(p, "sem dados", 17, 360, y + 8, FT_COR_VERMELHO);
    }

    ftCaixa(p, 600, 176, 1260, 812, FT_COR_CARTAO);
    desenharTexto(p, q->simbolo, 46, 630, 196, FT_COR_BRANCO);
    desenharTexto(p, q->nome, 22, 630, 246, FT_COR_CINZA);
    if (q->ok) {
        char valor[96];
        snprintf(valor, sizeof(valor), "R$ %s", q->preco);
        desenharTexto(p, valor, 38, 630, 280, FT_COR_BRANCO);
        uint32_t cor = q->variacao[0] == '-' ? FT_COR_VERMELHO : FT_COR_VERDE;
        desenharTexto(p, q->variacao, 28, 1240, 288, cor);
    }
    else {
        desenharTexto(p, q->baixando ? "Baixando cotacao..." : "Sem cotacao. Veja a internet.", 24, 630, 284, FT_COR_AMARELO);
        if (q->erro) {
            char erro[80];
            snprintf(erro, sizeof(erro), "HTTP %d", q->erro);
            desenharTexto(p, erro, 20, 630, 316, FT_COR_VERMELHO);
        }
    }

    const char* periodos[4] = { "DIA", "MES", "ANO", "PERSONALIZADO" };
    for (int i = 0; i < 4; i++) {
        int x = 630 + i * 296;
        bool ativo = (i == ftQuotePeriodo);
        ftCaixa(p, x, 330, 280, 38, ativo ? FT_COR_AZUL : 0xFF23384D);
        char rotulo[48];
        if (i == 3) snprintf(rotulo, sizeof(rotulo), "PERSONALIZADO %dd", ftQuoteDias);
        else snprintf(rotulo, sizeof(rotulo), "%s", periodos[i]);
        desenharTexto(p, rotulo, 17, x + 16, 340, ativo ? 0xFF001018 : FT_COR_CINZA);
    }
    if (ftQuotePeriodo == 3) {
        char de[32], ate[32], intervalo[80];
        if (ftQuoteInicioEpoch > 0) ftQuoteFormatarData(ftQuoteInicioEpoch, de, sizeof(de));
        else snprintf(de, sizeof(de), "--/--/----");
        if (ftQuoteFimEpoch > 0) ftQuoteFormatarData(ftQuoteFimEpoch, ate, sizeof(ate));
        else snprintf(ate, sizeof(ate), "--/--/----");
        snprintf(intervalo, sizeof(intervalo), "DE %s ATE %s   (X escolhe no calendario)", de, ate);
        desenharTexto(p, intervalo, 17, 630, 370, FT_COR_AMARELO);
    }

    const int gx = 630, gy = 392, gw = 1190, gh = 500;
    ftCaixa(p, gx, gy, gw, gh, 0xFF0B1118);
    for (int i = 0; i <= 4; i++) {
        int ly = gy + (gh * i) / 4;
        ftCaixa(p, gx, ly, gw, 1, 0xFF24303B);
    }
    if (q->total >= 2) {
        double minimo = q->minimo, maximo = q->maximo;
        if (maximo - minimo < 0.0000001) { maximo = minimo + 1.0; }
        int n = q->total;
        int px = 0, py = 0;
        for (int i = 0; i < n; i++) {
            int x = gx + 12 + (int)((long long)(gw - 24) * i / (n > 1 ? n - 1 : 1));
            int y = gy + gh - 16 - (int)((q->pontos[i] - minimo) * (gh - 40) / (maximo - minimo));
            if (y < gy + 8) y = gy + 8;
            if (y > gy + gh - 8) y = gy + gh - 8;
            if (i > 0) ftQuoteLinha(p, px, py, x, y, q->pontos[n - 1] >= q->pontos[0] ? FT_COR_VERDE : FT_COR_VERMELHO);
            px = x; py = y;
        }
        char txt[40];
        ftQuotePrecoTexto(maximo, txt, sizeof(txt));
        desenharTexto(p, txt, 17, gx + 8, gy + 6, FT_COR_CINZA);
        ftQuotePrecoTexto(minimo, txt, sizeof(txt));
        desenharTexto(p, txt, 17, gx + 8, gy + gh - 26, FT_COR_CINZA);
    }
    else {
        desenharTexto(p, q->baixando ? "Baixando grafico..." : "Sem grafico para este ativo.", 24, gx + 40, gy + 220, q->baixando ? FT_COR_AMARELO : FT_COR_CINZA);
    }

    ftRodape(p, "X atualiza   Quadrado copiar/print   Triangulo busca/lista   Esq/Dir periodo   R1/L1 aba   Bolinha volta");
    if (ftQuotePrintPendente) {
        ftQuotePrintPendente = false;
        ftQuotePrintTela();
    }
    else ftQuoteDesenharMenu(p);
    ftQuoteDesenharCalendario(p);
    if (ftQuoteAviso[0]) ftCalcDesenharLimitado(p, ftQuoteAviso, 18, 630, 910, 1180, FT_COR_AMARELO);
}

static void ftDesenharCalc(uint32_t* p) {
    ftFundo(p);
    const char* titulo = ftCalcRecurso == 3 ? "COTACOES" : (ftCalcRecurso == 4 ? "ACOES" : "CALCULADORA");
    ftTopo(p, titulo, "R1/L1 troca a aba   Bolinha volta");
    ftCalcDesenharAbas(p);
    if (ftCalcRecurso == 0) ftCalcDesenharPadrao(p);
    else if (ftCalcRecurso <= 2) ftCalcDesenharRecurso(p);
    else ftQuoteDesenhar(p);
}

static void ftCalcAbrir(void) {
    ftCalcRecurso = 0;
    ftCalcCientifica = false;
    ftCalc2nd = false;
    ftCalcGraus = true;
    ftCalcExpr[0] = 0;
    snprintf(ftCalcResultado, sizeof(ftCalcResultado), "0");
    ftCalcTemResultado = false;
    ftCalcBotao = 0;
    ftCalcCategoria = FT_CAT_IDADE;
    ftCalcCampo = 0;
    ftCalcListaAberta = false;
    ftQuoteGrupo = -1;
    ftQuoteTotal = 0;
    for (int i = 0; i < FT_CAT_TOTAL; i++) ftCalcCamposInit[i] = false;
    ftCalcIniciarCampos(FT_CAT_IDADE);
}

// ---------------------------------------------------------------- relogio
static int ftRelogioAba = 0;
static double ftCronoAcumulado = 0.0;
static double ftCronoInicio = 0.0;
static bool ftCronoRodando = false;
static double ftCronoVoltas[5];
static int ftCronoTotalVoltas = 0;
static int ftTimerCampo = 0;
static int ftTimerH = 0, ftTimerM = 5, ftTimerS = 0;
static bool ftTimerRodando = false;
static double ftTimerFim = 0.0;
static double ftTimerRestante = 0.0;
static bool ftTimerConcluido = false;

struct FtAlarme { int hora, minuto; bool ligado; };
#define FT_MAX_ALARMES 20
static FtAlarme ftAlarmes[FT_MAX_ALARMES];
static int ftAlarmeTotal = 0;
static int ftAlarmeSel = 0;
static float ftAlarmeFlash = 0.0f;
static int ftAlarmeUltimoMinuto = -1;

static void ftAlarmesSalvar(void) {
    ftMkdirs(FT_CONF);
    FILE* f = fopen(FT_CONF "/alarmes_hn.txt", "w");
    if (!f) return;
    for (int i = 0; i < ftAlarmeTotal; i++) fprintf(f, "%d %d %d\n", ftAlarmes[i].hora, ftAlarmes[i].minuto, ftAlarmes[i].ligado ? 1 : 0);
    fclose(f);
}

static void ftAlarmesCarregar(void) {
    ftAlarmeTotal = 0;
    FILE* f = fopen(FT_CONF "/alarmes_hn.txt", "r");
    if (f) {
        while (ftAlarmeTotal < FT_MAX_ALARMES) {
            int h, m, on;
            if (fscanf(f, "%d %d %d", &h, &m, &on) != 3) break;
            if (h < 0 || h > 23 || m < 0 || m > 59) continue;
            ftAlarmes[ftAlarmeTotal].hora = h;
            ftAlarmes[ftAlarmeTotal].minuto = m;
            ftAlarmes[ftAlarmeTotal].ligado = on != 0;
            ftAlarmeTotal++;
        }
        fclose(f);
    }
    if (ftAlarmeTotal == 0) {
        ftAlarmes[0].hora = 7; ftAlarmes[0].minuto = 0; ftAlarmes[0].ligado = true;
        ftAlarmeTotal = 1;
        ftAlarmesSalvar();
    }
    if (ftAlarmeSel >= ftAlarmeTotal) ftAlarmeSel = ftAlarmeTotal - 1;
    if (ftAlarmeSel < 0) ftAlarmeSel = 0;
}

static double ftCronoTempo(void) {
    return ftCronoAcumulado + (ftCronoRodando ? (ftSegundos() - ftCronoInicio) : 0.0);
}

static void ftRelogioAtualizar(void) {
    if (ftTimerRodando) {
        double falta = ftTimerFim - ftSegundos();
        if (falta <= 0.0) {
            ftTimerRodando = false;
            ftTimerRestante = 0.0;
            ftTimerConcluido = true;
            ftAviso("TIMER CONCLUIDO!");
        }
        else ftTimerRestante = falta;
    }
    if (ftAlarmeFlash > 0.0f) ftAlarmeFlash -= 1.0f / 60.0f;

    struct tm t;
    ftDataHora(&t);
    int minutoAtual = t.tm_hour * 60 + t.tm_min;
    if (minutoAtual != ftAlarmeUltimoMinuto) {
        for (int i = 0; i < ftAlarmeTotal; i++) {
            if (ftAlarmes[i].ligado && ftAlarmes[i].hora == t.tm_hour && ftAlarmes[i].minuto == t.tm_min) {
                ftAlarmeFlash = 6.0f;
                snprintf(msgStatus, sizeof(msgStatus), "ALARME %02d:%02d", ftAlarmes[i].hora, ftAlarmes[i].minuto);
                msgTimer = 600;
                break;
            }
        }
        ftAlarmeUltimoMinuto = minutoAtual;
    }
}

static void ftDesenharCalendario(uint32_t* p, const struct tm* hoje, int x, int y) {
    agGarantir();
    int mes = hoje->tm_mon, ano = hoje->tm_year + 1900;
    static const char* meses[] = { "JANEIRO", "FEVEREIRO", "MARCO", "ABRIL", "MAIO", "JUNHO", "JULHO", "AGOSTO", "SETEMBRO", "OUTUBRO", "NOVEMBRO", "DEZEMBRO" };
    char titulo[64];
    snprintf(titulo, sizeof(titulo), "%s %d", meses[mes], ano);
    desenharTexto(p, titulo, 28, x, y, FT_COR_AZUL);

    struct tm primeiro;
    memset(&primeiro, 0, sizeof(primeiro));
    primeiro.tm_year = ano - 1900;
    primeiro.tm_mon = mes;
    primeiro.tm_mday = 1;
    primeiro.tm_hour = 12;
    mktime(&primeiro);
    int inicio = primeiro.tm_wday;
    int dias = 31;
    if (mes == 3 || mes == 5 || mes == 8 || mes == 10) dias = 30;
    if (mes == 1) dias = ((ano % 4 == 0 && ano % 100 != 0) || ano % 400 == 0) ? 29 : 28;

    static const char* semana[] = { "D", "S", "T", "Q", "Q", "S", "S" };
    for (int c = 0; c < 7; c++) desenharTexto(p, semana[c], 22, x + c * 52 + 18, y + 52, FT_COR_CINZA);
    for (int d = 0; d < dias; d++) {
        int pos = inicio + d;
        int cx = x + (pos % 7) * 52;
        int cy = y + 92 + (pos / 7) * 46;
        bool ehHoje = (d + 1 == hoje->tm_mday);
        if (ehHoje) ftCaixa(p, cx - 4, cy - 4, 46, 38, FT_COR_AZUL);
        char num[8];
        snprintf(num, sizeof(num), "%d", d + 1);
        desenharTexto(p, num, 24, cx + 10, cy, ehHoje ? 0xFF001018 : FT_COR_BRANCO);
        int evs[3]; int nEv = agEventosDoDia(d + 1, mes + 1, ano, evs, 3);
        for (int k = 0; k < nEv; k++) ftCaixa(p, cx + 8 + k * 10, cy + 30, 7, 7, agCores[agEv[evs[k]].cor % AG_CORES]);
    }
}

static void ftDesenharRelogio(uint32_t* p) {
    ftFundo(p);
    ftTopo(p, "RELOGIO & TEMPO", "Cima: abas   L1/R1 aba   X acao   Quadrado zera   O volta");
    static const char* abas[] = { "RELOGIO", "CRONOMETRO", "TIMER", "ALARME" };
    for (int i = 0; i < 4; i++) ftAbaDesenhar(p, 300 + i * 300, 120, 270, 56, abas[i], 24, i == ftRelogioAba);

    struct tm t;
    ftDataHora(&t);
    if (ftRelogioAba == 0) {
        char hora[32], data[64];
        snprintf(hora, sizeof(hora), "%02d:%02d:%02d", t.tm_hour, t.tm_min, t.tm_sec);
        static const char* dias[] = { "DOMINGO", "SEGUNDA", "TERCA", "QUARTA", "QUINTA", "SEXTA", "SABADO" };
        snprintf(data, sizeof(data), "%s, %02d/%02d/%04d", dias[t.tm_wday], t.tm_mday, t.tm_mon + 1, t.tm_year + 1900);
        desenharTexto(p, hora, 120, 280, 250, FT_COR_BRANCO);
        desenharTexto(p, data, 34, 300, 400, FT_COR_CINZA);
        ftDesenharCalendario(p, &t, 1180, 210);
    }
    else if (ftRelogioAba == 1) {
        char tempo[48];
        ftHorario(ftCronoTempo(), tempo, sizeof(tempo), true);
        desenharTexto(p, tempo, 110, 430, 250, ftCronoRodando ? FT_COR_VERDE : FT_COR_BRANCO);
        desenharTexto(p, ftCronoRodando ? "CONTANDO" : "PARADO", 30, 840, 300, FT_COR_CINZA);
        desenharTexto(p, "X iniciar/parar   Quadrado zerar   Triangulo volta", 24, 300, 440, FT_COR_CINZA);
        for (int i = 0; i < ftCronoTotalVoltas; i++) {
            char linha[64];
            ftHorario(ftCronoVoltas[i], linha, sizeof(linha), true);
            char texto[96];
            snprintf(texto, sizeof(texto), "VOLTA %d   %s", i + 1, linha);
            desenharTexto(p, texto, 26, 430, 520 + i * 44, FT_COR_BRANCO);
        }
    }
    else if (ftRelogioAba == 2) {
        char tempo[48];
        if (ftTimerRodando) ftHorario(ftTimerRestante, tempo, sizeof(tempo), true);
        else {
            double total = ftTimerH * 3600.0 + ftTimerM * 60.0 + ftTimerS;
            if (ftTimerRestante > 0.0) ftHorario(ftTimerRestante, tempo, sizeof(tempo), true);
            else ftHorario(total, tempo, sizeof(tempo), true);
        }
        desenharTexto(p, tempo, 110, 430, 240, ftTimerRodando ? FT_COR_AMARELO : FT_COR_BRANCO);
        desenharTexto(p, ftTimerConcluido ? "TEMPO ESGOTADO!" : (ftTimerRodando ? "CONTANDO" : "PRONTO"), 32, 760, 290, ftTimerConcluido ? FT_COR_VERMELHO : FT_COR_CINZA);

        char campos[64];
        snprintf(campos, sizeof(campos), "%02d : %02d : %02d", ftTimerH, ftTimerM, ftTimerS);
        desenharTexto(p, campos, 46, 760, 400, FT_COR_AZUL);
        desenharTexto(p, "Esquerda/direita escolhe   Cima/baixo ajusta", 24, 700, 480, FT_COR_CINZA);
        desenharTexto(p, "X iniciar/pausar   Quadrado zerar", 24, 700, 520, FT_COR_CINZA);
        const char* marcador = ftTimerCampo == 0 ? "   ^^^        " : ftTimerCampo == 1 ? "        ^^^   " : "              ^^^";
        desenharTexto(p, marcador, 24, 760, 450, FT_COR_AMARELO);
    }
    else {
        desenharTexto(p, "ALARMES", 34, 300, 210, FT_COR_AZUL);
        int inicio = ftAlarmeSel - 5;
        if (inicio < 0) inicio = 0;
        if (inicio > ftAlarmeTotal - 12) inicio = ftAlarmeTotal - 12;
        if (inicio < 0) inicio = 0;
        int fim = inicio + 12;
        if (fim > ftAlarmeTotal) fim = ftAlarmeTotal;
        for (int i = inicio; i < fim; i++) {
            char linha[96];
            snprintf(linha, sizeof(linha), "%02d:%02d   %s", ftAlarmes[i].hora, ftAlarmes[i].minuto, ftAlarmes[i].ligado ? "LIGADO" : "desligado");
            uint32_t cor = (i == ftAlarmeSel) ? FT_COR_AMARELO : (ftAlarmes[i].ligado ? FT_COR_BRANCO : FT_COR_CINZA);
            if (i == ftAlarmeSel) ftCaixa(p, 280, 250 + (i - inicio) * 58, 760, 48, FT_COR_CARTAO_SEL);
            desenharTexto(p, linha, 30, 310, 258 + (i - inicio) * 58, cor);
        }
        desenharTexto(p, "Cima/baixo escolhe   X liga/desliga", 24, 300, 760, FT_COR_CINZA);
        desenharTexto(p, "Quadrado novo (hora do timer)   Triangulo apaga", 24, 300, 800, FT_COR_CINZA);
    }

    if (ftAlarmeFlash > 0.0f) {
        int a = (int)(ftAlarmeFlash * 40.0f);
        if (a > 90) a = 90;
        ftCaixa(p, 0, 86, FT_LARGURA, 60, (uint32_t)(a << 24) | 0x00FF3333u);
        ftTextoCentral(p, "ALARME TOCANDO", 34, 96, FT_COR_BRANCO);
    }
    ftRodape(p, "Relogio com calendario, cronometro com voltas, timer e alarmes salvos no PS4.");
}

// ---------------------------------------------------------------- gravador
static volatile bool ftGravRodando = false;
static volatile bool ftGravParar = false;
static volatile bool ftGravPausado = false;
static volatile int ftGravSegundos = 0;
static volatile int ftGravErro = 0;
static char ftGravArquivo[256] = "";
static int ftGravTotal = 0;

static void ftWavCabecalho(unsigned char* h, uint32_t dados, uint32_t taxa) {
    memset(h, 0, 44);
    memcpy(h, "RIFF", 4);
    uint32_t riff = 36 + dados;
    h[4] = (unsigned char)riff; h[5] = (unsigned char)(riff >> 8); h[6] = (unsigned char)(riff >> 16); h[7] = (unsigned char)(riff >> 24);
    memcpy(h + 8, "WAVEfmt ", 8);
    h[16] = 16; h[20] = 1; h[22] = 1;
    h[24] = (unsigned char)taxa; h[25] = (unsigned char)(taxa >> 8); h[26] = (unsigned char)(taxa >> 16); h[27] = (unsigned char)(taxa >> 24);
    uint32_t bytes = taxa * 2;
    h[28] = (unsigned char)bytes; h[29] = (unsigned char)(bytes >> 8); h[30] = (unsigned char)(bytes >> 16); h[31] = (unsigned char)(bytes >> 24);
    h[32] = 2; h[34] = 16;
    memcpy(h + 36, "data", 4);
    h[40] = (unsigned char)dados; h[41] = (unsigned char)(dados >> 8); h[42] = (unsigned char)(dados >> 16); h[43] = (unsigned char)(dados >> 24);
}

static void* ftGravThread(void*) {
    typedef int (*AbrirMic)(int32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
    typedef int (*LerMic)(int32_t, void*);
    typedef int (*FecharMic)(int32_t);

    int mic = ((AbrirMic)sceAudioInOpen)(global_uId, 0, 0, 256, 16000, 0);
    if (mic < 0) mic = ((AbrirMic)sceAudioInOpen)(255, 0, 0, 256, 16000, 0);
    if (mic < 0) {
        ftGravErro = (int)(unsigned)mic;
        ftGravRodando = false;
        return NULL;
    }

    ftMkdirs(FT_GRAVACOES);
    time_t agora = time(NULL);
    struct tm* t = localtime(&agora);
    snprintf(ftGravArquivo, sizeof(ftGravArquivo), FT_GRAVACOES "/gravacao_%04d%02d%02d_%02d%02d%02d.wav",
             t ? t->tm_year + 1900 : 0, t ? t->tm_mon + 1 : 0, t ? t->tm_mday : 0,
             t ? t->tm_hour : 0, t ? t->tm_min : 0, t ? t->tm_sec : 0);
    FILE* f = fopen(ftGravArquivo, "wb");
    if (!f) {
        ((FecharMic)sceAudioInClose)(mic);
        ftGravErro = -2;
        ftGravRodando = false;
        return NULL;
    }
    unsigned char cab[44];
    ftWavCabecalho(cab, 0, 16000);
    fwrite(cab, 1, sizeof(cab), f);

    static int16_t lido[256];
    uint32_t escritos = 0;
    int erros = 0;
    ftGravSegundos = 0;
    while (!ftGravParar && escritos < 16000u * 600u * 2u) {
        int r = ((LerMic)sceAudioInInput)(mic, lido);
        if (r < 0) {
            if (++erros > 300) break;
            sceKernelUsleep(5000);
            continue;
        }
        erros = 0;
        if (ftGravPausado) continue;   // pausa: lê o microfone e descarta, para não acumular atraso
        int k = (r == 0 || r > 256) ? 256 : r;
        if (escritos + (uint32_t)k * 2u > 16000u * 600u * 2u) k = (int)((16000u * 600u * 2u - escritos) / 2u);
        size_t gravados = fwrite(lido, 2, (size_t)k, f);
        escritos += (uint32_t)gravados * 2u;
        ftGravSegundos = (int)(escritos / 2u / 16000u);
    }
    ((FecharMic)sceAudioInClose)(mic);
    fseek(f, 0, SEEK_SET);
    ftWavCabecalho(cab, escritos, 16000);
    fwrite(cab, 1, sizeof(cab), f);
    fclose(f);
    ftGravRodando = false;
    return NULL;
}

static void ftGravIniciar(void) {
    if (ftGravRodando) return;
    ftGravErro = 0;
    ftGravSegundos = 0;
    ftGravParar = false;
    ftGravPausado = false;
    ftGravArquivo[0] = 0;
    ftGravRodando = true;
    pthread_t th;
    if (pthread_create(&th, NULL, ftGravThread, NULL) != 0) {
        ftGravRodando = false;
        ftGravErro = -3;
    }
    else pthread_detach(th);
}

// Gravações já feitas (lista à direita): tocar, apagar e enviar para Telegram, Dropbox ou Google Drive.
#define FT_GRAV_MAX 200
static char ftGravNomes[FT_GRAV_MAX][64];
static long ftGravTam[FT_GRAV_MAX];
static int ftGravN = 0, ftGravSel = 0, ftGravOffLista = 0, ftGravFoco = 0;   // foco 0 gravar, 1 lista
static double ftGravListadoEm = -10.0, ftGravApagarEm = -10.0;
static bool ftGravEnviarAberto = false;   // menu de opções da gravação
static int ftGravEnviarSel = 0;
static bool ftGravIcone = false;          // foco no ícone de opções do item (Direita na lista)
#define FT_GRAV_OPCOES 6
static char ftGravTocando[300] = "", ftGravMusicaAntes[256] = "";
char hnEnvioAviso[220] = "";   // escrito pelas threads de envio (Telegram, Drive) e pelo gravador
extern char musicaAtual[256];
extern void tocarMusicaNova(const char* path);
extern void fazerUploadDropbox(const char* localPath);
extern bool chavesServicoConfigurado(const char* id);
extern void gdriveEnviarArquivo(const char* caminho);
bool tgEnviarParaSalvas(const char* caminho);

// Mais nova primeiro, pela data no nome (tipo_AAAAMMDD_HHMMSS.ext), qualquer que seja o tipo.
static const char* ftGravData(const char* n) { const char* u = strchr(n, '_'); return u ? u + 1 : n; }
static int ftGravComparar(const void* a, const void* b) { return strcmp(ftGravData((const char*)b), ftGravData((const char*)a)); }
static void ftGravListar(void) {
    ftGravN = 0;
    DIR* d = opendir(FT_GRAVACOES);
    if (d) {
        struct dirent* e;
        while ((e = readdir(d)) && ftGravN < FT_GRAV_MAX) {
            size_t n = strlen(e->d_name);
            if (n < 5 || n >= 64) continue;
            const char* ext = e->d_name + n - 4;
            if (strcasecmp(ext, ".wav") && strcasecmp(ext, ".mp4") && strcasecmp(ext, ".jpg") && strcasecmp(ext, ".png")) continue;
            snprintf(ftGravNomes[ftGravN++], 64, "%s", e->d_name);
        }
        closedir(d);
    }
    qsort(ftGravNomes, ftGravN, 64, ftGravComparar);
    for (int i = 0; i < ftGravN; i++) {
        char c[320]; snprintf(c, sizeof(c), FT_GRAVACOES "/%s", ftGravNomes[i]);
        struct stat st; ftGravTam[i] = stat(c, &st) == 0 ? (long)st.st_size : 0;
    }
    if (ftGravSel >= ftGravN) ftGravSel = ftGravN > 0 ? ftGravN - 1 : 0;
    ftGravTotal = ftGravN;
    ftGravListadoEm = ftSegundos();
}
static void ftGravCaminho(int i, char* saida, int tam) { snprintf(saida, tam, FT_GRAVACOES "/%s", ftGravNomes[i]); }
static bool ftGravEstaTocando(const char* caminho) { return ftGravTocando[0] && !strcmp(ftGravTocando, caminho) && !strcmp(musicaAtual, caminho); }
static void ftGravPararPlay(void) {
    if (!ftGravTocando[0]) return;
    if (!strcmp(musicaAtual, ftGravTocando)) tocarMusicaNova(ftGravMusicaAntes[0] ? ftGravMusicaAntes : "PARADO");
    ftGravTocando[0] = 0;
}
static bool ftGravExt(const char* nome, const char* ext) { size_t n = strlen(nome); return n > 4 && !strcasecmp(nome + n - 4, ext); }
static void ftGravTocar(int i) {
    char c[300]; ftGravCaminho(i, c, sizeof(c));
    // Vídeo (câmera ou tela) no player do app; foto e print no editor de imagem.
    if (ftGravExt(c, ".mp4")) { ftGravPararPlay(); extern void iniciarVideoMP4(const char* caminho); iniciarVideoMP4(c); return; }
    if (ftGravExt(c, ".jpg") || ftGravExt(c, ".png")) {
        extern bool editorImagemAbrir(const char* caminho);
        if (!editorImagemAbrir(c)) snprintf(hnEnvioAviso, sizeof(hnEnvioAviso), "Nao consegui abrir %.60s", ftGravNomes[i]);
        return;
    }
    if (ftGravEstaTocando(c)) { ftGravPararPlay(); return; }
    if (!ftGravTocando[0] || strcmp(musicaAtual, ftGravTocando)) snprintf(ftGravMusicaAntes, sizeof(ftGravMusicaAntes), "%s", musicaAtual);
    snprintf(ftGravTocando, sizeof(ftGravTocando), "%s", c);
    tocarMusicaNova(c);
}
// Nome tipo_AAAAMMDD_HHMMSS.ext vira "Camera  26/11/2026 10:53:12" (gravacao = audio).
static void ftGravRotulo(const char* nome, char* saida, int tam) {
    int a, m, d, hh, mi, ss;
    static const char* tipos[][2] = { { "gravacao_", "Audio" }, { "video_", "Camera" }, { "foto_", "Foto" }, { "tela_", "Tela" },
                                      { "print_", "Print" }, { "tudo_", "Tela+camera" } };
    const char* tipo = "";
    for (unsigned k = 0; k < sizeof(tipos) / sizeof(tipos[0]); k++) if (!strncmp(nome, tipos[k][0], strlen(tipos[k][0]))) tipo = tipos[k][1];
    if (sscanf(ftGravData(nome), "%4d%2d%2d_%2d%2d%2d", &a, &m, &d, &hh, &mi, &ss) == 6) snprintf(saida, tam, "%s%s%02d/%02d/%04d %02d:%02d:%02d", tipo, tipo[0] ? "  " : "", d, m, a, hh, mi, ss);
    else snprintf(saida, tam, "%.40s", nome);
}
static void ftGravEnviar(int destino) {
    if (ftGravSel < 0 || ftGravSel >= ftGravN) return;
    char c[300]; ftGravCaminho(ftGravSel, c, sizeof(c));
    if (destino == 0) tgEnviarParaSalvas(c);
    else if (destino == 1) {
        if (!chavesServicoConfigurado("dropbox")) snprintf(hnEnvioAviso, sizeof(hnEnvioAviso), "Dropbox sem token: preencha em Extra > Chaves de API > Serviços > Dropbox.");
        else { fazerUploadDropbox(c); snprintf(hnEnvioAviso, sizeof(hnEnvioAviso), "Enviando %.60s para o Dropbox (pasta HyperNeiva_Uploads)...", ftGravNomes[ftGravSel]); }
    }
    else gdriveEnviarArquivo(c);
}
#ifdef HN_ANDROID
extern "C" { bool hnPlatTemCamera(void); void hnPlatCapturaPrevia(int x, int y, int w, int h, bool frente);
             bool hnPlatCaptura(const char* acao, const char* caminho, int extra); int hnPlatCapturaEstado(char* msg, int tam); }
#endif
// ---- Modos do gravador: além do áudio, câmera, foto, tela, print e tela+câmera (Android, classe Captura).
#define FT_GRAV_MODOS 6
static const char* FT_GRAV_MODO_NOME[FT_GRAV_MODOS] = { "Audio", "Camera (video)", "Foto", "Gravar a tela", "Print da tela", "Tela + camera + audio" };
static int ftGravModo = 0;
static int ftCapEstado = 0;            // 0 parado, 1 gravando, 2 pausado, 3 esperando a permissão do sistema
static char ftCapMsg[200] = "";
static double ftCapInicio = 0, ftCapPausaEm = 0, ftCapPausado = 0, ftCapLidoEm = -10;
static bool ftGravCapturando(void) { return ftCapEstado == 1 || ftCapEstado == 2 || ftCapEstado == 3; }
static int ftCapSegundos(void) {
    if (ftCapEstado != 1 && ftCapEstado != 2) return 0;
    double fim = ftCapEstado == 2 ? ftCapPausaEm : ftSegundos();
    return (int)(fim - ftCapInicio - ftCapPausado);
}
#ifdef HN_ANDROID
static int ftRtPrevia[4] = { 0, 0, 0, 0 };   // prévia no quadro em pé (desenhada por ferramentasRenderizarRetrato)
static int ftRtPreviaQuadro = -1000;          // último quadro em pé que mostrou a prévia
#endif
#define FT_PREVIA_X 430
#define FT_PREVIA_Y 300
#define FT_PREVIA_W 500
#define FT_PREVIA_H 281
// Chamada a cada quadro (hnCamadaControles): abre ou fecha a prévia da câmera e lê o estado da captura.
void ftCapturaTick(void) {
#ifdef HN_ANDROID
    static bool previaAberta = false, previaFrente = false;
    extern bool videoRodando;
    bool quer = menuAtual == MENU_FERRAMENTAS && ftTela == FT_TELA_GRAVADOR && !videoRodando
                && (ftGravModo == 1 || ftGravModo == 2 || ftGravModo == 5);
    bool frente = ftGravModo == 5;
    // Em pé, o Gravador desenha a prévia noutro lugar (ftRtPrevia); a posição é reenviada a cada 0,5 s, o que
    // também corrige a conta quando a tela troca entre deitada e em pé.
    extern int frameContadorGlobal;
    bool emPe = frameContadorGlobal - ftRtPreviaQuadro <= 3;
    static double previaEnviadaEm = 0;
    if (quer && (!previaAberta || frente != previaFrente || ftSegundos() - previaEnviadaEm > 0.5)) {
        if (emPe) hnPlatCapturaPrevia(ftRtPrevia[0], ftRtPrevia[1], ftRtPrevia[2], ftRtPrevia[3], frente);
        else hnPlatCapturaPrevia(FT_PREVIA_X, FT_PREVIA_Y, FT_PREVIA_W, FT_PREVIA_H, frente);
        previaAberta = true; previaFrente = frente; previaEnviadaEm = ftSegundos();
    }
    // A tela+câmera grava a tela inteira: a prévia continua mesmo se o usuário sair do app.
    if (!quer && previaAberta && !(ftGravModo == 5 && ftCapEstado == 1)) { hnPlatCaptura("fechar_previa", NULL, 0); previaAberta = false; }
    if (ftSegundos() - ftCapLidoEm > 0.3) {
        ftCapLidoEm = ftSegundos();
        int antes = ftCapEstado;
        ftCapEstado = hnPlatCapturaEstado(ftCapMsg, sizeof(ftCapMsg));
        if (ftCapEstado == 1 && antes != 1 && antes != 2) { ftCapInicio = ftSegundos(); ftCapPausado = 0; }
        if (ftCapEstado == 2 && antes == 1) ftCapPausaEm = ftSegundos();
        if (ftCapEstado == 1 && antes == 2) ftCapPausado += ftSegundos() - ftCapPausaEm;
        if (ftCapEstado == 0 && antes != 0) ftGravListadoEm = -10.0;   // arquivo novo na lista
    }
#endif
}
static void ftCapNome(const char* tipo, const char* ext, char* saida, int tam) {
    time_t agora = time(NULL);
    struct tm* t = localtime(&agora);
    snprintf(saida, tam, FT_GRAVACOES "/%s_%04d%02d%02d_%02d%02d%02d.%s", tipo, t ? t->tm_year + 1900 : 0, t ? t->tm_mon + 1 : 0,
             t ? t->tm_mday : 0, t ? t->tm_hour : 0, t ? t->tm_min : 0, t ? t->tm_sec : 0, ext);
}
// X no painel da esquerda, nos modos de câmera e tela.
static void ftCapAcao(void) {
#ifdef HN_ANDROID
    ftMkdirs(FT_GRAVACOES);
    char c[300];
    if (ftCapEstado == 1 && ftGravModo != 2 && ftGravModo != 4) { hnPlatCaptura("pausar", NULL, 0); return; }
    if (ftCapEstado == 2) { hnPlatCaptura("continuar", NULL, 0); return; }
    if (ftCapEstado != 0) return;
    if (ftGravModo == 1) { ftCapNome("video", "mp4", c, sizeof(c)); hnPlatCaptura("video", c, 0); }
    else if (ftGravModo == 2) { ftCapNome("foto", "jpg", c, sizeof(c)); hnPlatCaptura("foto", c, 0); }
    else if (ftGravModo == 3) { ftCapNome("tela", "mp4", c, sizeof(c)); hnPlatCaptura("tela", c, 1); }
    else if (ftGravModo == 4) { ftCapNome("print", "png", c, sizeof(c)); hnPlatCaptura("print", c, 3000); }
    else if (ftGravModo == 5) { ftCapNome("tudo", "mp4", c, sizeof(c)); hnPlatCaptura("tela", c, 1); }
    ftCapLidoEm = -10;
#else
    snprintf(ftCapMsg, sizeof(ftCapMsg), "Camera, tela e print so no Android. No PS4 use o botao SHARE.");
#endif
}
static void ftCapParar(void) {
#ifdef HN_ANDROID
    if (ftGravCapturando()) hnPlatCaptura("parar", NULL, 0);
    ftCapLidoEm = -10;
#endif
}

static void ftGravControles(uint32_t novo) {
    if (ftSegundos() - ftGravListadoEm > 1.0) ftGravListar();
    if (ftGravEnviarAberto) {
        if (novo & ORBIS_PAD_BUTTON_UP) ftGravEnviarSel = (ftGravEnviarSel + FT_GRAV_OPCOES - 1) % FT_GRAV_OPCOES;
        if (novo & ORBIS_PAD_BUTTON_DOWN) ftGravEnviarSel = (ftGravEnviarSel + 1) % FT_GRAV_OPCOES;
        if (novo & ORBIS_PAD_BUTTON_CROSS) {
            ftGravEnviarAberto = false;
            int op = ftGravEnviarSel;
            if (op == 0) ftGravTocar(ftGravSel);
            else if (op >= 1 && op <= 3) ftGravEnviar(op - 1);
            else if (op == 4) {
                char c[300]; ftGravCaminho(ftGravSel, c, sizeof(c));
                if (ftGravEstaTocando(c)) ftGravPararPlay();
                bool ok = remove(c) == 0;
                snprintf(hnEnvioAviso, sizeof(hnEnvioAviso), ok ? "Apagada: %.60s" : "Nao consegui apagar %.60s", ftGravNomes[ftGravSel]);
                ftGravListar();
                if (ftGravN == 0) ftGravFoco = 0;
            }
        }
        if (novo & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_TRIANGLE)) ftGravEnviarAberto = false;
        return;
    }
    if (ftGravFoco == 0) {
        // Cima/Baixo troca o modo (só parado).
        bool ocupado = ftGravRodando || ftGravCapturando();
        if (!ocupado && (novo & ORBIS_PAD_BUTTON_UP)) { ftGravModo = (ftGravModo + FT_GRAV_MODOS - 1) % FT_GRAV_MODOS; ftCapMsg[0] = 0; }
        if (!ocupado && (novo & ORBIS_PAD_BUTTON_DOWN)) { ftGravModo = (ftGravModo + 1) % FT_GRAV_MODOS; ftCapMsg[0] = 0; }
        if (novo & ORBIS_PAD_BUTTON_CROSS) {
            if (ftGravModo != 0) ftCapAcao();
            else if (!ftGravRodando) { ftGravPararPlay(); ftGravIniciar(); }
            else ftGravPausado = !ftGravPausado;
        }
        if (novo & ORBIS_PAD_BUTTON_SQUARE) {
            if (ftGravRodando) { ftGravPausado = false; ftGravParar = true; ftGravListadoEm = -10.0; }
            if (ftGravCapturando()) ftCapParar();
        }
        if ((novo & ORBIS_PAD_BUTTON_RIGHT) && ftGravN > 0) ftGravFoco = 1;
        if (novo & ORBIS_PAD_BUTTON_CIRCLE) {
            if (ftGravRodando) { ftGravPausado = false; ftGravParar = true; }
            ftCapParar();
            ftGravPararPlay();
            ftTela = FT_TELA_MENU;
        }
        return;
    }
    // Lista
    if ((novo & ORBIS_PAD_BUTTON_LEFT) && ftGravIcone) { ftGravIcone = false; return; }
    if ((novo & ORBIS_PAD_BUTTON_RIGHT) && ftGravN > 0) { ftGravIcone = true; return; }
    if (ftGravN <= 0 || (novo & (ORBIS_PAD_BUTTON_LEFT | ORBIS_PAD_BUTTON_CIRCLE))) { ftGravFoco = 0; ftGravIcone = false; ftGravApagarEm = -10.0; return; }
    if ((novo & ORBIS_PAD_BUTTON_CROSS) && ftGravIcone) { ftGravEnviarAberto = true; ftGravEnviarSel = 0; return; }
    if (novo & ORBIS_PAD_BUTTON_UP) { ftGravSel = (ftGravSel + ftGravN - 1) % ftGravN; ftGravApagarEm = -10.0; }
    if (novo & ORBIS_PAD_BUTTON_DOWN) { ftGravSel = (ftGravSel + 1) % ftGravN; ftGravApagarEm = -10.0; }
    if (novo & ORBIS_PAD_BUTTON_CROSS) ftGravTocar(ftGravSel);
    if (novo & ORBIS_PAD_BUTTON_TRIANGLE) { ftGravEnviarAberto = true; ftGravEnviarSel = 0; }
    if (novo & ORBIS_PAD_BUTTON_SQUARE) {
        char c[300]; ftGravCaminho(ftGravSel, c, sizeof(c));
        if (ftSegundos() - ftGravApagarEm < 5.0) {
            if (ftGravEstaTocando(c)) ftGravPararPlay();
            bool ok = remove(c) == 0;
            snprintf(hnEnvioAviso, sizeof(hnEnvioAviso), ok ? "Apagada: %.60s" : "Nao consegui apagar %.60s", ftGravNomes[ftGravSel]);
            ftGravApagarEm = -10.0;
            ftGravListar();
            if (ftGravN == 0) ftGravFoco = 0;
        }
        else { ftGravApagarEm = ftSegundos(); snprintf(hnEnvioAviso, sizeof(hnEnvioAviso), "Aperte Quadrado de novo para apagar %.60s.", ftGravNomes[ftGravSel]); }
    }
}

static void ftDesenharGravador(uint32_t* p) {
    ftFundo(p);
    ftTopo(p, "GRAVADOR", "Audio, camera, foto, tela e print");
    if (ftSegundos() - ftGravListadoEm > 1.0) ftGravListar();
    // Esquerda: modos (coluna) e o modo escolhido.
    bool focoGravar = ftGravFoco == 0 && !ftGravEnviarAberto;
    bool audio = ftGravModo == 0;
    bool gravando = audio ? ftGravRodando : ftGravCapturando();
    bool pausado = audio ? ftGravPausado : ftCapEstado == 2;
    ftCaixa(p, 60, 130, 900, 760, FT_COR_CARTAO);
    ftCaixa(p, 60, 130, 8, 760, gravando ? (pausado ? FT_COR_AMARELO : FT_COR_VERMELHO) : (focoGravar ? FT_COR_AZUL : 0xFF2A3644));
    for (int i = 0; i < FT_GRAV_MODOS; i++) {
        int y = 150 + i * 72;
        bool s = i == ftGravModo;
        ftCaixa(p, 85, y, 320, 62, s ? (focoGravar ? FT_COR_CARTAO_SEL : 0xFF22303F) : 0xFF151C25);
        if (s) ftCaixa(p, 85, y, 6, 62, focoGravar ? FT_COR_AZUL : FT_COR_CINZA);
        desenharTexto(p, FT_GRAV_MODO_NOME[i], 22, 105, y + 19, s ? (focoGravar ? FT_COR_AZUL : FT_COR_BRANCO) : FT_COR_CINZA);
    }
    const char* estado = gravando ? (ftCapEstado == 3 && !audio ? "AGUARDANDO" : pausado ? "PAUSADO" : "GRAVANDO") : (audio && ftGravErro ? "ERRO" : "PRONTO");
    uint32_t corEstado = gravando ? (pausado || ftCapEstado == 3 ? FT_COR_AMARELO : FT_COR_VERMELHO) : (audio && ftGravErro ? FT_COR_VERMELHO : FT_COR_VERDE);
    desenharTexto(p, estado, 34, 430, 150, corEstado);
    if (gravando && !pausado && ((int)(ftSegundos() * 2) & 1)) { for (int y = -12; y <= 12; y++) for (int x = -12; x <= 12; x++) if (x * x + y * y <= 144) p[(170 + y) * FT_LARGURA + 700 + x] = FT_COR_VERMELHO; }
    char tempo[32];
    ftHorario(audio ? ftGravSegundos : ftCapSegundos(), tempo, sizeof(tempo), false);
    if (ftGravModo != 2 && ftGravModo != 4) desenharTexto(p, tempo, 64, 430, 205, FT_COR_BRANCO);
    bool comPrevia = ftGravModo == 1 || ftGravModo == 2 || ftGravModo == 5;
    if (comPrevia) {
        // A prévia da câmera (Android) fica por cima deste retângulo.
        ftCaixa(p, FT_PREVIA_X, FT_PREVIA_Y, FT_PREVIA_W, FT_PREVIA_H, 0xFF000000);
#ifdef HN_ANDROID
        if (!hnPlatTemCamera()) desenharTexto(p, "Nenhuma camera neste aparelho", 22, FT_PREVIA_X + 20, FT_PREVIA_Y + 120, FT_COR_CINZA);
#else
        desenharTexto(p, "Camera so no Android", 22, FT_PREVIA_X + 20, FT_PREVIA_Y + 120, FT_COR_CINZA);
#endif
    }
    else {
        static const char* dica[FT_GRAV_MODOS] = { "Microfone do controle, fone ou do aparelho.", "", "",
            "Grava a tela inteira com o som do microfone. Pode sair do app (Home) que continua gravando.",
            "Espera 3 s e fotografa a tela inteira. Da tempo de abrir outro app.", "" };
        int yy = 320;
        const char* t = dica[ftGravModo];
        char linha[64];
        while (*t && yy < 520) {   // quebra simples em linhas de ~40 letras
            int n = (int)strlen(t); if (n > 40) { n = 40; while (n > 20 && t[n] != ' ') n--; }
            snprintf(linha, sizeof(linha), "%.*s", n, t); desenharTexto(p, linha, 22, 430, yy, FT_COR_CINZA);
            t += n; while (*t == ' ') t++; yy += 34;
        }
    }
    if (audio && ftGravArquivo[0]) { const char* b = strrchr(ftGravArquivo, '/'); desenharTexto(p, b ? b + 1 : ftGravArquivo, 20, 430, 600, FT_COR_CINZA); }
    if (audio && ftGravErro) {
        char e[160];
        snprintf(e, sizeof(e), "Microfone nao encontrado (0x%X).", (unsigned)ftGravErro);
        desenharTexto(p, e, 22, 430, 640, FT_COR_VERMELHO);
    }
    if (!audio && ftCapMsg[0]) desenharTexto(p, ftCapMsg, 20, 85, 600, FT_COR_AMARELO);
    // Botões de ação.
    bool aguardando = !audio && ftCapEstado == 3;
    const char* xAcao = aguardando ? "Confirme na janela do sistema" : ftGravModo == 2 ? "X  Tirar foto" : ftGravModo == 4 ? "X  Tirar print" :
                        gravando ? (pausado ? "X  Continuar" : "X  Pausar") : "X  Gravar";
    const char* acoes[3] = { xAcao, gravando && !aguardando && ftGravModo != 2 && ftGravModo != 4 ? "Quadrado  Parar e salvar" : "", "Direita  Arquivos" };
    for (int i = 0, linha = 0; i < 3; i++) if (acoes[i][0]) {
        int y = 650 + linha++ * 78;
        ftCaixa(p, 85, y, 560, 64, i == 0 && focoGravar ? FT_COR_CARTAO_SEL : 0xFF151C25);
        desenharTexto(p, acoes[i], 26, 110, y + 18, i == 0 && focoGravar ? FT_COR_AZUL : FT_COR_BRANCO);
    }
    // Direita: lista de gravações.
    bool focoLista = ftGravFoco == 1;
    ftCaixa(p, 990, 130, 870, 760, FT_COR_CARTAO);
    ftCaixa(p, 990, 130, 8, 760, focoLista ? FT_COR_AZUL : 0xFF2A3644);
    char titulo[80]; snprintf(titulo, sizeof(titulo), "ARQUIVOS (%d)", ftGravN);
    desenharTexto(p, titulo, 28, 1030, 150, focoLista ? FT_COR_AMARELO : FT_COR_BRANCO);
    if (ftGravN == 0) desenharTexto(p, "Nenhuma gravacao ainda.", 24, 1030, 220, FT_COR_CINZA);
    const int visiveis = 9;
    if (ftGravSel < ftGravOffLista) ftGravOffLista = ftGravSel;
    if (ftGravSel >= ftGravOffLista + visiveis) ftGravOffLista = ftGravSel - visiveis + 1;
    for (int k = 0; k < visiveis && ftGravOffLista + k < ftGravN; k++) {
        int i = ftGravOffLista + k, y = 205 + k * 72;
        bool s = focoLista && i == ftGravSel;
        char c[300]; ftGravCaminho(i, c, sizeof(c));
        bool tocando = ftGravEstaTocando(c);
        ftCaixa(p, 1020, y, 810, 62, s ? FT_COR_CARTAO_SEL : 0xFF151C25);
        char rot[64]; ftGravRotulo(ftGravNomes[i], rot, sizeof(rot));
        desenharTexto(p, rot, 24, 1040, y + 8, s ? FT_COR_AZUL : FT_COR_BRANCO);
        long seg = ftGravTam[i] > 44 ? (ftGravTam[i] - 44) / 32000 : 0;
        char info[64];
        if (ftGravExt(ftGravNomes[i], ".wav")) snprintf(info, sizeof(info), "%ld:%02ld   %.1f MB%s", seg / 60, seg % 60, ftGravTam[i] / 1048576.0, tocando ? "   TOCANDO" : "");
        else snprintf(info, sizeof(info), "%.1f MB", ftGravTam[i] / 1048576.0);
        desenharTexto(p, info, 18, 1040, y + 38, tocando ? FT_COR_VERDE : FT_COR_CINZA);
        // Ícone de opções (três pontos): Direita chega nele, X abre o menu.
        bool ic = s && ftGravIcone;
        ftCaixa(p, 1740, y + 8, 80, 46, ic ? FT_COR_AMARELO : 0xFF2A3644);
        for (int k = 0; k < 3; k++) ftCaixa(p, 1775, y + 16 + k * 11, 8, 8, ic ? 0xFF001018 : FT_COR_BRANCO);
    }
    if (focoLista) desenharTexto(p, "X tocar   Direita/Triangulo/segure OK: opcoes   Quadrado 2x apagar", 19, 1020, 860, FT_COR_CINZA);
    // Menu de opções da gravação.
    if (ftGravEnviarAberto) {
        char c[300]; ftGravCaminho(ftGravSel, c, sizeof(c));
        const char* ops[FT_GRAV_OPCOES] = { !ftGravExt(c, ".wav") ? "Abrir" : ftGravEstaTocando(c) ? "Parar" : "Tocar", "Enviar para o Telegram (Mensagens salvas)", "Enviar para o Dropbox (HyperNeiva_Uploads)",
                                           "Enviar para o Google Drive (Meu Drive)", "Apagar", "Cancelar" };
        ftCaixa(p, 1020, 250, 820, 110 + FT_GRAV_OPCOES * 70, 0xFF0B1624);
        ftCaixa(p, 1020, 250, 820, 4, FT_COR_AZUL);
        char rot[64]; ftGravRotulo(ftGravNomes[ftGravSel], rot, sizeof(rot));
        desenharTexto(p, rot, 28, 1050, 272, FT_COR_BRANCO);
        for (int i = 0; i < FT_GRAV_OPCOES; i++) {
            ftCaixa(p, 1050, 330 + i * 70, 760, 58, i == ftGravEnviarSel ? FT_COR_CARTAO_SEL : FT_COR_CARTAO);
            desenharTexto(p, ops[i], 24, 1070, 345 + i * 70, i == ftGravEnviarSel ? FT_COR_AZUL : (i == 4 ? FT_COR_VERMELHO : FT_COR_BRANCO));
        }
    }
    if (hnEnvioAviso[0]) desenharTexto(p, hnEnvioAviso, 22, 60, 920, FT_COR_AMARELO);
    ftRodape(p, focoLista ? "Cima/Baixo escolhe   X abrir/tocar   Triangulo opcoes   Quadrado apagar   Esquerda/O volta"
                          : "Cima/Baixo modo   X gravar/foto/print   Quadrado parar   Direita arquivos   O volta (para a gravacao)");
}

// ---------------------------------------------------------------- afinador
#define FT_AF_TAXA 16000
#define FT_AF_BLOCO 256
#define FT_AF_JANELA 2048
#define FT_AF_MAXLAG 250

static int16_t ftAfinAmostras[FT_AF_JANELA];
static volatile bool ftAfinRodando = false;
static volatile bool ftAfinParar = false;
static volatile int ftAfinErro = 0;
static volatile float ftAfinFreq = 0.0f;
static volatile float ftAfinNivel = 0.0f;
static volatile bool ftAfinSinal = false;
static int ftAfinModo = 0; // 0 = cromatico, 1 = violao
static float ftAfinMostrar = 0.0f;

static const char* ftAfinCordasNomes[] = { "E2", "A2", "D3", "G3", "B3", "E4" };
static const float ftAfinCordasFreq[] = { 82.41f, 110.00f, 146.83f, 196.00f, 246.94f, 329.63f };

static const char* ftAfinNomeIngles(int midi) {
    static const char* nomes[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    int n = midi % 12;
    if (n < 0) n += 12;
    return nomes[n];
}

static const char* ftAfinNomePortugues(int midi) {
    static const char* nomes[] = { "DO", "DO#", "RE", "RE#", "MI", "FA", "FA#", "SOL", "SOL#", "LA", "LA#", "SI" };
    int n = midi % 12;
    if (n < 0) n += 12;
    return nomes[n];
}

static float ftAfinDetectar(const int16_t* dados, int n, float* nivelSaida) {
    double media = 0.0;
    for (int i = 0; i < n; i++) media += dados[i];
    media /= (double)n;

    double energia = 0.0;
    for (int i = 0; i < n; i++) {
        double v = (double)dados[i] - media;
        energia += v * v;
    }
    float nivel = (float)sqrt(energia / (double)n);
    if (nivelSaida) *nivelSaida = nivel;
    if (nivel < 80.0f) return 0.0f;

    const int minLag = (int)(FT_AF_TAXA / 1000.0f);
    const int maxLag = (int)(FT_AF_TAXA / 65.0f);
    const int janela = n - maxLag;
    if (janela < 128) return 0.0f;

    static double d[FT_AF_MAXLAG + 2];
    static double cm[FT_AF_MAXLAG + 2];
    for (int tau = 1; tau <= maxLag; tau++) {
        double soma = 0.0;
        for (int i = 0; i < janela; i++) {
            double delta = (double)dados[i] - (double)dados[i + tau];
            soma += delta * delta;
        }
        d[tau] = soma;
    }

    cm[0] = 1.0;
    double corrida = 0.0;
    for (int tau = 1; tau <= maxLag; tau++) {
        corrida += d[tau];
        cm[tau] = corrida > 0.0 ? (d[tau] * tau / corrida) : 1.0;
    }

    int escolhido = -1;
    for (int tau = minLag; tau <= maxLag; tau++) {
        if (cm[tau] < 0.20) {
            while (tau + 1 <= maxLag && cm[tau + 1] < cm[tau]) tau++;
            escolhido = tau;
            break;
        }
    }
    if (escolhido < 0) {
        double melhor = 1e9;
        for (int tau = minLag; tau <= maxLag; tau++) {
            if (cm[tau] < melhor) { melhor = cm[tau]; escolhido = tau; }
        }
        if (melhor > 0.45) return 0.0f;
    }
    if (escolhido <= 1 || escolhido >= maxLag) return 0.0f;

    double s0 = cm[escolhido - 1], s1 = cm[escolhido], s2 = cm[escolhido + 1];
    double denom = s0 - 2.0 * s1 + s2;
    double ajuste = fabs(denom) > 1e-9 ? (s0 - s2) / (2.0 * denom) : 0.0;
    if (ajuste < -0.5) ajuste = -0.5;
    if (ajuste > 0.5) ajuste = 0.5;

    double freq = (double)FT_AF_TAXA / ((double)escolhido + ajuste);
    if (freq < 60.0 || freq > 1100.0) return 0.0f;
    return (float)freq;
}

static void* ftAfinThread(void*) {
    typedef int (*AbrirMic)(int32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
    typedef int (*LerMic)(int32_t, void*);
    typedef int (*FecharMic)(int32_t);

    int mic = ((AbrirMic)sceAudioInOpen)(global_uId, 0, 0, 256, 16000, 0);
    if (mic < 0) mic = ((AbrirMic)sceAudioInOpen)(255, 0, 0, 256, 16000, 0);
    if (mic < 0) {
        ftAfinErro = (int)(unsigned)mic;
        ftAfinRodando = false;
        return NULL;
    }

    int16_t bloco[FT_AF_BLOCO];
    int total = 0;
    int erros = 0;
    while (!ftAfinParar) {
        int r = ((LerMic)sceAudioInInput)(mic, bloco);
        if (r < 0) {
            if (++erros > 300) { ftAfinErro = -4; break; }
            sceKernelUsleep(5000);
            continue;
        }
        erros = 0;
        int n = (r == 0 || r > FT_AF_BLOCO) ? FT_AF_BLOCO : r;
        if (total + n > FT_AF_JANELA) {
            int sobra = total + n - FT_AF_JANELA;
            if (sobra > total) sobra = total;
            memmove(ftAfinAmostras, ftAfinAmostras + sobra,
                    (size_t)(total - sobra) * sizeof(int16_t));
            total -= sobra;
        }
        if (n > FT_AF_JANELA - total) n = FT_AF_JANELA - total;
        memcpy(ftAfinAmostras + total, bloco, (size_t)n * sizeof(int16_t));
        total += n;

        if (total >= FT_AF_JANELA) {
            float nivel = 0.0f;
            float freq = ftAfinDetectar(ftAfinAmostras, FT_AF_JANELA, &nivel);
            ftAfinNivel = nivel;
            ftAfinFreq = freq;
            ftAfinSinal = (freq > 0.0f);
            total = 0;
        }
    }

    ((FecharMic)sceAudioInClose)(mic);
    ftAfinFreq = 0.0f;
    ftAfinNivel = 0.0f;
    ftAfinSinal = false;
    ftAfinRodando = false;
    return NULL;
}

static void ftAfinIniciar(void) {
    if (ftAfinRodando) return;
    ftAfinErro = 0;
    ftAfinFreq = 0.0f;
    ftAfinNivel = 0.0f;
    ftAfinSinal = false;
    ftAfinMostrar = 0.0f;
    ftAfinParar = false;
    ftAfinRodando = true;
    pthread_t th;
    if (pthread_create(&th, NULL, ftAfinThread, NULL) != 0) {
        ftAfinRodando = false;
        ftAfinErro = -3;
    }
    else pthread_detach(th);
}

static void ftAfinPararThread(void) {
    if (!ftAfinRodando) return;
    ftAfinParar = true;
    for (int i = 0; i < 100 && ftAfinRodando; i++) sceKernelUsleep(10000);
    ftAfinMostrar = 0.0f;
}

static void ftDesenharAfinador(uint32_t* p) {
    ftFundo(p);
    ftTopo(p, "AFINADOR", "Referencia A4 = 440 Hz");
    ftCaixa(p, 210, 150, 1500, 780, FT_COR_CARTAO);
    ftCaixa(p, 210, 150, 8, 780, ftAfinSinal ? FT_COR_VERDE : FT_COR_AZUL);

    char notaGrande[16] = "--";
    char notaPt[24] = "";
    char freqTxt[64] = "Sem leitura";
    char centsTxt[32] = "";
    char estado[40] = "OUVINDO";
    uint32_t corNota = FT_COR_CINZA;
    uint32_t corEstado = FT_COR_AZUL;
    float cents = 0.0f;
    int cordaAtual = -1;
    float freq = ftAfinFreq;

    if (ftAfinSinal && freq > 0.0f) {
        if (ftAfinMostrar <= 0.0f) ftAfinMostrar = freq;
        else ftAfinMostrar = ftAfinMostrar * 0.82f + freq * 0.18f;
        freq = ftAfinMostrar;

        float alvo = 440.0f;
        if (ftAfinModo == 1) {
            float melhor = 1e9f;
            for (int i = 0; i < 6; i++) {
                float c = (float)fabs(1200.0 * log((double)freq / (double)ftAfinCordasFreq[i]) / log(2.0));
                if (c < melhor) { melhor = c; cordaAtual = i; }
            }
            alvo = ftAfinCordasFreq[cordaAtual];
            snprintf(notaGrande, sizeof(notaGrande), "%s", ftAfinCordasNomes[cordaAtual]);
            snprintf(notaPt, sizeof(notaPt), "CORDA %d", 6 - cordaAtual);
        }
        else {
            int midi = (int)floor(69.0 + 12.0 * log((double)freq / 440.0) / log(2.0) + 0.5);
            alvo = (float)(440.0 * pow(2.0, (midi - 69) / 12.0));
            snprintf(notaGrande, sizeof(notaGrande), "%s%d", ftAfinNomeIngles(midi), midi / 12 - 1);
            snprintf(notaPt, sizeof(notaPt), "%s", ftAfinNomePortugues(midi));
        }

        cents = (float)(1200.0 * log((double)freq / (double)alvo) / log(2.0));
        snprintf(freqTxt, sizeof(freqTxt), "%.1f Hz", freq);
        float centsMostrar = cents;
        if (centsMostrar > 50.0f) centsMostrar = 50.0f;
        if (centsMostrar < -50.0f) centsMostrar = -50.0f;
        snprintf(centsTxt, sizeof(centsTxt), "%+.0f cents", centsMostrar);

        if (fabs(cents) <= 4.0f) {
            snprintf(estado, sizeof(estado), "AFINADO");
            corNota = FT_COR_VERDE;
            corEstado = FT_COR_VERDE;
        }
        else if (cents < 0.0f) {
            snprintf(estado, sizeof(estado), "ABAIXO");
            corNota = FT_COR_AMARELO;
            corEstado = FT_COR_AMARELO;
        }
        else {
            snprintf(estado, sizeof(estado), "ACIMA");
            corNota = FT_COR_AMARELO;
            corEstado = FT_COR_AMARELO;
        }
    }
    else if (!ftAfinRodando) {
        snprintf(estado, sizeof(estado), "%s", ftAfinErro ? "MICROFONE INDISPONIVEL" : "PAUSADO");
        corEstado = ftAfinErro ? FT_COR_VERMELHO : FT_COR_CINZA;
        if (ftAfinErro) snprintf(freqTxt, sizeof(freqTxt), "Erro 0x%X", (unsigned)ftAfinErro);
    }
    else {
        snprintf(estado, sizeof(estado), "SEM SOM");
        corEstado = FT_COR_AMARELO;
        snprintf(freqTxt, sizeof(freqTxt), "Toque uma corda perto do microfone");
    }

    ftTextoCentral(p, notaGrande, 140, 180, corNota);
    if (notaPt[0]) ftTextoCentral(p, notaPt, 34, 330, FT_COR_CINZA);
    ftTextoCentral(p, freqTxt, ftAfinSinal ? 44 : 30, 382, ftAfinSinal ? FT_COR_BRANCO : FT_COR_CINZA);
    ftTextoCentral(p, estado, 34, 440, corEstado);

    ftCaixa(p, 560, 540, 800, 4, 0xFF536273);
    ftCaixa(p, 930, 536, 60, 12, 0xFF1E5B3A);
    ftCaixa(p, 958, 528, 4, 28, FT_COR_VERDE);
    for (int i = -50; i <= 50; i += 25) {
        int tx = 960 + i * 8;
        ftCaixa(p, tx, 534, 2, 16, i == 0 ? FT_COR_VERDE : 0xFF536273);
    }
    if (ftAfinSinal) {
        float cm = cents;
        if (cm > 50.0f) cm = 50.0f;
        if (cm < -50.0f) cm = -50.0f;
        int nx = 960 + (int)(cm * 8.0f);
        ftCaixa(p, nx - 4, 500, 8, 90, fabs(cents) <= 4.0f ? FT_COR_VERDE : FT_COR_AMARELO);
    }
    if (centsTxt[0]) ftTextoCentral(p, centsTxt, 30, 600, corEstado);

    if (ftAfinModo == 1) {
        char modo[64];
        snprintf(modo, sizeof(modo), "MODO VIOLAO - corda mais proxima: %s", cordaAtual >= 0 ? ftAfinCordasNomes[cordaAtual] : "--");
        ftTextoCentral(p, modo, 24, 660, FT_COR_CINZA);
        for (int i = 0; i < 6; i++) {
            int bx = 300 + i * 220;
            bool ativa = (i == cordaAtual);
            ftCaixa(p, bx, 710, 200, 90, ativa ? FT_COR_CARTAO_SEL : FT_COR_FUNDO);
            ftCaixa(p, bx, 710, 6, 90, ativa ? FT_COR_VERDE : 0xFF2A3644);
            desenharTexto(p, ftAfinCordasNomes[i], 30, bx + 22, 730, ativa ? FT_COR_VERDE : FT_COR_BRANCO);
            char hz[32];
            snprintf(hz, sizeof(hz), "%.1f Hz", ftAfinCordasFreq[i]);
            desenharTexto(p, hz, 20, bx + 22, 772, FT_COR_CINZA);
        }
    }
    else {
        ftTextoCentral(p, "MODO CROMATICO - qualquer nota musical", 24, 660, FT_COR_CINZA);
        ftTextoCentral(p, "Quadrado alterna cromatico / violao", 24, 720, FT_COR_CINZA);
    }

    if (ftAfinErro) {
        ftTextoCentral(p, "Ligue um fone com microfone ou use o microfone do controle.", 24, 840, FT_COR_VERMELHO);
    }
    ftRodape(p, "X ouvir/parar   Quadrado cromatico/violao   Bolinha voltar");
}

// ---------------------------------------------------------------- caixa de entrada
#define FT_MAX_MSGS 60
struct FtMsg { char de[64]; char assunto[80]; char texto[400]; };
static FtMsg ftMsgs[FT_MAX_MSGS];
static int ftMsgTotal = 0;
static int ftMsgSel = 0;
static bool ftMsgDetalhe = false;
static char ftMsgDeTemp[64];
static char ftMsgAssuntoTemp[80];

static void ftMsgsSalvar(void) {
    ftMkdirs(FT_CONF);
    FILE* f = fopen(FT_CONF "/caixa_hn.txt", "w");
    if (!f) return;
    for (int i = 0; i < ftMsgTotal; i++) {
        fprintf(f, "%s|%s|", ftMsgs[i].de, ftMsgs[i].assunto);
        for (const char* s = ftMsgs[i].texto; *s; s++) fputc(*s == '\n' ? ' ' : *s, f);
        fputc('\n', f);
    }
    fclose(f);
}

static void ftMsgsCarregar(void) {
    ftMsgTotal = 0;
    FILE* f = fopen(FT_CONF "/caixa_hn.txt", "r");
    if (f) {
        char linha[600];
        while (fgets(linha, sizeof(linha), f) && ftMsgTotal < FT_MAX_MSGS) {
            linha[strcspn(linha, "\r\n")] = 0;
            char* p1 = strchr(linha, '|'); if (!p1) continue;
            char* p2 = strchr(p1 + 1, '|'); if (!p2) continue;
            *p1 = 0; *p2 = 0;
            snprintf(ftMsgs[ftMsgTotal].de, sizeof(ftMsgs[0].de), "%s", linha);
            snprintf(ftMsgs[ftMsgTotal].assunto, sizeof(ftMsgs[0].assunto), "%s", p1 + 1);
            snprintf(ftMsgs[ftMsgTotal].texto, sizeof(ftMsgs[0].texto), "%s", p2 + 1);
            ftMsgTotal++;
        }
        fclose(f);
    }
    if (ftMsgSel >= ftMsgTotal) ftMsgSel = ftMsgTotal - 1;
    if (ftMsgSel < 0) ftMsgSel = 0;
}

static void ftDesenharCaixa(uint32_t* p) {
    ftFundo(p);
    ftTopo(p, "CAIXA DE ENTRADA", "X ler   Quadrado nova   Triangulo apagar   Bolinha volta");
    if (ftMsgDetalhe && ftMsgTotal > 0) {
        ftCaixa(p, 220, 150, 1480, 720, FT_COR_CARTAO);
        char cab[160];
        snprintf(cab, sizeof(cab), "De: %s", ftMsgs[ftMsgSel].de);
        desenharTexto(p, cab, 30, 280, 190, FT_COR_AZUL);
        snprintf(cab, sizeof(cab), "Assunto: %s", ftMsgs[ftMsgSel].assunto);
        desenharTexto(p, cab, 30, 280, 240, FT_COR_BRANCO);
        desenharTexto(p, ftMsgs[ftMsgSel].texto, 26, 280, 320, FT_COR_BRANCO);
        desenharTexto(p, "X ou Bolinha volta para a lista", 24, 280, 810, FT_COR_CINZA);
    }
    else {
        int inicio = ftMsgSel - 9;
        if (inicio < 0) inicio = 0;
        if (inicio > ftMsgTotal - 11) inicio = ftMsgTotal - 11;
        if (inicio < 0) inicio = 0;
        int fim = inicio + 11;
        if (fim > ftMsgTotal) fim = ftMsgTotal;
        for (int i = inicio; i < fim; i++) {
            int y = 150 + (i - inicio) * 70;
            if (i == ftMsgSel) ftCaixa(p, 180, y - 8, 1560, 60, FT_COR_CARTAO_SEL);
            char linha[160];
            snprintf(linha, sizeof(linha), "%s - %s", ftMsgs[i].de, ftMsgs[i].assunto);
            desenharTexto(p, linha, 28, 220, y, i == ftMsgSel ? FT_COR_AMARELO : FT_COR_BRANCO);
        }
        if (!ftMsgTotal) ftTextoCentral(p, "Nenhuma mensagem. Aperte Quadrado para escrever.", 30, 360, FT_COR_CINZA);
    }
    ftRodape(p, "Caixa local de mensagens do Hyper Neiva.");
}

// ---------------------------------------------------------------- terminal
#define FT_TERM_LINHAS 80
#define FT_TERM_TAM 220
static char ftTermLinhas[FT_TERM_LINHAS][FT_TERM_TAM];
static int ftTermTotal = 0;
static int ftTermScroll = 0;
static char ftTermUltimo[256] = "";

static void ftTermAdd(const char* fmt, ...) {
    if (ftTermTotal >= FT_TERM_LINHAS) {
        memmove(ftTermLinhas[0], ftTermLinhas[1], sizeof(ftTermLinhas[0]) * (FT_TERM_LINHAS - 1));
        ftTermTotal = FT_TERM_LINHAS - 1;
    }
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(ftTermLinhas[ftTermTotal], FT_TERM_TAM, fmt, ap);
    va_end(ap);
    ftTermTotal++;
    ftTermScroll = 0;
}

static void ftTermCmd(const char* comando) {
    char copia[256];
    snprintf(copia, sizeof(copia), "%s", comando);
    char* p = copia;
    while (*p == ' ') p++;
    char* arg = strchr(p, ' ');
    if (arg) { *arg = 0; arg++; while (*arg == ' ') arg++; }
    else arg = (char*)"";

    ftTermAdd("> %s", comando);
    if (!strcmp(p, "help") || !strcmp(p, "ajuda")) {
        ftTermAdd("Comandos: help, cls, echo, date, hora, ver, pwd, dir [pasta], cat [arquivo]");
        ftTermAdd("O opencode e o cmd do Windows nao rodam no PS4.");
    }
    else if (!strcmp(p, "cls") || !strcmp(p, "limpar")) {
        ftTermTotal = 0;
        ftTermScroll = 0;
    }
    else if (!strcmp(p, "echo")) ftTermAdd("%s", arg);
    else if (!strcmp(p, "date") || !strcmp(p, "data") || !strcmp(p, "hora")) {
        struct tm t; ftDataHora(&t);
        ftTermAdd("%02d/%02d/%04d %02d:%02d:%02d", t.tm_mday, t.tm_mon + 1, t.tm_year + 1900, t.tm_hour, t.tm_min, t.tm_sec);
    }
    else if (!strcmp(p, "ver")) ftTermAdd("Hyper Neiva 3.79 - PS4 (OpenOrbis)");
    else if (!strcmp(p, "pwd")) ftTermAdd(FT_RAIZ);
    else if (!strcmp(p, "dir") || !strcmp(p, "ls")) {
        const char* pasta = arg[0] ? arg : FT_RAIZ;
        DIR* d = opendir(pasta);
        if (!d) { ftTermAdd("Nao consegui abrir: %s", pasta); return; }
        ftTermAdd("Conteudo de %s:", pasta);
        struct dirent* e;
        int n = 0;
        while ((e = readdir(d)) && n < 18) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            ftTermAdd("  %s", e->d_name);
            n++;
        }
        closedir(d);
        if (!n) ftTermAdd("  (vazia)");
    }
    else if (!strcmp(p, "cat")) {
        if (!arg[0]) { ftTermAdd("Use: cat /data/HyperNeiva/arquivo.txt"); return; }
        if (strncmp(arg, FT_RAIZ, strlen(FT_RAIZ)) != 0) { ftTermAdd("So leio arquivos dentro de " FT_RAIZ); return; }
        FILE* f = fopen(arg, "r");
        if (!f) { ftTermAdd("Nao achei: %s", arg); return; }
        char linha[200];
        int n = 0;
        while (fgets(linha, sizeof(linha), f) && n < 16) { ftTermAdd("  %s", linha); n++; }
        fclose(f);
        if (!n) ftTermAdd("  (arquivo vazio)");
    }
    else if (!strcmp(p, "opencode") || !strcmp(p, "cmd")) {
        ftTermAdd("O opencode/cmd do PC nao existe no PS4. Use o terminal do PC para isso.");
    }
    else if (!p[0]) {
    }
    else ftTermAdd("Comando desconhecido: %s (digite help)", p);
}

static void ftDesenharTerminal(uint32_t* p) {
    ftFundo(p);
    ftTopo(p, "TERMINAL DO HYPER NEIVA", "X digitar comando   Cima/baixo rolar   Bolinha volta");
    ftCaixa(p, 120, 110, 1680, 820, 0xFF05080Bu);
    ftCaixa(p, 120, 110, 1680, 2, FT_COR_AZUL);
    int maxLinhas = 24;
    int inicio = ftTermTotal - maxLinhas - ftTermScroll;
    if (inicio < 0) inicio = 0;
    int fim = inicio + maxLinhas;
    if (fim > ftTermTotal) fim = ftTermTotal;
    for (int i = inicio; i < fim; i++) {
        desenharTexto(p, ftTermLinhas[i], 23, 150, 140 + (i - inicio) * 31, FT_COR_VERDE);
    }
    if (ftTermTotal == 0) {
        desenharTexto(p, "Hyper Neiva Terminal. Digite help para ver os comandos.", 26, 150, 160, FT_COR_CINZA);
    }
    desenharTexto(p, "X: novo comando", 24, 150, 950, FT_COR_CINZA);
    ftRodape(p, "Console do app (nao e o shell do Windows). Comandos seguros e somente leitura.");
}

// ---------------------------------------------------------------- QR / barras
static int ftQrAba = 0;
static int ftQrCampo = 0;
static char ftQrTexto[128] = "https://github.com/hyperneiva";
static char ftQrFone[40] = "";
static char ftQrMsg[160] = "Ola! Estou usando o Hyper Neiva.";
static char ftQrAviso[96] = "";

static void ftUrlCodificar(const char* entrada, char* saida, int tam) {
    static const char* hex = "0123456789ABCDEF";
    int n = 0;
    for (const unsigned char* s = (const unsigned char*)entrada; *s && n < tam - 4; s++) {
        if (isalnum(*s) || *s == '-' || *s == '_' || *s == '.' || *s == '~') saida[n++] = *s;
        else {
            saida[n++] = '%';
            saida[n++] = hex[*s >> 4];
            saida[n++] = hex[*s & 15];
        }
    }
    saida[n] = 0;
}

static void ftQrMontarLink(char* saida, int tam) {
    char fone[40];
    int n = 0;
    for (const char* s = ftQrFone; *s && n < 39; s++) if (isdigit((unsigned char)*s)) fone[n++] = *s;
    fone[n] = 0;
    char msg[600];
    ftUrlCodificar(ftQrMsg, msg, sizeof(msg));
    if (fone[0]) snprintf(saida, tam, "https://wa.me/%s?text=%s", fone, msg);
    else snprintf(saida, tam, "https://wa.me/?text=%s", msg);
}

static void ftDesenharCodigoBarras(uint32_t* p, const char* dados, int x, int y, int largura, int altura) {
    static const char* padrao[10] = { "NNWWN", "WNNNW", "NWNNW", "WWNNN", "NNWNW", "WNWNN", "NWWNN", "NNNWW", "WNNWN", "NWNWN" };
    char digitos[64];
    int n = 0;
    for (const char* s = dados; *s && n < 60; s++) if (isdigit((unsigned char)*s)) digitos[n++] = *s;
    if (n == 0) return;
    if (n % 2) {
        memmove(digitos + 1, digitos, n + 1);
        digitos[0] = '0';
        n++;
    }
    digitos[n] = 0;
    int unidade = largura / (n / 2 * 18 + 9);   // por par: 2 largas (3) e 3 estreitas em cada dígito; início 4, fim 5
    if (unidade < 2) unidade = 2;
    int cx = x;
    int total = 0;
    // Inicio: barra estreita, espaco estreito, barra estreita, espaco estreito.
    ftCaixa(p, cx, y, unidade, altura, FT_COR_BRANCO); cx += unidade;
    cx += unidade;
    ftCaixa(p, cx, y, unidade, altura, FT_COR_BRANCO); cx += unidade;
    cx += unidade;
    total += 4;
    for (int par = 0; par < n; par += 2) {
        const char* a = padrao[digitos[par] - '0'];
        const char* b = padrao[digitos[par + 1] - '0'];
        for (int k = 0; k < 5; k++) {
            int wa = a[k] == 'W' ? 3 : 1;
            int wb = b[k] == 'W' ? 3 : 1;
            ftCaixa(p, cx, y, wa * unidade, altura, FT_COR_BRANCO); cx += wa * unidade;
            cx += wb * unidade;
            total += wa + wb;
        }
    }
    // Fim: barra larga, espaco estreito, barra estreita.
    ftCaixa(p, cx, y, 3 * unidade, altura, FT_COR_BRANCO); cx += 3 * unidade;
    cx += unidade;
    ftCaixa(p, cx, y, unidade, altura, FT_COR_BRANCO); cx += unidade;
    total += 5;
    ftCaixa(p, x, y + altura + 8, total * unidade, 2, FT_COR_CINZA);
    desenharTexto(p, digitos, 24, x, y + altura + 20, FT_COR_CINZA);
}

static void ftDesenharQr(uint32_t* p) {
    ftFundo(p);
    ftTopo(p, "QR E CODIGO DE BARRAS", "Cima: abas (Esq/Dir troca)   L1/R1   X digitar   O volta");
    static const char* abas[] = { "QR CODE", "WHATSAPP", "COD. BARRAS", "LER" };
    for (int i = 0; i < 4; i++) ftAbaDesenhar(p, 230 + i * 350, 120, 320, 56, abas[i], 24, i == ftQrAba);

    if (ftQrAba == 0) {
        desenharTexto(p, "Texto ou link:", 26, 240, 230, FT_COR_CINZA);
        desenharTexto(p, ftQrTexto, 26, 240, 280, FT_COR_BRANCO);
        if (strlen(ftQrTexto) > 0 && strlen(ftQrTexto) <= 106) remotoDesenharQrTexto(p, ftQrTexto, 760, 300, 9);
        else ftTextoCentral(p, "X para digitar um texto/link (ate 106 caracteres)", 28, 420, FT_COR_CINZA);
        desenharTexto(p, "X digitar texto ou link", 24, 240, 820, FT_COR_CINZA);
    }
    else if (ftQrAba == 1) {
        char link[700];
        ftQrMontarLink(link, sizeof(link));
        desenharTexto(p, "Telefone (com DDI/DDD):", 26, 240, 220, ftQrCampo == 0 ? FT_COR_AMARELO : FT_COR_CINZA);
        desenharTexto(p, ftQrFone[0] ? ftQrFone : "(vazio)", 30, 240, 260, FT_COR_BRANCO);
        desenharTexto(p, "Mensagem:", 26, 240, 330, ftQrCampo == 1 ? FT_COR_AMARELO : FT_COR_CINZA);
        desenharTexto(p, ftQrMsg, 26, 240, 370, FT_COR_BRANCO);
        if (strlen(link) <= 106) remotoDesenharQrTexto(p, link, 1300, 300, 7);
        else ftTextoCentral(p, "Link muito longo para o QR. Encurte a mensagem.", 28, 440, FT_COR_VERMELHO);
        desenharTexto(p, "Esquerda/direita escolhe o campo   X digitar", 24, 240, 820, FT_COR_CINZA);
    }
    else if (ftQrAba == 2) {
        desenharTexto(p, "Codigo 2 de 5 intercalado (numeros):", 26, 240, 230, FT_COR_CINZA);
        desenharTexto(p, ftQrTexto, 28, 240, 280, FT_COR_BRANCO);
        ftDesenharCodigoBarras(p, ftQrTexto, 320, 380, 1280, 220);
        desenharTexto(p, "X digitar os numeros", 24, 240, 820, FT_COR_CINZA);
    }
    else {
        ftTextoCentral(p, "LEITOR DE CODIGO", 40, 260, FT_COR_AZUL);
        ftTextoCentral(p, "O leitor precisa da camera do PS4 e ainda nao foi", 28, 330, FT_COR_BRANCO);
        ftTextoCentral(p, "integrado nesta versao. Use o QR para gerar codigos.", 28, 370, FT_COR_BRANCO);
        ftTextoCentral(p, "O Telegram e o Meet ja leem QR pelo celular.", 26, 440, FT_COR_CINZA);
    }
    if (ftQrAviso[0]) desenharTexto(p, ftQrAviso, 24, 240, 880, FT_COR_AMARELO);
    ftRodape(p, "QR com correcao L para links curtos. WhatsApp abre no celular de quem ler.");
}

// ---------------------------------------------------------------- IME resultados
static void ftImeResultado(int modo, const char* texto) {
    if (agImeResultado(modo, texto)) return;   // agenda e contatos (ft_agenda_contatos.h)
    if (modo == FT_IME_MSG_DE) {
        snprintf(ftMsgDeTemp, sizeof(ftMsgDeTemp), "%s", texto);
        ftImeAbrir(FT_IME_MSG_ASSUNTO, "Assunto da mensagem", "", 70);
        return;
    }
    if (modo == FT_IME_MSG_ASSUNTO) {
        snprintf(ftMsgAssuntoTemp, sizeof(ftMsgAssuntoTemp), "%s", texto);
        ftImeAbrir(FT_IME_MSG_TEXTO, "Texto da mensagem", "", 380);
        return;
    }
    if (modo == FT_IME_MSG_TEXTO) {
        if (ftMsgTotal < FT_MAX_MSGS) {
            snprintf(ftMsgs[ftMsgTotal].de, sizeof(ftMsgs[0].de), "%s", ftMsgDeTemp[0] ? ftMsgDeTemp : "Eu");
            snprintf(ftMsgs[ftMsgTotal].assunto, sizeof(ftMsgs[0].assunto), "%s", ftMsgAssuntoTemp[0] ? ftMsgAssuntoTemp : "(sem assunto)");
            snprintf(ftMsgs[ftMsgTotal].texto, sizeof(ftMsgs[0].texto), "%s", texto);
            ftMsgTotal++;
            ftMsgSel = ftMsgTotal - 1;
            ftMsgsSalvar();
            ftAviso("Mensagem salva na caixa.");
        }
        ftMsgDeTemp[0] = ftMsgAssuntoTemp[0] = 0;
        return;
    }
    if (modo == FT_IME_TERMINAL) {
        snprintf(ftTermUltimo, sizeof(ftTermUltimo), "%s", texto);
        ftTermCmd(texto);
        return;
    }
    if (modo == FT_IME_QR_TEXTO) {
        snprintf(ftQrTexto, sizeof(ftQrTexto), "%s", texto);
        ftQrAviso[0] = 0;
        return;
    }
    if (modo == FT_IME_QR_FONE) {
        snprintf(ftQrFone, sizeof(ftQrFone), "%s", texto);
        ftQrCampo = 1;
        return;
    }
    if (modo == FT_IME_QR_MSG) {
        snprintf(ftQrMsg, sizeof(ftQrMsg), "%s", texto);
        return;
    }
    if (modo == FT_IME_CALC_VALOR) {
        double valor = 0.0;
        if (ftCalcTextoNumero(texto, &valor) && ftCalcImeCat >= 0 && ftCalcImeCampo >= 0) {
            ftCalcSetCampo(ftCalcImeCat, ftCalcImeCampo, valor);
        }
        ftCalcImeCat = -1;
        ftCalcImeCampo = -1;
        return;
    }
    if (modo == FT_IME_QUOTE_BUSCA) {
        ftQuoteBuscarTitulos(texto);
        return;
    }
    if (modo == FT_IME_QUOTE_COPIAR) {
        snprintf(ftQuoteClipboard, sizeof(ftQuoteClipboard), "%s", texto);
        snprintf(ftQuoteAviso, sizeof(ftQuoteAviso), "Texto pronto no teclado: %.120s", ftQuoteClipboard);
        return;
    }
}

// ---------------------------------------------------------------- abrir ferramenta
static void ftEmpilharFerramentas(void) {
    empilharMenu(MENU_FERRAMENTAS, sel, 0);
}

static void ftAbrirFerramenta(void) {
    ftFocoAbas = false;
    if (ftSel == 0) {
        ftTela = FT_TELA_CALC;
        ftCalcAbrir();
    }
    else if (ftSel == 1) {
        ftMkdirs(FT_NOTAS);
        inicializarNotepad();
        snprintf(pastaDestinoFinal, sizeof(pastaDestinoFinal), "%s", FT_NOTAS);
        nomeArquivo[0] = 0;
        ftEmpilharFerramentas();
        menuAtual = MENU_NOTEPAD;
    }
    else if (ftSel == 2) {
        ftTela = FT_TELA_RELOGIO;
        ftRelogioAba = 0;
        ftAlarmesCarregar();
    }
    else if (ftSel == 3) {
        ftTela = FT_TELA_GRAVADOR;
        ftGravErro = 0;
        ftGravArquivo[0] = 0;
        ftGravFoco = 0;
        ftGravEnviarAberto = false;
        hnEnvioAviso[0] = 0;
        ftGravListar();
    }
    else if (ftSel == 4) {
        ftTela = FT_TELA_AFINADOR;
        ftAfinModo = 0;
        ftAfinIniciar();
    }
    else if (ftSel == 5) {
        ftTela = FT_TELA_CONTATOS;
        ctAbrirTela();
    }
    else if (ftSel == 6) {
        ftTela = FT_TELA_CAIXA;
        ftMsgsCarregar();
        ftMsgDetalhe = false;
    }
    else if (ftSel == 7) {
        ftTela = FT_TELA_TERMINAL;
        if (ftTermTotal == 0) {
            ftTermAdd("Hyper Neiva Terminal 3.87");
            ftTermAdd("Digite help para ver os comandos.");
        }
    }
    else if (ftSel == 8) {
        ftEmpilharFerramentas();
        iaAbrir();
    }
    else if (ftSel == 9) {
        ftTela = FT_TELA_QR;
        ftQrAba = 0;
        ftQrAviso[0] = 0;
    }
    else if (ftSel == 10) {
        ftEmpilharFerramentas();
        tempoAbrir();
    }
    else if (ftSel == 11) {
        ftTela = FT_TELA_AGENDA;
        agAbrirTela();
    }
}

// ---------------------------------------------------------------- controles
static int ftRtUltimoQuadro = -100;   // último quadro desenhado em pé (celular); no PS4 fica sempre antigo
extern int frameContadorGlobal;
static bool ftControles(uint32_t botoes, uint32_t antigos, int32_t uId) {
    (void)uId;
    ftImeProcessar();
    if (ftImeAberto) return false;
    uint32_t novo = botoes & ~antigos;

    if (ftTela == FT_TELA_MENU) {
        if (novo & ORBIS_PAD_BUTTON_LEFT) ftSel = (ftSel + FT_TOTAL - 1) % FT_TOTAL;
        if (novo & ORBIS_PAD_BUTTON_RIGHT) ftSel = (ftSel + 1) % FT_TOTAL;
        int linha = frameContadorGlobal - ftRtUltimoQuadro <= 3 ? 1 : 5;   // em pé é uma lista; deitado, grade de 5
        if (novo & ORBIS_PAD_BUTTON_UP) ftSel = (ftSel + FT_TOTAL - linha) % FT_TOTAL;
        if (novo & ORBIS_PAD_BUTTON_DOWN) ftSel = (ftSel + linha) % FT_TOTAL;
        if (novo & ORBIS_PAD_BUTTON_CROSS) ftAbrirFerramenta();
        if (novo & ORBIS_PAD_BUTTON_CIRCLE) return true;
        return false;
    }

    if (ftTela == FT_TELA_CALC) {
        if (ftCalcListaAberta) {
            if (novo & ORBIS_PAD_BUTTON_UP) ftCalcListaMover(-1);
            if (novo & ORBIS_PAD_BUTTON_DOWN) ftCalcListaMover(1);
            if (novo & ORBIS_PAD_BUTTON_CROSS) ftCalcListaConfirmar();
            if (novo & ORBIS_PAD_BUTTON_CIRCLE) ftCalcListaAberta = false;
            return false;
        }
        if (ftCalcRecurso >= 3 && ftQuoteCalAberto) {
            if (novo & ORBIS_PAD_BUTTON_LEFT) ftQuoteCalMover(1, -1);
            if (novo & ORBIS_PAD_BUTTON_RIGHT) ftQuoteCalMover(1, 1);
            if (novo & ORBIS_PAD_BUTTON_UP) ftQuoteCalMover(0, -7);
            if (novo & ORBIS_PAD_BUTTON_DOWN) ftQuoteCalMover(0, 7);
            if (novo & ORBIS_PAD_BUTTON_L2) ftQuoteCalMover(2, -1);
            if (novo & ORBIS_PAD_BUTTON_R2) ftQuoteCalMover(2, 1);
            if (novo & ORBIS_PAD_BUTTON_CROSS) ftQuoteCalConfirmar();
            if (novo & ORBIS_PAD_BUTTON_CIRCLE) {
                ftQuoteCalAberto = false;
                snprintf(ftQuoteAviso, sizeof(ftQuoteAviso), "Calendario cancelado.");
            }
            return false;
        }
        if (ftCalcRecurso >= 3 && ftQuoteMenu != FT_QMENU_NENHUM) {
            int total = 0;
            if (ftQuoteMenu == FT_QMENU_COPIAR) total = 4;
            else if (ftQuoteMenu == FT_QMENU_OPCOES) total = 6;
            else total = ftQuoteBuscaTotal;
            if (novo & ORBIS_PAD_BUTTON_UP) {
                if (total > 0) ftQuoteMenuSel = (ftQuoteMenuSel + total - 1) % total;
            }
            if (novo & ORBIS_PAD_BUTTON_DOWN) {
                if (total > 0) ftQuoteMenuSel = (ftQuoteMenuSel + 1) % total;
            }
            if (novo & ORBIS_PAD_BUTTON_CIRCLE) {
                if (ftQuoteMenu == FT_QMENU_BUSCA) ftQuoteMenu = FT_QMENU_OPCOES;
                else ftQuoteMenu = FT_QMENU_NENHUM;
                return false;
            }
            if (novo & ORBIS_PAD_BUTTON_CROSS) {
                if (ftQuoteMenu == FT_QMENU_COPIAR) {
                    if (ftQuoteMenuSel == 0) ftQuoteCopiarAtual();
                    else if (ftQuoteMenuSel == 1) {
                        ftQuotePrintPendente = true;
                        snprintf(ftQuoteAviso, sizeof(ftQuoteAviso), "Gerando print da tela...");
                    }
                    else if (ftQuoteMenuSel == 2) ftImeAbrir(FT_IME_QUOTE_COPIAR, "Texto copiado", ftQuoteClipboard, 220);
                    ftQuoteMenu = FT_QMENU_NENHUM;
                }
                else if (ftQuoteMenu == FT_QMENU_OPCOES) {
                    if (ftQuoteMenuSel == 0) {
                        ftQuoteAtualizar(ftQuoteSel);
                        ftQuoteMenu = FT_QMENU_NENHUM;
                    }
                    else if (ftQuoteMenuSel == 1) {
                        ftImeAbrir(FT_IME_QUOTE_BUSCA, "Buscar titulo", "", 60);
                        ftQuoteMenu = FT_QMENU_NENHUM;
                    }
                    else if (ftQuoteMenuSel == 2) {
                        ftQuoteRemoverAtual();
                        ftQuoteMenu = FT_QMENU_NENHUM;
                    }
                    else if (ftQuoteMenuSel == 3) {
                        ftQuoteMoverAtual(-1);
                        ftQuoteMenu = FT_QMENU_NENHUM;
                    }
                    else if (ftQuoteMenuSel == 4) {
                        ftQuoteMoverAtual(1);
                        ftQuoteMenu = FT_QMENU_NENHUM;
                    }
                    else ftQuoteMenu = FT_QMENU_NENHUM;
                }
                else if (ftQuoteMenu == FT_QMENU_BUSCA) {
                    if (ftQuoteMenuSel >= 0 && ftQuoteMenuSel < ftQuoteBuscaTotal) {
                        ftQuoteAdicionarDef(ftQuoteBuscaRes[ftQuoteMenuSel]);
                    }
                    ftQuoteMenu = FT_QMENU_NENHUM;
                }
                return false;
            }
            return false;
        }
        if (novo & ORBIS_PAD_BUTTON_R1) ftCalcTrocarRecurso(1);
        if (novo & ORBIS_PAD_BUTTON_L1) ftCalcTrocarRecurso(-1);
        if (ftFocoAbas) {
            if (novo & ORBIS_PAD_BUTTON_RIGHT) ftCalcTrocarRecurso(1);
            if (novo & ORBIS_PAD_BUTTON_LEFT) ftCalcTrocarRecurso(-1);
            if (novo & (ORBIS_PAD_BUTTON_DOWN | ORBIS_PAD_BUTTON_CROSS)) ftFocoAbas = false;
            if (novo & ORBIS_PAD_BUTTON_CIRCLE) { ftFocoAbas = false; ftTela = FT_TELA_MENU; }
            return false;
        }
        if (ftCalcRecurso == 0) {
            if (novo & ORBIS_PAD_BUTTON_LEFT) ftCalcMover(0);
            if (novo & ORBIS_PAD_BUTTON_RIGHT) ftCalcMover(1);
            if ((novo & ORBIS_PAD_BUTTON_UP) && !ftCalcMover(2)) ftFocoAbas = true;   // já na fileira de cima
            if (novo & ORBIS_PAD_BUTTON_DOWN) ftCalcMover(3);
            if (novo & ORBIS_PAD_BUTTON_CROSS) ftCalcPressionar();
            if (novo & ORBIS_PAD_BUTTON_SQUARE) { ftCalcCientifica = !ftCalcCientifica; ftCalcBotao = 0; }
        }
        else if (ftCalcRecurso <= 2) {
            if (novo & ORBIS_PAD_BUTTON_R2) ftCalcTrocarCategoria(1);
            if (novo & ORBIS_PAD_BUTTON_L2) ftCalcTrocarCategoria(-1);
            int total = ftCalcCampoTotal(ftCalcCategoria);
            if ((novo & ORBIS_PAD_BUTTON_UP) && (total <= 0 || ftCalcCampo == 0)) { ftFocoAbas = true; novo &= ~ORBIS_PAD_BUTTON_UP; }
            if (total > 0) {
                if (novo & ORBIS_PAD_BUTTON_UP) ftCalcCampo = (ftCalcCampo + total - 1) % total;
                if (novo & ORBIS_PAD_BUTTON_DOWN) ftCalcCampo = (ftCalcCampo + 1) % total;
                if (novo & ORBIS_PAD_BUTTON_LEFT) ftCalcAjustarCampo(-1);
                if (novo & ORBIS_PAD_BUTTON_RIGHT) ftCalcAjustarCampo(1);
                if (novo & ORBIS_PAD_BUTTON_CROSS) ftCalcEditarCampo();
            }
            if (novo & ORBIS_PAD_BUTTON_SQUARE) {
                ftCalcCamposInit[ftCalcCategoria] = false;
                ftCalcIniciarCampos(ftCalcCategoria);
                ftCalcCampo = 0;
            }
        }
        else {
            int grupo = ftCalcRecurso == 4 ? 1 : 0;
            ftQuoteAbrir(grupo);
            if ((novo & ORBIS_PAD_BUTTON_UP) && (ftQuoteTotal <= 0 || ftQuoteSel == 0)) { ftFocoAbas = true; novo &= ~ORBIS_PAD_BUTTON_UP; }
            if (ftQuoteTotal > 0) {
                if (novo & ORBIS_PAD_BUTTON_UP) { ftQuoteSel = (ftQuoteSel + ftQuoteTotal - 1) % ftQuoteTotal; ftQuoteAtualizar(ftQuoteSel); }
                if (novo & ORBIS_PAD_BUTTON_DOWN) { ftQuoteSel = (ftQuoteSel + 1) % ftQuoteTotal; ftQuoteAtualizar(ftQuoteSel); }
                if (novo & ORBIS_PAD_BUTTON_LEFT) {
                    ftQuotePeriodo = (ftQuotePeriodo + 3) % 4;
                    ftQuoteAtualizar(ftQuoteSel);
                }
                if (novo & ORBIS_PAD_BUTTON_RIGHT) {
                    ftQuotePeriodo = (ftQuotePeriodo + 1) % 4;
                    ftQuoteAtualizar(ftQuoteSel);
                }
                if (ftQuotePeriodo == 3 && (novo & ORBIS_PAD_BUTTON_R2)) {
                    ftQuoteInicioEpoch = 0;
                    ftQuoteFimEpoch = 0;
                    ftQuoteDias += 30; if (ftQuoteDias > 3650) ftQuoteDias = 3650;
                    ftQuoteAtualizar(ftQuoteSel);
                }
                if (ftQuotePeriodo == 3 && (novo & ORBIS_PAD_BUTTON_L2)) {
                    ftQuoteInicioEpoch = 0;
                    ftQuoteFimEpoch = 0;
                    ftQuoteDias -= 30; if (ftQuoteDias < 7) ftQuoteDias = 7;
                    ftQuoteAtualizar(ftQuoteSel);
                }
                if (novo & ORBIS_PAD_BUTTON_CROSS) {
                    if (ftQuotePeriodo == 3) ftQuoteAbrirCalendario(0);
                    else ftQuoteAtualizar(ftQuoteSel);
                }
                if (novo & ORBIS_PAD_BUTTON_SQUARE) {
                    ftQuoteMenu = FT_QMENU_COPIAR;
                    ftQuoteMenuSel = 0;
                }
                if (novo & ORBIS_PAD_BUTTON_TRIANGLE) {
                    ftQuoteMenu = FT_QMENU_OPCOES;
                    ftQuoteMenuSel = 0;
                }
            }
        }
        if (novo & ORBIS_PAD_BUTTON_CIRCLE) ftTela = FT_TELA_MENU;
        return false;
    }

    if (ftTela == FT_TELA_RELOGIO) {
        if (novo & ORBIS_PAD_BUTTON_L1) ftRelogioAba = (ftRelogioAba + 3) % 4;
        if (novo & ORBIS_PAD_BUTTON_R1) ftRelogioAba = (ftRelogioAba + 1) % 4;
        if (ftFocoAbas) {
            if (novo & ORBIS_PAD_BUTTON_RIGHT) ftRelogioAba = (ftRelogioAba + 1) % 4;
            if (novo & ORBIS_PAD_BUTTON_LEFT) ftRelogioAba = (ftRelogioAba + 3) % 4;
            if (novo & (ORBIS_PAD_BUTTON_DOWN | ORBIS_PAD_BUTTON_CROSS)) ftFocoAbas = false;
            if (novo & ORBIS_PAD_BUTTON_CIRCLE) { ftFocoAbas = false; ftTela = FT_TELA_MENU; }
            return false;
        }
        // Cima sobe para as abas (no timer, Cima muda o número; no alarme, só do primeiro da lista).
        if ((novo & ORBIS_PAD_BUTTON_UP) && (ftRelogioAba <= 1 || (ftRelogioAba == 3 && ftAlarmeSel <= 0))) { ftFocoAbas = true; return false; }
        if (novo & ORBIS_PAD_BUTTON_CIRCLE) ftTela = FT_TELA_MENU;
        if (ftRelogioAba == 0) {
            // so mostra
        }
        else if (ftRelogioAba == 1) {
            if (novo & ORBIS_PAD_BUTTON_CROSS) {
                if (ftCronoRodando) { ftCronoAcumulado = ftCronoTempo(); ftCronoRodando = false; }
                else { ftCronoInicio = ftSegundos(); ftCronoRodando = true; }
            }
            if (novo & ORBIS_PAD_BUTTON_SQUARE) {
                ftCronoRodando = false; ftCronoAcumulado = 0; ftCronoTotalVoltas = 0;
            }
            if (novo & ORBIS_PAD_BUTTON_TRIANGLE) {
                if (ftCronoTotalVoltas < 5) ftCronoVoltas[ftCronoTotalVoltas++] = ftCronoTempo();
            }
        }
        else if (ftRelogioAba == 2) {
            if (novo & ORBIS_PAD_BUTTON_LEFT) ftTimerCampo = (ftTimerCampo + 2) % 3;
            if (novo & ORBIS_PAD_BUTTON_RIGHT) ftTimerCampo = (ftTimerCampo + 1) % 3;
            if (novo & ORBIS_PAD_BUTTON_UP) {
                if (ftTimerCampo == 0) ftTimerH = (ftTimerH + 1) % 24;
                else if (ftTimerCampo == 1) ftTimerM = (ftTimerM + 1) % 60;
                else ftTimerS = (ftTimerS + 1) % 60;
                ftTimerConcluido = false;
            }
            if (novo & ORBIS_PAD_BUTTON_DOWN) {
                if (ftTimerCampo == 0) ftTimerH = (ftTimerH + 23) % 24;
                else if (ftTimerCampo == 1) ftTimerM = (ftTimerM + 59) % 60;
                else ftTimerS = (ftTimerS + 59) % 60;
                ftTimerConcluido = false;
            }
            if (novo & ORBIS_PAD_BUTTON_CROSS) {
                if (ftTimerRodando) {
                    ftTimerRestante = ftTimerFim - ftSegundos();
                    ftTimerRodando = false;
                }
                else {
                    double total = ftTimerRestante > 0.0 ? ftTimerRestante : ftTimerH * 3600.0 + ftTimerM * 60.0 + ftTimerS;
                    if (total <= 0.0) total = 60.0;
                    ftTimerRestante = total;
                    ftTimerFim = ftSegundos() + total;
                    ftTimerRodando = true;
                    ftTimerConcluido = false;
                }
            }
            if (novo & ORBIS_PAD_BUTTON_SQUARE) {
                ftTimerRodando = false;
                ftTimerRestante = 0.0;
                ftTimerConcluido = false;
            }
        }
        else {
            if (novo & ORBIS_PAD_BUTTON_UP) { ftAlarmeSel = (ftAlarmeSel + ftAlarmeTotal - 1) % (ftAlarmeTotal > 0 ? ftAlarmeTotal : 1); }
            if (novo & ORBIS_PAD_BUTTON_DOWN) { ftAlarmeSel = (ftAlarmeSel + 1) % (ftAlarmeTotal > 0 ? ftAlarmeTotal : 1); }
            if ((novo & ORBIS_PAD_BUTTON_CROSS) && ftAlarmeTotal > 0) {
                ftAlarmes[ftAlarmeSel].ligado = !ftAlarmes[ftAlarmeSel].ligado;
                ftAlarmesSalvar();
            }
            if (novo & ORBIS_PAD_BUTTON_SQUARE) {
                if (ftAlarmeTotal < FT_MAX_ALARMES) {
                    ftAlarmes[ftAlarmeTotal].hora = ftTimerH;
                    ftAlarmes[ftAlarmeTotal].minuto = ftTimerM;
                    ftAlarmes[ftAlarmeTotal].ligado = true;
                    ftAlarmeTotal++;
                    ftAlarmeSel = ftAlarmeTotal - 1;
                    ftAlarmesSalvar();
                    ftAviso("Alarme criado com a hora do timer.");
                }
            }
            if ((novo & ORBIS_PAD_BUTTON_TRIANGLE) && ftAlarmeTotal > 0) {
                for (int i = ftAlarmeSel; i < ftAlarmeTotal - 1; i++) ftAlarmes[i] = ftAlarmes[i + 1];
                ftAlarmeTotal--;
                if (ftAlarmeSel >= ftAlarmeTotal) ftAlarmeSel = ftAlarmeTotal - 1;
                if (ftAlarmeSel < 0) ftAlarmeSel = 0;
                ftAlarmesSalvar();
            }
        }
        return false;
    }

    if (ftTela == FT_TELA_GRAVADOR) {
        ftGravControles(novo);
        return false;
    }

    if (ftTela == FT_TELA_AFINADOR) {
        if (novo & ORBIS_PAD_BUTTON_CROSS) {
            if (ftAfinRodando) ftAfinPararThread();
            else ftAfinIniciar();
        }
        if (novo & ORBIS_PAD_BUTTON_SQUARE) {
            ftAfinModo = (ftAfinModo + 1) % 2;
            ftAfinMostrar = 0.0f;
        }
        if (novo & ORBIS_PAD_BUTTON_CIRCLE) {
            ftAfinPararThread();
            ftTela = FT_TELA_MENU;
        }
        return false;
    }

    if (ftTela == FT_TELA_CONTATOS) {
        if (ctControles(botoes, novo)) ftTela = FT_TELA_MENU;
        return false;
    }

    if (ftTela == FT_TELA_AGENDA) {
        if (agControles(botoes, novo)) ftTela = FT_TELA_MENU;
        return false;
    }

    if (ftTela == FT_TELA_CAIXA) {
        if (novo & ORBIS_PAD_BUTTON_CIRCLE) {
            if (ftMsgDetalhe) ftMsgDetalhe = false;
            else ftTela = FT_TELA_MENU;
            return false;
        }
        if (novo & ORBIS_PAD_BUTTON_CROSS) {
            if (ftMsgTotal > 0) ftMsgDetalhe = !ftMsgDetalhe;
            return false;
        }
        if (novo & ORBIS_PAD_BUTTON_UP) ftMsgSel = (ftMsgSel + ftMsgTotal - 1) % (ftMsgTotal > 0 ? ftMsgTotal : 1);
        if (novo & ORBIS_PAD_BUTTON_DOWN) ftMsgSel = (ftMsgSel + 1) % (ftMsgTotal > 0 ? ftMsgTotal : 1);
        if (novo & ORBIS_PAD_BUTTON_SQUARE) ftImeAbrir(FT_IME_MSG_DE, "De quem e a mensagem", "", 60);
        if ((novo & ORBIS_PAD_BUTTON_TRIANGLE) && ftMsgTotal > 0) {
            for (int i = ftMsgSel; i < ftMsgTotal - 1; i++) ftMsgs[i] = ftMsgs[i + 1];
            ftMsgTotal--;
            if (ftMsgSel >= ftMsgTotal) ftMsgSel = ftMsgTotal - 1;
            if (ftMsgSel < 0) ftMsgSel = 0;
            ftMsgsSalvar();
        }
        return false;
    }

    if (ftTela == FT_TELA_TERMINAL) {
        if (novo & ORBIS_PAD_BUTTON_CIRCLE) { ftTela = FT_TELA_MENU; return false; }
        if (novo & ORBIS_PAD_BUTTON_CROSS) ftImeAbrir(FT_IME_TERMINAL, "Comando do Hyper Neiva", "", 200);
        if (novo & ORBIS_PAD_BUTTON_UP) { ftTermScroll += 3; if (ftTermScroll > ftTermTotal) ftTermScroll = ftTermTotal; }
        if (novo & ORBIS_PAD_BUTTON_DOWN) { ftTermScroll -= 3; if (ftTermScroll < 0) ftTermScroll = 0; }
        return false;
    }

    if (ftTela == FT_TELA_QR) {
        if (novo & ORBIS_PAD_BUTTON_CIRCLE) { ftFocoAbas = false; ftTela = FT_TELA_MENU; return false; }
        if (novo & ORBIS_PAD_BUTTON_L1) ftQrAba = (ftQrAba + 3) % 4;
        if (novo & ORBIS_PAD_BUTTON_R1) ftQrAba = (ftQrAba + 1) % 4;
        if (ftFocoAbas) {
            if (novo & ORBIS_PAD_BUTTON_RIGHT) ftQrAba = (ftQrAba + 1) % 4;
            if (novo & ORBIS_PAD_BUTTON_LEFT) ftQrAba = (ftQrAba + 3) % 4;
            if (novo & (ORBIS_PAD_BUTTON_DOWN | ORBIS_PAD_BUTTON_CROSS)) ftFocoAbas = false;
            return false;
        }
        if (novo & ORBIS_PAD_BUTTON_UP) { ftFocoAbas = true; return false; }
        if (ftQrAba == 0 || ftQrAba == 2) {
            if (novo & ORBIS_PAD_BUTTON_CROSS) ftImeAbrir(FT_IME_QR_TEXTO, ftQrAba == 2 ? "Numeros do codigo de barras" : "Texto ou link do QR", ftQrTexto, 105);
        }
        else if (ftQrAba == 1) {
            if (novo & ORBIS_PAD_BUTTON_LEFT) ftQrCampo = (ftQrCampo + 1) % 2;
            if (novo & ORBIS_PAD_BUTTON_RIGHT) ftQrCampo = (ftQrCampo + 1) % 2;
            if (novo & ORBIS_PAD_BUTTON_CROSS) {
                if (ftQrCampo == 0) ftImeAbrir(FT_IME_QR_FONE, "Telefone do WhatsApp", ftQrFone, 30);
                else ftImeAbrir(FT_IME_QR_MSG, "Mensagem do WhatsApp", ftQrMsg, 140);
            }
        }
        return false;
    }

    return false;
}

// ---------------------------------------------------------------- render
static void ftRender(uint32_t* p) {
    if (!p) return;
    ftTelaPixels = p;
    ftRelogioAtualizar();
    switch (ftTela) {
        case FT_TELA_MENU: ftDesenharMenu(p); break;
        case FT_TELA_CALC: ftDesenharCalc(p); break;
        case FT_TELA_RELOGIO: ftDesenharRelogio(p); break;
        case FT_TELA_GRAVADOR: ftDesenharGravador(p); break;
        case FT_TELA_AFINADOR: ftDesenharAfinador(p); break;
        case FT_TELA_CONTATOS: ctDesenhar(p); break;
        case FT_TELA_AGENDA: agDesenhar(p); break;
        case FT_TELA_CAIXA: ftDesenharCaixa(p); break;
        case FT_TELA_TERMINAL: ftDesenharTerminal(p); break;
        case FT_TELA_QR: ftDesenharQr(p); break;
        default: ftDesenharMenu(p); break;
    }
}

static void ftAbrir(void) {
    ftTela = FT_TELA_MENU;
    ftSel = 0;
    ftOff = 0;
    ftImeAberto = false;
    ftImeModo = FT_IME_NENHUM;
    ftMkdirs(FT_NOTAS);
    ftMkdirs(FT_GRAVACOES);
    ftMkdirs(FT_BAIXADO);
    menuAtual = MENU_FERRAMENTAS;
    ftLog("FERRAMENTAS ABERTAS");
}

static void ftAoVoltar(void) {
    ftAfinPararThread();
    ftTela = FT_TELA_MENU;
}

// ---------------------------------------------------------------- toque nas telas das Ferramentas
// Alvos de toque registrados pelas telas em pé (painel 10 em diante; menu_grafico_layout.cpp chama aqui).
// Devolve o botão a apertar: 0 nada, 1 X, 2 Bolinha, 3 Triângulo, 4 Quadrado, 5 Cima, 6 Baixo.
static const char* ftRtTermCmds[] = { "", "help", "dir", "date", "ver", "cls" };   // atalhos do terminal em pé
int hnToqueAlvoExtra(int painel, int indice) {
    switch (painel) {
        case 10: ftSel = indice; return 1;                                               // menu das Ferramentas
        case 11: ftCalcBotao = indice; ftFocoAbas = false; return 1;                     // tecla da calculadora
        case 12: {                                                                       // aba da calculadora
            for (int k = 0; k < 5 && ftCalcRecurso != indice; k++) ftCalcTrocarRecurso(indice > ftCalcRecurso ? 1 : -1);
            ftFocoAbas = false; return 0;
        }
        case 13: ftRelogioAba = indice; ftFocoAbas = false; return 0;                    // aba do relógio
        case 14: if (!ftGravRodando && ftCapEstado == 0) { ftGravModo = indice; ftCapMsg[0] = 0; } ftGravFoco = 0; return 0;
        case 15: ftGravFoco = 0; ftGravIcone = false; return indice == 0 ? 1 : 4;         // gravar/pausar ou parar
        case 16: ftGravFoco = 1; ftGravIcone = false; ftGravSel = indice; return 1;       // abrir/tocar o arquivo
        case 17: ftGravFoco = 1; ftGravSel = indice; ftGravEnviarAberto = true; ftGravEnviarSel = 0; return 0;
        case 18: ftGravEnviarSel = indice; return 1;                                      // linha do menu do arquivo
        case 19: return indice == 0 ? 1 : indice == 1 ? 4 : 3;                           // cronômetro/timer/alarme
        case 20: ftTimerCampo = indice / 2; return indice % 2 == 0 ? 5 : 6;              // timer: + e -
        case 21: ftAlarmeSel = indice; return 1;                                         // alarme: liga/desliga
        // Códigos: 1 X, 2 Bolinha, 3 Triângulo, 4 Quadrado, 5 Cima, 6 Baixo, 7 Esquerda, 8 Direita, 9 L1, 10 R1, 11 L2, 12 R2.
        case 22: return indice;                                                          // botão direto
        case 23: ftAfinModo = indice; ftAfinMostrar = 0.0f; return 0;                    // afinador: modo
        case 24: ftMsgSel = indice; ftMsgDetalhe = true; return 0;                       // caixa: abrir mensagem
        case 25:                                                                         // caixa: nova, apagar, voltar
            if (indice == 0) return 4;
            ftMsgDetalhe = false;
            return indice == 1 ? 3 : 0;
        case 26:                                                                         // terminal
            if (indice <= 0) return 1;
            if (indice < (int)(sizeof(ftRtTermCmds) / sizeof(ftRtTermCmds[0]))) ftTermCmd(ftRtTermCmds[indice]);
            return 0;
        case 27: ftQrAba = indice; ftFocoAbas = false; return 0;                         // QR: aba
        case 28: ftFocoAbas = false; if (indice >= 1) ftQrCampo = indice - 1; return 1;  // QR: campo de texto
        case 29: if (ctMenuAberto || ctGer || ctVista != CT_VISTA_LISTA) return 0; ctSel = indice; return 1;
        case 31: ctMenuSel = indice; return 1;                                           // contatos: menu
        case 32: ctCampoSel = indice; return 1;                                          // contatos: linha do formulário
        case 33: ctGerSel = indice; return 1;                                            // contatos: tags/campos
        case 34: ctCampoSel = indice; return 3;                                          // contatos: limpar o campo
        case 35:                                                                         // agenda: dia do calendário
            if (agFoco == AG_FOCO_FORM || agMenuAberto) return 0;
            if (agFoco == AG_FOCO_CAL && indice == agSelDia) return 1;
            agSelDia = indice; agFoco = AG_FOCO_CAL; agListaSel = 0; return 0;
        case 36: agFoco = AG_FOCO_LISTA; agListaSel = indice; return 1;                 // agenda: evento do dia
        case 37: agMenuSel = indice; return 1;                                           // agenda: menu
        case 38: case 39: case 40: case 41: case 51: {                                   // agenda: formulário
            int campos[20]; int n = agCampos(campos);
            int i = painel == 38 || painel == 51 ? indice : indice / 8, k = painel == 38 || painel == 51 ? 0 : indice % 8;
            if (i < 0 || i >= n) return 0;
            agCampo = i; agSub = k;
            int c = campos[i];
            bool temSub = agSubTotal(c) > 0 && c != AGF_NOTIF;
            if (painel == 51) return 3;
            if (painel == 38) return temSub || c == AGF_NOTIF || c == AGF_REP || c == AGF_COR || c == AGF_TIPO ? 0 : 1;
            if (painel == 39) return c == AGF_NOTIF ? 1 : 0;
            if (painel == 40) return temSub ? 1 : 8;
            return temSub ? 4 : 7;
        }
        case 42: agForm.cor = indice; return 0;                                          // agenda: cor
        case 43: agForm.tipo = indice; return 0;                                         // agenda: evento ou tarefa
        case 44: ftCalcCampo = indice; ftFocoAbas = false; return 1;                     // calculadora: campo
        case 45: ftCalcListaSel = indice; return 1;                                      // calculadora: unidade
        case 47: ftQuoteSel = indice; ftFocoAbas = false; ftQuoteAtualizar(indice); return 0;   // cotação
        case 48: ftQuotePeriodo = indice; ftQuoteAtualizar(ftQuoteSel); return 0;        // cotação: período
        case 49: ftQuoteMenuSel = indice; return 1;                                      // cotação: menu
        case 50:                                                                         // agenda: menu e hoje
            agFoco = AG_FOCO_CAL; agListaSel = 0;
            if (indice == 1) { agMenuAberto = true; agMenuSel = 0; }
            else agIrParaHoje();
            return 0;
        default: return 0;
    }
}

#ifdef HN_ANDROID
// ---------------------------------------------------------------- celular em pé (menu_retrato.h)
extern void hnRtIniciar(int W, int H);
extern int hnRtE(float v);
extern void hnRtRet(uint32_t* p, int x, int y, int w, int h, uint32_t cor, int raio);
extern void hnRtTexto(uint32_t* p, const char* t, int tam, int x, int y, int maxW, uint32_t cor, bool centro);
extern void hnRtLinha(uint32_t* p, float x0, float y0, float x1, float y1, int esp, uint32_t cor);
extern void hnRtEscurecer(uint32_t* p);
extern int hnRtCabecalho(uint32_t* p, const char* titulo, const char* sub);
extern int hnRtRodape(uint32_t* p, const char* esq, const char* dir);
extern void hnRtAviso(uint32_t* p, int y);
extern void hnAlvoRegistrar(int x, int y, int w, int h, int indice, int painel);
extern int frameContadorGlobal;
extern int medirLarguraTexto(const char* texto, int tam);
extern int remotoQrLado(const char* texto);
#define RT_CARTAO 0xFF1C232Cu
#define RT_SELEC 0xFF2F6FEDu
#define RT_CINZA 0xFF9AA4B2u
#define RT_BRANCO 0xFFF2F5F8u
#define RT_BOTAO 0xFF232B36u

// Telas que já têm a versão em pé.
// O teclado do Android é uma janela por cima, então a tela continua em pé com ele aberto.
// Ficam deitados só o calendário do período das cotações e o print da tela das cotações.
bool ferramentasSuportaRetrato() {
    switch (ftTela) {
        case FT_TELA_MENU: case FT_TELA_GRAVADOR: case FT_TELA_RELOGIO: case FT_TELA_AFINADOR: case FT_TELA_CONTATOS:
        case FT_TELA_AGENDA: case FT_TELA_CAIXA: case FT_TELA_TERMINAL: case FT_TELA_QR: return true;
        case FT_TELA_CALC: return !(ftCalcRecurso >= 3 && (ftQuoteCalAberto || ftQuotePrintPendente));
        default: return false;
    }
}

// Botão grande arredondado com texto no meio, registrado para toque.
static void ftRtBotao(uint32_t* p, int x, int y, int w, int h, const char* texto, uint32_t cor, int painel, int indice, int tam = 0) {
    hnRtRet(p, x, y, w, h, cor, hnRtE(24));
    if (!tam) tam = hnRtE(40);
    hnRtTexto(p, texto, tam, x, y + (h - tam) / 2 - hnRtE(4), w, RT_BRANCO, true);
    hnAlvoRegistrar(x, y, w, h, indice, painel);
}
// Fileira de abas (chips); a ativa em azul.
static int ftRtAbas(uint32_t* p, int W, int y, const char* const* nomes, int n, int ativa, int painel) {
    int mx = hnRtE(28), gap = hnRtE(12), h = hnRtE(86);
    int w = (W - 2 * mx - (n - 1) * gap) / n;
    int tam = n > 4 ? hnRtE(26) : hnRtE(32);
    for (int i = 0; i < n; i++) ftRtBotao(p, mx + i * (w + gap), y, w, h, nomes[i], i == ativa ? RT_SELEC : RT_BOTAO, painel, i, tam);
    return y + h + hnRtE(24);
}

static void ftRtMenu(uint32_t* p, int W, int H) {
    static const char* nomes[FT_TOTAL] = { "Calculadora", "Bloco de notas", "Relógio", "Gravador", "Afinador", "Contatos",
                                           "Caixa de entrada", "Terminal", "IA / Gemini", "QR e códigos", "Previsão do tempo", "Agenda" };
    static const char* descr[FT_TOTAL] = { "Científica, conversões, cotações e ações", "Editar e salvar texto", "Hora, cronômetro, timer e alarme",
                                           "Áudio, câmera, foto, tela e print", "Afine violão e instrumentos", "Tags, campos e ordem",
                                           "Mensagens recebidas", "Comandos do Hyper Neiva", "Perguntas, voz e imagens",
                                           "QR, WhatsApp e barras", "Abrir a previsão do tempo", "Eventos, tarefas e lembretes" };
    int hh = hnRtCabecalho(p, "Ferramentas", NULL);
    int fy = hnRtRodape(p, NULL, "Voltar");
    int topo = hh + hnRtE(20), ih = hnRtE(160), gap = hnRtE(14), mx = hnRtE(28);
    int vis = (fy - hnRtE(16) - topo + gap) / (ih + gap); if (vis < 1) vis = 1;
    static int off = 0;
    if (ftSel < off) off = ftSel;
    if (ftSel >= off + vis) off = ftSel - vis + 1;
    if (off > FT_TOTAL - vis) off = FT_TOTAL - vis;
    if (off < 0) off = 0;
    for (int k = 0; k < vis && off + k < FT_TOTAL; k++) {
        int i = off + k, y = topo + k * (ih + gap);
        bool s = i == ftSel;
        hnRtRet(p, mx, y, W - 2 * mx, ih, s ? RT_SELEC : RT_CARTAO, hnRtE(26));
        hnRtTexto(p, nomes[i], hnRtE(46), mx + hnRtE(36), y + hnRtE(28), W - 2 * mx - hnRtE(110), RT_BRANCO, false);
        hnRtTexto(p, descr[i], hnRtE(30), mx + hnRtE(36), y + hnRtE(96), W - 2 * mx - hnRtE(110), s ? 0xFFDDE6FFu : RT_CINZA, false);
        float cx = W - mx - hnRtE(46), cy = y + ih / 2.0f, t = hnRtE(16);
        hnRtLinha(p, cx - t * 0.5f, cy - t, cx + t * 0.5f, cy, hnRtE(7), s ? RT_BRANCO : RT_CINZA);
        hnRtLinha(p, cx + t * 0.5f, cy, cx - t * 0.5f, cy + t, hnRtE(7), s ? RT_BRANCO : RT_CINZA);
        hnAlvoRegistrar(mx, y, W - 2 * mx, ih, i, 10);
    }
    hnRtAviso(p, fy);
}

static void ftRtGravador(uint32_t* p, int W, int H) {
    if (ftSegundos() - ftGravListadoEm > 1.0) ftGravListar();
    int hh = hnRtCabecalho(p, "Gravador", NULL);
    int fy = hnRtRodape(p, NULL, "Voltar");
    int mx = hnRtE(28), gap = hnRtE(14), y = hh + hnRtE(20);
    bool audio = ftGravModo == 0;
    bool gravando = audio ? ftGravRodando : ftGravCapturando();
    bool pausado = audio ? ftGravPausado : ftCapEstado == 2;
    bool ocupado = ftGravRodando || ftGravCapturando();
    // Modos: 2 fileiras de 3.
    static const char* modos[FT_GRAV_MODOS] = { "Áudio", "Câmera", "Foto", "Tela", "Print", "Tela+câmera" };
    int cw = (W - 2 * mx - 2 * gap) / 3, ch = hnRtE(92);
    for (int i = 0; i < FT_GRAV_MODOS; i++) {
        int x = mx + (i % 3) * (cw + gap), yy = y + (i / 3) * (ch + gap);
        uint32_t cor = i == ftGravModo ? RT_SELEC : ocupado ? 0xFF1A2028u : RT_BOTAO;
        ftRtBotao(p, x, yy, cw, ch, modos[i], cor, 14, i, hnRtE(32));
    }
    y += 2 * (ch + gap) + hnRtE(10);
    // Estado e tempo
    const char* estado = gravando ? (!audio && ftCapEstado == 3 ? "AGUARDANDO" : pausado ? "PAUSADO" : "GRAVANDO") : (audio && ftGravErro ? "ERRO" : "PRONTO");
    uint32_t corEstado = gravando ? (pausado || ftCapEstado == 3 ? FT_COR_AMARELO : FT_COR_VERMELHO) : (audio && ftGravErro ? FT_COR_VERMELHO : FT_COR_VERDE);
    hnRtTexto(p, estado, hnRtE(38), mx, y, W - 2 * mx, corEstado, false);
    if (ftGravModo != 2 && ftGravModo != 4) {
        char tempo[32]; ftHorario(audio ? ftGravSegundos : ftCapSegundos(), tempo, sizeof(tempo), false);
        hnRtTexto(p, tempo, hnRtE(72), mx, y + hnRtE(48), W - 2 * mx, RT_BRANCO, true);
        y += hnRtE(140);
    }
    else y += hnRtE(60);
    // Prévia da câmera
    if (ftGravModo == 1 || ftGravModo == 2 || ftGravModo == 5) {
        int pw = W - 2 * mx, ph = pw * 9 / 16;
        if (ph > (fy - y) / 2) { ph = (fy - y) / 2; pw = ph * 16 / 9; }
        int px = (W - pw) / 2;
        hnRtRet(p, px, y, pw, ph, 0xFF000000u, 0);
        if (!hnPlatTemCamera()) hnRtTexto(p, "Nenhuma câmera neste aparelho", hnRtE(32), px, y + ph / 2 - hnRtE(20), pw, RT_CINZA, true);
        ftRtPrevia[0] = px; ftRtPrevia[1] = y; ftRtPrevia[2] = pw; ftRtPrevia[3] = ph; ftRtPreviaQuadro = frameContadorGlobal;
        y += ph + hnRtE(18);
    }
    // Botões de ação
    bool aguardando = !audio && ftCapEstado == 3;
    const char* xAcao = aguardando ? "Confirme na janela do sistema" : ftGravModo == 2 ? "Tirar foto" : ftGravModo == 4 ? "Tirar print" :
                        gravando ? (pausado ? "Continuar" : "Pausar") : "Gravar";
    bool comParar = gravando && !aguardando && ftGravModo != 2 && ftGravModo != 4;
    int bh = hnRtE(116);
    if (comParar) {
        int bw = (W - 2 * mx - gap) / 2;
        ftRtBotao(p, mx, y, bw, bh, xAcao, RT_SELEC, 15, 0);
        ftRtBotao(p, mx + bw + gap, y, bw, bh, "Parar e salvar", 0xFF7A2E3Au, 15, 1);
    }
    else ftRtBotao(p, mx, y, W - 2 * mx, bh, xAcao, gravando ? RT_SELEC : 0xFFB3283Bu, 15, 0);
    y += bh + hnRtE(14);
    const char* aviso = !audio && ftCapMsg[0] ? ftCapMsg : hnEnvioAviso[0] ? hnEnvioAviso : NULL;
    if (audio && ftGravErro) aviso = "Microfone não encontrado.";
    if (aviso) { hnRtTexto(p, aviso, hnRtE(28), mx, y, W - 2 * mx, FT_COR_AMARELO, false); y += hnRtE(44); }
    // Arquivos
    char titulo[48]; snprintf(titulo, sizeof(titulo), "Arquivos (%d)", ftGravN);
    hnRtTexto(p, titulo, hnRtE(36), mx, y, W - 2 * mx, RT_CINZA, false);
    y += hnRtE(56);
    int ih = hnRtE(120), vis = (fy - hnRtE(10) - y + gap) / (ih + gap);
    static int off = 0;
    if (ftGravSel < off) off = ftGravSel;
    if (vis > 0 && ftGravSel >= off + vis) off = ftGravSel - vis + 1;
    if (off > ftGravN - vis) off = ftGravN - vis;
    if (off < 0) off = 0;
    if (ftGravN == 0) hnRtTexto(p, "Nada gravado ainda.", hnRtE(32), mx, y + hnRtE(10), W - 2 * mx, RT_CINZA, false);
    for (int k = 0; k < vis && off + k < ftGravN; k++) {
        int i = off + k, yy = y + k * (ih + gap);
        bool s = ftGravFoco == 1 && i == ftGravSel;
        char c[300]; ftGravCaminho(i, c, sizeof(c));
        bool tocando = ftGravEstaTocando(c);
        hnRtRet(p, mx, yy, W - 2 * mx, ih, s ? RT_SELEC : RT_CARTAO, hnRtE(22));
        char rot[64]; ftGravRotulo(ftGravNomes[i], rot, sizeof(rot));
        hnRtTexto(p, rot, hnRtE(36), mx + hnRtE(28), yy + hnRtE(18), W - 2 * mx - hnRtE(170), RT_BRANCO, false);
        char info[64];
        long seg = ftGravTam[i] > 44 ? (ftGravTam[i] - 44) / 32000 : 0;
        if (ftGravExt(ftGravNomes[i], ".wav")) snprintf(info, sizeof(info), "%ld:%02ld   %.1f MB%s", seg / 60, seg % 60, ftGravTam[i] / 1048576.0, tocando ? "   tocando" : "");
        else snprintf(info, sizeof(info), "%.1f MB", ftGravTam[i] / 1048576.0);
        hnRtTexto(p, info, hnRtE(28), mx + hnRtE(28), yy + hnRtE(70), W - 2 * mx - hnRtE(170), tocando ? FT_COR_VERDE : RT_CINZA, false);
        hnAlvoRegistrar(mx, yy, W - 2 * mx - hnRtE(130), ih, i, 16);
        int bx = W - mx - hnRtE(120);   // botão de opções (três pontos)
        hnRtRet(p, bx, yy + hnRtE(14), hnRtE(104), ih - hnRtE(28), RT_BOTAO, hnRtE(18));
        for (int d = -1; d <= 1; d++) hnRtRet(p, bx + hnRtE(44), yy + ih / 2 - hnRtE(6) + d * hnRtE(22), hnRtE(14), hnRtE(14), RT_BRANCO, hnRtE(7));
        hnAlvoRegistrar(bx, yy, W - mx - bx, ih, i, 17);
    }
    hnRtAviso(p, fy);
    // Menu do arquivo, vindo de baixo
    if (ftGravEnviarAberto && ftGravSel < ftGravN) {
        hnRtEscurecer(p);
        hnAlvoRegistrar(0, 0, W, H, 0, 3);
        char c[300]; ftGravCaminho(ftGravSel, c, sizeof(c));
        const char* ops[FT_GRAV_OPCOES] = { !ftGravExt(c, ".wav") ? "Abrir" : ftGravEstaTocando(c) ? "Parar" : "Tocar", "Enviar para o Telegram",
                                           "Enviar para o Dropbox", "Enviar para o Google Drive", "Apagar", "Cancelar" };
        int lh = hnRtE(118), sh = hnRtE(140) + FT_GRAV_OPCOES * lh, sy = H - sh;
        hnRtRet(p, 0, sy, W, sh + hnRtE(30), 0xFF1A2029u, hnRtE(30));
        char rot[64]; ftGravRotulo(ftGravNomes[ftGravSel], rot, sizeof(rot));
        hnRtTexto(p, rot, hnRtE(40), mx + hnRtE(10), sy + hnRtE(40), W - 2 * mx, RT_BRANCO, false);
        hnAlvoRegistrar(0, sy, W, sh, 0, 5);
        for (int i = 0; i < FT_GRAV_OPCOES; i++) {
            int yy = sy + hnRtE(118) + i * lh;
            bool s = i == ftGravEnviarSel;
            hnRtRet(p, mx, yy, W - 2 * mx, lh - hnRtE(12), s ? RT_SELEC : RT_CARTAO, hnRtE(22));
            hnRtTexto(p, ops[i], hnRtE(38), mx + hnRtE(34), yy + hnRtE(32), W - 2 * mx - hnRtE(68), i == 4 ? 0xFFFF7A7Au : RT_BRANCO, false);
            hnAlvoRegistrar(mx, yy, W - 2 * mx, lh - hnRtE(12), i, 18);
        }
    }
}

static void ftRtRelogio(uint32_t* p, int W, int H) {
    ftRelogioAtualizar();
    int hh = hnRtCabecalho(p, "Relógio", NULL);
    int fy = hnRtRodape(p, NULL, "Voltar");
    int mx = hnRtE(28), gap = hnRtE(14);
    static const char* abas[4] = { "Relógio", "Cronômetro", "Timer", "Alarme" };
    int y = ftRtAbas(p, W, hh + hnRtE(20), abas, 4, ftRelogioAba, 13);
    struct tm t; ftDataHora(&t);
    int bh = hnRtE(116);
    if (ftRelogioAba == 0) {
        char hora[32], data[64];
        snprintf(hora, sizeof(hora), "%02d:%02d:%02d", t.tm_hour, t.tm_min, t.tm_sec);
        static const char* dias[] = { "Domingo", "Segunda", "Terça", "Quarta", "Quinta", "Sexta", "Sábado" };
        snprintf(data, sizeof(data), "%s, %02d/%02d/%04d", dias[t.tm_wday], t.tm_mday, t.tm_mon + 1, t.tm_year + 1900);
        hnRtTexto(p, hora, hnRtE(150), 0, y + hnRtE(40), W, RT_BRANCO, true);
        hnRtTexto(p, data, hnRtE(40), 0, y + hnRtE(230), W, RT_CINZA, true);
        ftDesenharCalendario(p, &t, (W - 7 * 52) / 2, y + hnRtE(330));
    }
    else if (ftRelogioAba == 1) {
        char tempo[48]; ftHorario(ftCronoTempo(), tempo, sizeof(tempo), true);
        hnRtTexto(p, tempo, hnRtE(120), 0, y + hnRtE(40), W, ftCronoRodando ? FT_COR_VERDE : RT_BRANCO, true);
        y += hnRtE(220);
        int bw = (W - 2 * mx - 2 * gap) / 3;
        ftRtBotao(p, mx, y, bw, bh, ftCronoRodando ? "Parar" : "Iniciar", RT_SELEC, 19, 0);
        ftRtBotao(p, mx + bw + gap, y, bw, bh, "Volta", RT_BOTAO, 19, 2);
        ftRtBotao(p, mx + 2 * (bw + gap), y, bw, bh, "Zerar", RT_BOTAO, 19, 1);
        y += bh + hnRtE(30);
        for (int i = 0; i < ftCronoTotalVoltas; i++) {
            char linha[64], texto[96]; ftHorario(ftCronoVoltas[i], linha, sizeof(linha), true);
            snprintf(texto, sizeof(texto), "Volta %d     %s", i + 1, linha);
            hnRtTexto(p, texto, hnRtE(40), mx + hnRtE(20), y + i * hnRtE(64), W - 2 * mx, RT_BRANCO, false);
        }
    }
    else if (ftRelogioAba == 2) {
        char tempo[48];
        double total = ftTimerH * 3600.0 + ftTimerM * 60.0 + ftTimerS;
        ftHorario(ftTimerRodando || ftTimerRestante > 0.0 ? ftTimerRestante : total, tempo, sizeof(tempo), true);
        hnRtTexto(p, tempo, hnRtE(110), 0, y + hnRtE(30), W, ftTimerRodando ? FT_COR_AMARELO : RT_BRANCO, true);
        hnRtTexto(p, ftTimerConcluido ? "Tempo esgotado!" : ftTimerRodando ? "Contando" : "Pronto", hnRtE(36), 0, y + hnRtE(170), W,
                  ftTimerConcluido ? FT_COR_VERMELHO : RT_CINZA, true);
        y += hnRtE(240);
        // Horas, minutos e segundos, cada um com + em cima e - embaixo.
        int cw = (W - 2 * mx - 2 * gap) / 3;
        int vals[3] = { ftTimerH, ftTimerM, ftTimerS };
        static const char* rot[3] = { "horas", "min", "seg" };
        for (int c = 0; c < 3; c++) {
            int x = mx + c * (cw + gap);
            ftRtBotao(p, x, y, cw, hnRtE(96), "+", RT_BOTAO, 20, c * 2, hnRtE(56));
            char v[8]; snprintf(v, sizeof(v), "%02d", vals[c]);
            hnRtRet(p, x, y + hnRtE(108), cw, hnRtE(130), c == ftTimerCampo ? 0xFF1E3550u : RT_CARTAO, hnRtE(20));
            hnRtTexto(p, v, hnRtE(80), x, y + hnRtE(122), cw, RT_BRANCO, true);
            hnRtTexto(p, rot[c], hnRtE(26), x, y + hnRtE(206), cw, RT_CINZA, true);
            ftRtBotao(p, x, y + hnRtE(250), cw, hnRtE(96), "-", RT_BOTAO, 20, c * 2 + 1, hnRtE(56));
        }
        y += hnRtE(370);
        int bw = (W - 2 * mx - gap) / 2;
        ftRtBotao(p, mx, y, bw, bh, ftTimerRodando ? "Pausar" : "Iniciar", RT_SELEC, 19, 0);
        ftRtBotao(p, mx + bw + gap, y, bw, bh, "Zerar", RT_BOTAO, 19, 1);
    }
    else {
        int ih = hnRtE(130);
        int vis = (fy - bh - hnRtE(50) - y) / (ih + gap); if (vis < 1) vis = 1;
        static int off = 0;
        if (ftAlarmeSel < off) off = ftAlarmeSel;
        if (ftAlarmeSel >= off + vis) off = ftAlarmeSel - vis + 1;
        if (off < 0) off = 0;
        for (int k = 0; k < vis && off + k < ftAlarmeTotal; k++) {
            int i = off + k, yy = y + k * (ih + gap);
            bool s = i == ftAlarmeSel;
            hnRtRet(p, mx, yy, W - 2 * mx, ih, s ? 0xFF1E3550u : RT_CARTAO, hnRtE(24));
            char h[16]; snprintf(h, sizeof(h), "%02d:%02d", ftAlarmes[i].hora, ftAlarmes[i].minuto);
            hnRtTexto(p, h, hnRtE(64), mx + hnRtE(34), yy + hnRtE(28), W / 2, ftAlarmes[i].ligado ? RT_BRANCO : RT_CINZA, false);
            // chave liga/desliga
            int sw = hnRtE(130), sx = W - mx - sw - hnRtE(30), sy = yy + (ih - hnRtE(64)) / 2;
            hnRtRet(p, sx, sy, sw, hnRtE(64), ftAlarmes[i].ligado ? FT_COR_VERDE : 0xFF3A4452u, hnRtE(32));
            hnRtRet(p, ftAlarmes[i].ligado ? sx + sw - hnRtE(60) : sx + hnRtE(4), sy + hnRtE(4), hnRtE(56), hnRtE(56), RT_BRANCO, hnRtE(28));
            hnAlvoRegistrar(mx, yy, W - 2 * mx, ih, i, 21);
        }
        int by = fy - bh - hnRtE(24), bw = (W - 2 * mx - gap) / 2;
        ftRtBotao(p, mx, by, bw, bh, "Novo (hora do timer)", RT_BOTAO, 19, 1, hnRtE(32));
        ftRtBotao(p, mx + bw + gap, by, bw, bh, "Apagar", 0xFF7A2E3Au, 19, 2);
    }
    if (ftAlarmeFlash > 0.0f) {
        hnRtRet(p, 0, hh, W, hnRtE(90), 0xFFB3283Bu, 0);
        hnRtTexto(p, "Alarme tocando", hnRtE(40), 0, hh + hnRtE(22), W, RT_BRANCO, true);
    }
    hnRtAviso(p, fy);
}

// ---------------------------------------------------------------- peças comuns das telas em pé
// Quebra o texto em linhas que cabem em maxW (sem cortar letra acentuada). Devolve quantas linhas.
static int ftRtQuebrar(const char* t, int tam, int maxW, char saida[][160], int maxLinhas) {
    int total = 0;
    const char* s = t ? t : "";
    while (*s && total < maxLinhas) {
        while (*s == ' ') s++;
        if (!*s) break;
        char buf[160]; int n = 0, ultimoEspaco = -1;
        const char* q = s;
        while (*q && *q != '\n' && n < 150) {
            int ini = n;
            buf[n++] = *q++;
            while (*q && (*q & 0xC0) == 0x80 && n < 158) buf[n++] = *q++;   // resto da letra UTF-8
            buf[n] = 0;
            if (ini > 0 && medirLarguraTexto(buf, tam) > maxW) { n = ini; q = s + ini; break; }
            if (buf[ini] == ' ') ultimoEspaco = ini;
        }
        buf[n] = 0;
        if (*q && *q != '\n' && ultimoEspaco > 0) { buf[ultimoEspaco] = 0; q = s + ultimoEspaco + 1; }
        snprintf(saida[total++], 160, "%s", buf);
        if (*q == '\n') q++;
        s = q;
    }
    return total;
}
static int ftRtParagrafo(uint32_t* p, const char* t, int tam, int x, int y, int maxW, uint32_t cor, int maxLinhas) {
    char linhas[24][160];
    if (maxLinhas > 24) maxLinhas = 24;
    if (maxLinhas < 1) return 0;
    int n = ftRtQuebrar(t, tam, maxW, linhas, maxLinhas);
    for (int i = 0; i < n; i++) hnRtTexto(p, linhas[i], tam, x, y + i * (tam * 13 / 10), maxW, cor, false);
    return n;
}
// Cartão de campo: rótulo pequeno em cima e o valor embaixo (tocar = editar).
static void ftRtCampo(uint32_t* p, int x, int y, int w, int h, const char* rotulo, const char* valor, bool sel, int painel, int indice) {
    hnRtRet(p, x, y, w, h, sel ? 0xFF1E3550u : RT_CARTAO, hnRtE(22));
    hnRtTexto(p, rotulo, hnRtE(28), x + hnRtE(28), y + hnRtE(18), w - hnRtE(56), sel ? 0xFF8FB8FFu : RT_CINZA, false);
    bool vazio = !valor || !valor[0];
    hnRtTexto(p, vazio ? "-" : valor, hnRtE(40), x + hnRtE(28), y + h - hnRtE(72), w - hnRtE(56), vazio ? RT_CINZA : RT_BRANCO, false);
    hnAlvoRegistrar(x, y, w, h, indice, painel);
}
// Botãozinho "x" para limpar um campo (desenhado por cima do cartão).
static void ftRtLimpar(uint32_t* p, int x, int y, int h, int painel, int indice) {
    int s = hnRtE(76), bx = x - s - hnRtE(16), by = y + (h - s) / 2;
    hnRtRet(p, bx, by, s, s, RT_BOTAO, s / 2);
    float cx = bx + s / 2.0f, cy = by + s / 2.0f, t = hnRtE(14);
    hnRtLinha(p, cx - t, cy - t, cx + t, cy + t, hnRtE(5), RT_CINZA);
    hnRtLinha(p, cx - t, cy + t, cx + t, cy - t, hnRtE(5), RT_CINZA);
    hnAlvoRegistrar(bx - hnRtE(10), y, s + hnRtE(26), h, indice, painel);
}
// Folha vinda de baixo com título e linhas. Tocar fora = Bolinha. Devolve o y logo abaixo das linhas.
static int ftRtFolha(uint32_t* p, int W, int H, const char* titulo, const char* const* itens, int n, int sel, int painel, int vermelho, int extraH = 0) {
    hnRtEscurecer(p);
    hnAlvoRegistrar(0, 0, W, H, 0, 3);
    int mx = hnRtE(28), lh = hnRtE(118);
    int maxVis = (H * 3 / 4 - hnRtE(160) - extraH) / lh; if (maxVis < 3) maxVis = 3;
    int vis = n < maxVis ? n : maxVis;
    static int off = 0;
    if (sel >= 0 && sel < off) off = sel;
    if (sel >= off + vis) off = sel - vis + 1;
    if (off > n - vis) off = n - vis;
    if (off < 0) off = 0;
    int sh = hnRtE(140) + vis * lh + extraH + hnRtE(20), sy = H - sh;
    hnRtRet(p, 0, sy, W, sh + hnRtE(30), 0xFF1A2029u, hnRtE(30));
    hnAlvoRegistrar(0, sy, W, sh, 0, 5);
    hnRtTexto(p, titulo, hnRtE(40), mx + hnRtE(10), sy + hnRtE(40), W - 2 * mx, RT_BRANCO, false);
    for (int k = 0; k < vis; k++) {
        int i = off + k, yy = sy + hnRtE(118) + k * lh;
        bool s = i == sel;
        hnRtRet(p, mx, yy, W - 2 * mx, lh - hnRtE(12), s ? RT_SELEC : RT_CARTAO, hnRtE(22));
        hnRtTexto(p, itens[i], hnRtE(36), mx + hnRtE(34), yy + hnRtE(32), W - 2 * mx - hnRtE(68), i == vermelho ? 0xFFFF7A7Au : RT_BRANCO, false);
        hnAlvoRegistrar(mx, yy, W - 2 * mx, lh - hnRtE(12), i, painel);
    }
    return sy + hnRtE(118) + vis * lh;
}
// Rodapé com Salvar (R2) e Cancelar (Bolinha).
static int ftRtRodapeSalvar(uint32_t* p, int W, int H) {
    int fy = hnRtRodape(p, "Salvar", "Cancelar");
    int fh = H - fy, bh = hnRtE(100), by = fy + (fh - bh) / 2, bw = (W - hnRtE(28) * 3) / 2;
    hnAlvoRegistrar(hnRtE(28), by, bw, bh, 12, 22);
    return fy;
}
// Rolagem por linhas de altura variável: primeira linha visível para a selecionada caber.
static int ftRtInicioVisivel(int* ini, const int* alturas, int n, int sel, int espaco) {
    if (sel < 0) sel = 0;
    if (*ini > sel) *ini = sel;
    if (*ini >= n) *ini = n - 1;
    if (*ini < 0) *ini = 0;
    for (;;) {
        int soma = 0;
        for (int i = *ini; i <= sel && i < n; i++) soma += alturas[i];
        if (soma <= espaco || *ini >= sel) break;
        (*ini)++;
    }
    return *ini;
}

// Formulários em pé (contato, evento): arrastar rola a tela; a seleção só puxa a rolagem quando muda.
static int ftRtFormIni = 0, ftRtFormSelAnt = -1, ftRtFormN = 0, ftRtFormDono = 0, ftRtFormQuadro = -100;
static int ftRtFormRolagem(int dono, const int* alturas, int n, int sel, int espaco) {
    if (dono != ftRtFormDono || frameContadorGlobal - ftRtFormQuadro > 3) { ftRtFormIni = 0; ftRtFormSelAnt = -1; ftRtFormDono = dono; }
    ftRtFormN = n; ftRtFormQuadro = frameContadorGlobal;
    if (sel != ftRtFormSelAnt) { ftRtInicioVisivel(&ftRtFormIni, alturas, n, sel, espaco); ftRtFormSelAnt = sel; }
    int maxIni = n - 1, soma = 0;   // não passa do ponto em que a última linha encosta embaixo
    while (maxIni >= 0 && soma + alturas[maxIni] <= espaco) soma += alturas[maxIni--];
    maxIni++;
    if (ftRtFormIni > maxIni) ftRtFormIni = maxIni;
    if (ftRtFormIni < 0) ftRtFormIni = 0;
    return ftRtFormIni;
}
// Chamado pelo arrasto (controles_tela.h). Em pé, arrastar rola os formulários e anda nas listas parando
// nas pontas (o controle dá a volta na lista; no arrasto isso confundia). Devolve true se usou o passo.
static void ftRtPasso(int* sel, int passo, int total) {
    if (total <= 0) return;
    *sel += passo;
    if (*sel > total - 1) *sel = total - 1;
    if (*sel < 0) *sel = 0;
}
bool hnFerramentasRolar(int passo) {
    if (menuAtual != MENU_FERRAMENTAS || frameContadorGlobal - ftRtUltimoQuadro > 3 || ftImeAberto) return false;
    bool form = frameContadorGlobal - ftRtFormQuadro <= 3;
    switch (ftTela) {
    case FT_TELA_MENU: ftRtPasso(&ftSel, passo, FT_TOTAL); return true;
    case FT_TELA_CAIXA: if (ftMsgDetalhe) return false; ftRtPasso(&ftMsgSel, passo, ftMsgTotal); return true;
    case FT_TELA_CONTATOS:
        if (ctGer) ftRtPasso(&ctGerSel, passo, (ctGer == 1 ? ctTagTotal : ctCampoTotal) + 1);
        else if (form) { ftRtFormIni += passo; ftRtPasso(&ftRtFormIni, 0, ftRtFormN); }
        else if (ctMenuAberto) ftRtPasso(&ctMenuSel, passo, 6);
        else ftRtPasso(&ctSel, passo, ctOrdTotal);
        return true;
    case FT_TELA_AGENDA:
        if (form) { ftRtFormIni += passo; ftRtPasso(&ftRtFormIni, 0, ftRtFormN); return true; }
        if (agMenuAberto) { ftRtPasso(&agMenuSel, passo, 5); return true; }
        if (agFoco == AG_FOCO_LISTA) { int l[64]; ftRtPasso(&agListaSel, passo, agEventosDoDia(agSelDia, agSelMes, agSelAno, l, 64)); return true; }
        return false;   // calendário: Cima/Baixo anda de semana em semana
    case FT_TELA_CALC:
        if (ftCalcRecurso == 0 || ftFocoAbas) return false;
        if (ftCalcRecurso <= 2) {
            if (ftCalcListaAberta) ftRtPasso(&ftCalcListaSel, passo, ftCalcUnidadeTotal(ftCalcCategoria));
            else ftRtPasso(&ftCalcCampo, passo, ftCalcCampoTotal(ftCalcCategoria));
            return true;
        }
        if (ftQuoteCalAberto) return false;
        if (ftQuoteMenu == FT_QMENU_COPIAR) ftRtPasso(&ftQuoteMenuSel, passo, 4);
        else if (ftQuoteMenu == FT_QMENU_OPCOES) ftRtPasso(&ftQuoteMenuSel, passo, 6);
        else if (ftQuoteMenu == FT_QMENU_BUSCA) ftRtPasso(&ftQuoteMenuSel, passo, ftQuoteBuscaTotal);
        else ftRtPasso(&ftQuoteSel, passo, ftQuoteTotal);   // sem baixar a cada passo; tocar no item atualiza
        return true;
    default: return false;
    }
}

// ---------------------------------------------------------------- afinador
static void ftRtAfinador(uint32_t* p, int W, int H) {
    int hh = hnRtCabecalho(p, "Afinador", "Referência A4 = 440 Hz");
    int fy = hnRtRodape(p, NULL, "Voltar");
    int mx = hnRtE(28), gap = hnRtE(14), aw = W - 2 * mx;
    static const char* modos[2] = { "Cromático", "Violão" };
    int y = ftRtAbas(p, W, hh + hnRtE(20), modos, 2, ftAfinModo, 23);

    char notaGrande[16] = "--", notaPt[24] = "", freqTxt[64] = "Sem leitura", centsTxt[32] = "", estado[40] = "Ouvindo";
    uint32_t corNota = RT_CINZA, corEstado = 0xFF7FB2FFu;
    float cents = 0.0f, freq = ftAfinFreq;
    int cordaAtual = -1;
    if (ftAfinSinal && freq > 0.0f) {
        ftAfinMostrar = ftAfinMostrar <= 0.0f ? freq : ftAfinMostrar * 0.82f + freq * 0.18f;
        freq = ftAfinMostrar;
        float alvo = 440.0f;
        if (ftAfinModo == 1) {
            float melhor = 1e9f;
            for (int i = 0; i < 6; i++) {
                float c = (float)fabs(1200.0 * log((double)freq / (double)ftAfinCordasFreq[i]) / log(2.0));
                if (c < melhor) { melhor = c; cordaAtual = i; }
            }
            alvo = ftAfinCordasFreq[cordaAtual];
            snprintf(notaGrande, sizeof(notaGrande), "%s", ftAfinCordasNomes[cordaAtual]);
            snprintf(notaPt, sizeof(notaPt), "Corda %d", 6 - cordaAtual);
        }
        else {
            int midi = (int)floor(69.0 + 12.0 * log((double)freq / 440.0) / log(2.0) + 0.5);
            alvo = (float)(440.0 * pow(2.0, (midi - 69) / 12.0));
            snprintf(notaGrande, sizeof(notaGrande), "%s%d", ftAfinNomeIngles(midi), midi / 12 - 1);
            snprintf(notaPt, sizeof(notaPt), "%s", ftAfinNomePortugues(midi));
        }
        cents = (float)(1200.0 * log((double)freq / (double)alvo) / log(2.0));
        snprintf(freqTxt, sizeof(freqTxt), "%.1f Hz", freq);
        float cm = cents > 50.0f ? 50.0f : cents < -50.0f ? -50.0f : cents;
        snprintf(centsTxt, sizeof(centsTxt), "%+.0f cents", cm);
        bool afinado = fabs(cents) <= 4.0f;
        snprintf(estado, sizeof(estado), "%s", afinado ? "Afinado" : cents < 0.0f ? "Abaixo: aperte a corda" : "Acima: solte a corda");
        corNota = corEstado = afinado ? FT_COR_VERDE : FT_COR_AMARELO;
    }
    else if (!ftAfinRodando) {
        snprintf(estado, sizeof(estado), "%s", ftAfinErro ? "Microfone indisponível" : "Pausado");
        corEstado = ftAfinErro ? FT_COR_VERMELHO : RT_CINZA;
        if (ftAfinErro) snprintf(freqTxt, sizeof(freqTxt), "Erro 0x%X", (unsigned)ftAfinErro);
    }
    else { snprintf(estado, sizeof(estado), "Sem som"); corEstado = FT_COR_AMARELO; snprintf(freqTxt, sizeof(freqTxt), "Toque uma corda perto do microfone"); }

    hnRtTexto(p, notaGrande, hnRtE(230), 0, y + hnRtE(20), W, corNota, true);
    y += hnRtE(280);
    if (notaPt[0]) hnRtTexto(p, notaPt, hnRtE(40), 0, y, W, RT_CINZA, true);
    y += hnRtE(66);
    hnRtTexto(p, freqTxt, ftAfinSinal ? hnRtE(48) : hnRtE(32), 0, y, W, ftAfinSinal ? RT_BRANCO : RT_CINZA, true);
    y += hnRtE(80);
    hnRtTexto(p, estado, hnRtE(40), 0, y, W, corEstado, true);
    y += hnRtE(100);
    // Medidor: -50 a +50 cents
    int bx = mx + hnRtE(30), bw = aw - hnRtE(60), cy = y + hnRtE(60);
    hnRtRet(p, bx, cy - hnRtE(4), bw, hnRtE(8), 0xFF3A4452u, hnRtE(4));
    hnRtRet(p, bx + bw / 2 - hnRtE(40), cy - hnRtE(10), hnRtE(80), hnRtE(20), 0xFF1E5B3Au, hnRtE(10));
    for (int i = -50; i <= 50; i += 25) {
        int tx = bx + (i + 50) * bw / 100;
        hnRtRet(p, tx - hnRtE(3), cy - hnRtE(26), hnRtE(6), hnRtE(52), i == 0 ? FT_COR_VERDE : 0xFF536273u, 0);
    }
    if (ftAfinSinal) {
        float cm = cents > 50.0f ? 50.0f : cents < -50.0f ? -50.0f : cents;
        int nx = bx + (int)((cm + 50.0f) * bw / 100.0f);
        hnRtRet(p, nx - hnRtE(9), cy - hnRtE(70), hnRtE(18), hnRtE(140), fabs(cents) <= 4.0f ? FT_COR_VERDE : FT_COR_AMARELO, hnRtE(9));
    }
    y = cy + hnRtE(90);
    if (centsTxt[0]) hnRtTexto(p, centsTxt, hnRtE(36), 0, y, W, corEstado, true);
    y += hnRtE(80);
    if (ftAfinModo == 1) {
        int cw = (aw - 2 * gap) / 3, ch = hnRtE(130);
        for (int i = 0; i < 6; i++) {
            int x = mx + (i % 3) * (cw + gap), yy = y + (i / 3) * (ch + gap);
            bool ativa = i == cordaAtual;
            hnRtRet(p, x, yy, cw, ch, ativa ? 0xFF1E5B3Au : RT_CARTAO, hnRtE(22));
            hnRtTexto(p, ftAfinCordasNomes[i], hnRtE(44), x, yy + hnRtE(18), cw, ativa ? FT_COR_VERDE : RT_BRANCO, true);
            char hz[32]; snprintf(hz, sizeof(hz), "%.1f Hz", ftAfinCordasFreq[i]);
            hnRtTexto(p, hz, hnRtE(28), x, yy + hnRtE(80), cw, RT_CINZA, true);
        }
    }
    else hnRtTexto(p, "Qualquer nota musical", hnRtE(32), 0, y + hnRtE(20), W, RT_CINZA, true);
    int bh = hnRtE(130), by = fy - bh - hnRtE(28);
    if (ftAfinErro) ftRtParagrafo(p, "Ligue um fone com microfone ou libere o microfone para o app.", hnRtE(30), mx, by - hnRtE(100), aw, FT_COR_VERMELHO, 2);
    ftRtBotao(p, mx, by, aw, bh, ftAfinRodando ? "Parar" : "Ouvir", ftAfinRodando ? 0xFF7A2E3Au : RT_SELEC, 22, 1, hnRtE(46));
    hnRtAviso(p, by);
}

// ---------------------------------------------------------------- caixa de entrada
static void ftRtCaixa(uint32_t* p, int W, int H) {
    int hh = hnRtCabecalho(p, "Caixa de entrada", NULL);
    int fy = hnRtRodape(p, NULL, "Voltar");
    int mx = hnRtE(28), gap = hnRtE(14), aw = W - 2 * mx, bh = hnRtE(116), by = fy - bh - hnRtE(24);
    if (ftMsgDetalhe && ftMsgTotal > 0) {
        FtMsg* m = &ftMsgs[ftMsgSel];
        int y = hh + hnRtE(30);
        y += ftRtParagrafo(p, m->assunto, hnRtE(50), mx, y, aw, RT_BRANCO, 2) * hnRtE(65) + hnRtE(16);
        char de[96]; snprintf(de, sizeof(de), "De: %s", m->de);
        hnRtTexto(p, de, hnRtE(34), mx, y, aw, 0xFF7FB2FFu, false);
        y += hnRtE(70);
        int ch = by - hnRtE(24) - y;
        hnRtRet(p, mx, y, aw, ch, RT_CARTAO, hnRtE(26));
        ftRtParagrafo(p, m->texto, hnRtE(36), mx + hnRtE(30), y + hnRtE(30), aw - hnRtE(60), RT_BRANCO, (ch - hnRtE(60)) / (hnRtE(36) * 13 / 10));
        int bw = (aw - gap) / 2;
        ftRtBotao(p, mx, by, bw, bh, "Voltar à lista", RT_BOTAO, 25, 2);
        ftRtBotao(p, mx + bw + gap, by, bw, bh, "Apagar", 0xFF7A2E3Au, 25, 1);
    }
    else {
        int y = hh + hnRtE(20), ih = hnRtE(170);
        int vis = (by - hnRtE(20) - y + gap) / (ih + gap); if (vis < 1) vis = 1;
        static int off = 0;
        if (ftMsgSel < off) off = ftMsgSel;
        if (ftMsgSel >= off + vis) off = ftMsgSel - vis + 1;
        if (off > ftMsgTotal - vis) off = ftMsgTotal - vis;
        if (off < 0) off = 0;
        for (int k = 0; k < vis && off + k < ftMsgTotal; k++) {
            int i = off + k, yy = y + k * (ih + gap);
            bool s = i == ftMsgSel;
            hnRtRet(p, mx, yy, aw, ih, s ? 0xFF1E3550u : RT_CARTAO, hnRtE(22));
            hnRtTexto(p, ftMsgs[i].de, hnRtE(38), mx + hnRtE(28), yy + hnRtE(16), aw - hnRtE(56), RT_BRANCO, false);
            hnRtTexto(p, ftMsgs[i].assunto, hnRtE(32), mx + hnRtE(28), yy + hnRtE(68), aw - hnRtE(56), 0xFF8FB8FFu, false);
            hnRtTexto(p, ftMsgs[i].texto, hnRtE(28), mx + hnRtE(28), yy + hnRtE(116), aw - hnRtE(56), RT_CINZA, false);
            hnAlvoRegistrar(mx, yy, aw, ih, i, 24);
        }
        if (!ftMsgTotal) ftRtParagrafo(p, "Nenhuma mensagem. Toque em Nova mensagem para escrever uma.", hnRtE(34), mx, y + hnRtE(30), aw, RT_CINZA, 3);
        ftRtBotao(p, mx, by, aw, bh, "Nova mensagem", RT_SELEC, 25, 0);
    }
    hnRtAviso(p, by);
}

// ---------------------------------------------------------------- terminal
static void ftRtTerminal(uint32_t* p, int W, int H) {
    int hh = hnRtCabecalho(p, "Terminal", "Comandos seguros, só leitura");
    int fy = hnRtRodape(p, NULL, "Voltar");
    int mx = hnRtE(28), gap = hnRtE(12), aw = W - 2 * mx, bh = hnRtE(116);
    int by = fy - bh - hnRtE(24), ch = hnRtE(86), cy = by - ch - hnRtE(18);
    int nCmd = (int)(sizeof(ftRtTermCmds) / sizeof(ftRtTermCmds[0])) - 1;
    int cw = (aw - (nCmd - 1) * gap) / nCmd;
    for (int i = 0; i < nCmd; i++) ftRtBotao(p, mx + i * (cw + gap), cy, cw, ch, ftRtTermCmds[i + 1], RT_BOTAO, 26, i + 1, hnRtE(32));
    ftRtBotao(p, mx, by, aw, bh, "Digitar comando", RT_SELEC, 26, 0);
    int ty = hh + hnRtE(20), th = cy - hnRtE(18) - ty;
    hnRtRet(p, mx, ty, aw, th, 0xFF05080Bu, hnRtE(20));
    int tam = hnRtE(28), passo = hnRtE(38), lx = mx + hnRtE(22), lw = aw - hnRtE(44);
    int topo = ty + hnRtE(18), yb = ty + th - hnRtE(18);
    if (ftTermTotal == 0) ftRtParagrafo(p, "Terminal do Hyper Neiva. Toque num atalho ou em Digitar comando (help mostra todos).", tam, lx, topo, lw, RT_CINZA, 4);
    int fim = ftTermTotal - ftTermScroll;
    for (int i = fim - 1; i >= 0 && yb - passo >= topo; i--) {
        char ls[8][160];
        int n = ftRtQuebrar(ftTermLinhas[i], tam, lw, ls, 8);
        if (n == 0) { n = 1; ls[0][0] = 0; }
        for (int k = n - 1; k >= 0 && yb - passo >= topo; k--) { yb -= passo; hnRtTexto(p, ls[k], tam, lx, yb, lw, FT_COR_VERDE, false); }
    }
    hnRtAviso(p, cy);
}

// ---------------------------------------------------------------- QR e códigos
static void ftRtDesenharQr(uint32_t* p, const char* texto, int W, int y, int altura) {
    int lado = texto[0] && strlen(texto) <= 106 ? remotoQrLado(texto) : 0;
    if (!lado) { hnRtTexto(p, "Digite um texto ou link de até 106 letras", hnRtE(32), 0, y + hnRtE(40), W, RT_CINZA, true); return; }
    int maximo = W - 2 * hnRtE(28); if (altura < maximo) maximo = altura;
    int mod = maximo / (lado + 8); if (mod < 2) mod = 2;
    int total = (lado + 8) * mod;
    remotoDesenharQrTexto(p, texto, (W - total) / 2, y, mod);
}
static void ftRtQr(uint32_t* p, int W, int H) {
    int hh = hnRtCabecalho(p, "QR e códigos", NULL);
    int fy = hnRtRodape(p, NULL, "Voltar");
    int mx = hnRtE(28), aw = W - 2 * mx, fh = hnRtE(170);
    static const char* abas[4] = { "QR", "WhatsApp", "Barras", "Ler" };
    int y = ftRtAbas(p, W, hh + hnRtE(20), abas, 4, ftQrAba, 27);
    int fundo = fy - hnRtE(80);
    if (ftQrAba == 0 || ftQrAba == 2) {
        ftRtCampo(p, mx, y, aw, fh, ftQrAba == 2 ? "Números do código (toque para digitar)" : "Texto ou link (toque para digitar)", ftQrTexto, false, 28, 0);
        y += fh + hnRtE(40);
        if (ftQrAba == 0) ftRtDesenharQr(p, ftQrTexto, W, y, fundo - y);
        else {
            bool temDigito = false;
            for (const char* s = ftQrTexto; *s; s++) if (isdigit((unsigned char)*s)) temDigito = true;
            if (temDigito) {
                hnRtRet(p, mx, y, aw, hnRtE(520), 0xFF000000u, hnRtE(20));
                ftDesenharCodigoBarras(p, ftQrTexto, mx + hnRtE(30), y + hnRtE(40), aw - hnRtE(60), hnRtE(380));
                hnRtTexto(p, "Código 2 de 5 intercalado", hnRtE(30), 0, y + hnRtE(560), W, RT_CINZA, true);
            }
            else hnRtTexto(p, "Digite só números para o código de barras", hnRtE(32), 0, y + hnRtE(40), W, RT_CINZA, true);
        }
    }
    else if (ftQrAba == 1) {
        ftRtCampo(p, mx, y, aw, fh, "Telefone com DDI e DDD (toque para digitar)", ftQrFone, ftQrCampo == 0, 28, 1);
        y += fh + hnRtE(16);
        ftRtCampo(p, mx, y, aw, fh, "Mensagem (toque para digitar)", ftQrMsg, ftQrCampo == 1, 28, 2);
        y += fh + hnRtE(30);
        char link[700]; ftQrMontarLink(link, sizeof(link));
        y += ftRtParagrafo(p, link, hnRtE(26), mx, y, aw, RT_CINZA, 3) * hnRtE(34) + hnRtE(20);
        if (strlen(link) <= 106) ftRtDesenharQr(p, link, W, y, fundo - y);
        else ftRtParagrafo(p, "Link muito longo para o QR. Encurte a mensagem.", hnRtE(32), mx, y + hnRtE(30), aw, FT_COR_VERMELHO, 2);
    }
    else {
        hnRtTexto(p, "Leitor de código", hnRtE(48), 0, y + hnRtE(60), W, 0xFF7FB2FFu, true);
        ftRtParagrafo(p, "O leitor de QR pela câmera ainda não foi integrado nesta versão. Use as outras abas para gerar códigos. "
                         "O Telegram e o Meet já leem QR pelo celular.", hnRtE(34), mx, y + hnRtE(160), aw, RT_BRANCO, 8);
    }
    if (ftQrAviso[0]) hnRtTexto(p, ftQrAviso, hnRtE(28), mx, fy - hnRtE(60), aw, FT_COR_AMARELO, false);
    hnRtAviso(p, fy);
}

// ---------------------------------------------------------------- contatos
static void ftRtContatosGer(uint32_t* p, int W, int H) {
    bool tag = ctGer == 1;
    char (*lista)[64] = tag ? ctTags : ctCampos; int total = tag ? ctTagTotal : ctCampoTotal;
    static char rot[CT_CAT + 1][96]; const char* itens[CT_CAT + 1];
    for (int i = 0; i < total; i++) {
        int uso = 0;
        for (int k = 0; k < ctTotal; k++) uso += tag ? ctTagTem(&ctC[k], lista[i]) : (ctCampoSlot(&ctC[k], lista[i]) >= 0);
        snprintf(rot[i], 96, "%s   (%d contato%s)", lista[i], uso, uso == 1 ? "" : "s");
        itens[i] = rot[i];
    }
    snprintf(rot[total], 96, "%s", tag ? "+ Nova tag" : "+ Novo campo");
    itens[total] = rot[total];
    int mx = hnRtE(28), gap = hnRtE(14), bh = hnRtE(110);
    int y = ftRtFolha(p, W, H, tag ? "Tags (toque para renomear)" : "Campos (toque para renomear)", itens, total + 1, ctGerSel, 33, -1, bh + hnRtE(30));
    int bw = (W - 2 * mx - gap) / 2;
    y += hnRtE(10);
    ftRtBotao(p, mx, y, bw, bh, "Excluir", ctGerSel < total ? 0xFF7A2E3Au : 0xFF1A2028u, 22, ctGerSel < total ? 3 : 0, hnRtE(36));
    ftRtBotao(p, mx + bw + gap, y, bw, bh, "Fechar", RT_BOTAO, 22, 2, hnRtE(36));
}
static void ftRtContatoForm(uint32_t* p, int W, int H) {
    int tipo[200], idx[200]; int n = ctLinhas(tipo, idx);
    if (ctCampoSel >= n) ctCampoSel = n - 1;
    int hh = hnRtCabecalho(p, ctEditIdx < 0 ? "Novo contato" : "Editar contato", NULL);
    int fy = ftRtRodapeSalvar(p, W, H);
    int mx = hnRtE(28), gap = hnRtE(12), aw = W - 2 * mx, secao = hnRtE(64);
    int alt[200];
    for (int i = 0; i < n; i++) {
        int t = tipo[i];
        bool novaSecao = (t == CTL_TAG || t == CTL_NOVA_TAG) ? (i == 0 || (tipo[i - 1] != CTL_TAG && tipo[i - 1] != CTL_NOVA_TAG))
                       : (t == CTL_CAMPO || t == CTL_NOVO_CAMPO) ? (i == 0 || (tipo[i - 1] != CTL_CAMPO && tipo[i - 1] != CTL_NOVO_CAMPO)) : false;
        int h = (t == CTL_NOME || t == CTL_FONE || t == CTL_EMAILS || t == CTL_CAMPO) ? hnRtE(150) : hnRtE(104);
        alt[i] = h + gap + (novaSecao ? secao : 0);
    }
    int topo = hh + hnRtE(20);
    int ini = ftRtFormRolagem(1, alt, n, ctCampoSel, fy - hnRtE(10) - topo);
    int y = topo;
    for (int i = ini; i < n && y + alt[i] <= fy - hnRtE(10) + gap; i++) {
        int t = tipo[i], k = idx[i];
        bool sel = i == ctCampoSel;
        int h = alt[i] - gap;
        if (h > hnRtE(150)) {   // título da seção
            hnRtTexto(p, (t == CTL_TAG || t == CTL_NOVA_TAG) ? "Tags (toque para marcar)" : "Campos personalizados", hnRtE(30), mx + hnRtE(8), y + hnRtE(14), aw, 0xFF7FB2FFu, false);
            y += secao; h -= secao;
        }
        switch (t) {
        case CTL_NOME: ftRtCampo(p, mx, y, aw, h, "Nome", ctBuf.nome, sel, 32, i); break;
        case CTL_FONE: ftRtCampo(p, mx, y, aw, h, "Telefone", ctBuf.telefone, sel, 32, i); if (ctBuf.telefone[0]) ftRtLimpar(p, mx + aw, y, h, 34, i); break;
        case CTL_EMAILS: ftRtCampo(p, mx, y, aw, h, "E-mails (separados por vírgula)", ctBuf.emails, sel, 32, i); if (ctBuf.emails[0]) ftRtLimpar(p, mx + aw, y, h, 34, i); break;
        case CTL_CAMPO: {
            int sl = ctCampoSlot(&ctBuf, ctCampos[k]);
            const char* v = sl >= 0 ? ctBuf.cv[sl] : "";
            ftRtCampo(p, mx, y, aw, h, ctCampos[k], v, sel, 32, i);
            if (v[0]) ftRtLimpar(p, mx + aw, y, h, 34, i);
            break;
        }
        case CTL_TAG: {
            bool on = ctTagTem(&ctBuf, ctTags[k]);
            hnRtRet(p, mx, y, aw, h, sel ? 0xFF1E3550u : RT_CARTAO, hnRtE(22));
            int s = hnRtE(56), sx = mx + hnRtE(28), sy = y + (h - s) / 2;
            hnRtRet(p, sx, sy, s, s, on ? FT_COR_VERDE : 0xFF3A4452u, hnRtE(12));
            if (on) { hnRtLinha(p, sx + s * 0.22f, sy + s * 0.52f, sx + s * 0.42f, sy + s * 0.72f, hnRtE(6), 0xFF0E1217u);
                      hnRtLinha(p, sx + s * 0.42f, sy + s * 0.72f, sx + s * 0.80f, sy + s * 0.28f, hnRtE(6), 0xFF0E1217u); }
            hnRtTexto(p, ctTags[k], hnRtE(38), sx + s + hnRtE(28), y + (h - hnRtE(38)) / 2 - hnRtE(4), aw - s - hnRtE(90), RT_BRANCO, false);
            hnAlvoRegistrar(mx, y, aw, h, i, 32);
            break;
        }
        case CTL_NOVA_TAG: case CTL_NOVO_CAMPO:
            ftRtBotao(p, mx, y, aw, h, t == CTL_NOVA_TAG ? "+ Nova tag" : "+ Novo campo", sel ? 0xFF1E3550u : RT_BOTAO, 32, i, hnRtE(36));
            break;
        case CTL_SALVAR: ftRtBotao(p, mx, y, aw, h, "Salvar", 0xFF1F7A4Du, 32, i); break;
        case CTL_EXCLUIR: ftRtBotao(p, mx, y, aw, h, "Excluir contato", 0xFF7A2E3Au, 32, i); break;
        case CTL_CANCELAR: ftRtBotao(p, mx, y, aw, h, "Cancelar", RT_BOTAO, 32, i); break;
        }
        y += h + gap;
    }
    hnRtAviso(p, fy);
}
static void ftRtContatos(uint32_t* p, int W, int H) {
    if (!ctC) { hnRtCabecalho(p, "Contatos", NULL); int fy = hnRtRodape(p, NULL, "Voltar"); hnRtTexto(p, "Sem memória para os contatos.", hnRtE(34), 0, fy / 2, W, FT_COR_VERMELHO, true); return; }
    if (ctVista == CT_VISTA_FORM) { ftRtContatoForm(p, W, H); if (ctGer) ftRtContatosGer(p, W, H); return; }
    char sub[48]; snprintf(sub, sizeof(sub), "%d contato%s", ctOrdTotal, ctOrdTotal == 1 ? "" : "s");
    int hh = hnRtCabecalho(p, "Contatos", sub);
    int fy = hnRtRodape(p, NULL, "Voltar");
    int mx = hnRtE(28), gap = hnRtE(14), aw = W - 2 * mx, ch = hnRtE(86), bh = hnRtE(116);
    int y = hh + hnRtE(20), bw = (aw - gap) / 2;
    char a[96], b[96];
    snprintf(a, sizeof(a), "Ordem: %s", ctSortNomes[ctSort]);
    snprintf(b, sizeof(b), "Tag: %s", ctFiltro[0] ? ctFiltro : "todas");
    ftRtBotao(p, mx, y, bw, ch, a, RT_BOTAO, 22, 12, hnRtE(30));
    ftRtBotao(p, mx + bw + gap, y, bw, ch, b, ctFiltro[0] ? 0xFF23384Du : RT_BOTAO, 22, 10, hnRtE(30));
    y += ch + hnRtE(20);
    int by = fy - bh - hnRtE(24);
    ftRtBotao(p, mx, by, bw, bh, "Novo contato", RT_SELEC, 22, 4);
    ftRtBotao(p, mx + bw + gap, by, bw, bh, "Menu", RT_BOTAO, 22, 3);
    if (ctSel >= ctOrdTotal) ctSel = ctOrdTotal ? ctOrdTotal - 1 : 0;
    int ih = hnRtE(176), vis = (by - hnRtE(20) - y + gap) / (ih + gap); if (vis < 1) vis = 1;
    static int off = 0;
    if (ctSel < off) off = ctSel;
    if (ctSel >= off + vis) off = ctSel - vis + 1;
    if (off > ctOrdTotal - vis) off = ctOrdTotal - vis;
    if (off < 0) off = 0;
    for (int k = 0; k < vis && off + k < ctOrdTotal; k++) {
        int i = off + k, yy = y + k * (ih + gap);
        CtContato* c = &ctC[ctOrd[i]];
        bool s = i == ctSel;
        hnRtRet(p, mx, yy, aw, ih, s ? 0xFF1E3550u : RT_CARTAO, hnRtE(22));
        // inicial num círculo
        int r = hnRtE(96), rx = mx + hnRtE(24), ry = yy + (ih - r) / 2;
        hnRtRet(p, rx, ry, r, r, agCores[(unsigned char)c->nome[0] % AG_CORES], r / 2);
        char ini[8] = "?"; if (c->nome[0]) { int n = 1; while (n < 4 && (c->nome[n] & 0xC0) == 0x80) n++; memcpy(ini, c->nome, n); ini[n] = 0; if (n == 1) ini[0] = (char)toupper((unsigned char)ini[0]); }
        hnRtTexto(p, ini, hnRtE(44), rx, ry + hnRtE(20), r, RT_BRANCO, true);
        int tx = rx + r + hnRtE(26), tw = mx + aw - tx - hnRtE(24);
        hnRtTexto(p, c->nome[0] ? c->nome : "(sem nome)", hnRtE(40), tx, yy + hnRtE(18), tw, RT_BRANCO, false);
        hnRtTexto(p, c->telefone[0] ? c->telefone : c->emails, hnRtE(30), tx, yy + hnRtE(74), tw, RT_CINZA, false);
        if (c->tags[0]) hnRtTexto(p, c->tags, hnRtE(28), tx, yy + hnRtE(122), tw, 0xFF66CCFFu, false);
        hnAlvoRegistrar(mx, yy, aw, ih, i, 29);
    }
    if (!ctOrdTotal) ftRtParagrafo(p, ctTotal ? "Nenhum contato com esta tag." : "Nenhum contato. Toque em Novo contato.", hnRtE(34), mx, y + hnRtE(30), aw, RT_CINZA, 3);
    hnRtAviso(p, by);
    if (ctMenuAberto) {
        static const char* itens[6] = { "Novo contato", "Gerenciar tags", "Gerenciar campos", "Mudar a ordem", "Limpar o filtro", "Excluir contato selecionado" };
        ftRtFolha(p, W, H, "Contatos", itens, 6, ctMenuSel, 31, 5);
    }
    if (ctGer) ftRtContatosGer(p, W, H);
}

// ---------------------------------------------------------------- agenda
static void ftRtAgendaForm(uint32_t* p, int W, int H) {
    int campos[20]; int n = agCampos(campos);
    if (agCampo >= n) agCampo = n - 1;
    char titulo[64]; snprintf(titulo, sizeof(titulo), "%s", agFormIdx < 0 ? (agForm.tipo ? "Nova tarefa" : "Novo evento") : (agForm.tipo ? "Editar tarefa" : "Editar evento"));
    int hh = hnRtCabecalho(p, titulo, NULL);
    int fy = ftRtRodapeSalvar(p, W, H);
    int mx = hnRtE(28), gap = hnRtE(14), aw = W - 2 * mx, rot = hnRtE(56);
    int alt[20];
    for (int i = 0; i < n; i++) {
        int c = campos[i], h;
        switch (c) {
        case AGF_TIPO: h = rot + hnRtE(96); break;
        case AGF_DATA: case AGF_HORA: case AGF_FIM: h = rot + hnRtE(270); break;
        case AGF_COR: h = rot + 2 * hnRtE(96); break;
        case AGF_REP: case AGF_REPDIAS: h = rot + hnRtE(100); break;
        case AGF_NOTIF: h = rot + 3 * hnRtE(100); break;
        case AGF_SALVAR: case AGF_EXCLUIR: case AGF_CANCELAR: h = hnRtE(110); break;
        default: h = hnRtE(150); break;
        }
        alt[i] = h + gap;
    }
    int topo = hh + hnRtE(20);
    int ini = ftRtFormRolagem(2, alt, n, agCampo, fy - hnRtE(10) - topo);
    int y = topo;
    for (int i = ini; i < n && y + alt[i] <= fy - hnRtE(10) + gap; i++) {
        int c = campos[i], h = alt[i] - gap;
        bool sel = i == agCampo;
        uint32_t corRot = sel ? 0xFF8FB8FFu : RT_CINZA;
        switch (c) {
        case AGF_NOME: ftRtCampo(p, mx, y, aw, h, "Nome", agForm.nome, sel, 38, i); break;
        case AGF_DESC: ftRtCampo(p, mx, y, aw, h, "Descrição", agForm.desc, sel, 38, i); if (agForm.desc[0]) ftRtLimpar(p, mx + aw, y, h, 51, i); break;
        case AGF_EMAILS: ftRtCampo(p, mx, y, aw, h, "E-mails (separados por ;)", agForm.emails, sel, 38, i); if (agForm.emails[0]) ftRtLimpar(p, mx + aw, y, h, 51, i); break;
        case AGF_FONES: ftRtCampo(p, mx, y, aw, h, "Telefones (separados por ;)", agForm.phones, sel, 38, i); if (agForm.phones[0]) ftRtLimpar(p, mx + aw, y, h, 51, i); break;
        case AGF_SALVAR: ftRtBotao(p, mx, y, aw, h, "Salvar", 0xFF1F7A4Du, 38, i); break;
        case AGF_EXCLUIR: ftRtBotao(p, mx, y, aw, h, agForm.tipo ? "Excluir tarefa" : "Excluir evento", 0xFF7A2E3Au, 38, i); break;
        case AGF_CANCELAR: ftRtBotao(p, mx, y, aw, h, "Cancelar", RT_BOTAO, 38, i); break;
        default: {
            if (sel) hnRtRet(p, mx - hnRtE(10), y - hnRtE(6), aw + hnRtE(20), h + hnRtE(12), 0xFF17263Au, hnRtE(22));
            static const char* rotulos[] = { "Tipo", "", "", "", "", "Data (dia / mês / ano)", "Horário (hora : minuto)", "Término (dia / mês / ano  hora : minuto)",
                                             "Cor", "Repetir", "Repetir a cada", "Lembrar" };
            hnRtTexto(p, c < (int)(sizeof(rotulos) / sizeof(rotulos[0])) ? rotulos[c] : "", hnRtE(30), mx + hnRtE(8), y + hnRtE(8), aw, corRot, false);
            int yy = y + rot;
            if (c == AGF_TIPO) {
                int bw = (aw - gap) / 2;
                ftRtBotao(p, mx, yy, bw, hnRtE(86), "Evento", agForm.tipo == 0 ? RT_SELEC : RT_BOTAO, 43, 0, hnRtE(34));
                ftRtBotao(p, mx + bw + gap, yy, bw, hnRtE(86), "Tarefa", agForm.tipo == 1 ? RT_SELEC : RT_BOTAO, 43, 1, hnRtE(34));
            }
            else if (c == AGF_DATA || c == AGF_HORA || c == AGF_FIM) {
                int v[5], np;
                if (c == AGF_DATA) { v[0] = agForm.dia; v[1] = agForm.mes; v[2] = agForm.ano; np = 3; }
                else if (c == AGF_HORA) { v[0] = agForm.hora; v[1] = agForm.minuto; np = 2; }
                else { v[0] = agForm.diaF; v[1] = agForm.mesF; v[2] = agForm.anoF; v[3] = agForm.horaF; v[4] = agForm.minutoF; np = 5; }
                int g = hnRtE(10), cw = (aw - (np - 1) * g) / np;
                for (int k = 0; k < np; k++) {
                    int x = mx + k * (cw + g);
                    bool ativo = sel && agSub == k;
                    ftRtBotao(p, x, yy, cw, hnRtE(78), "+", RT_BOTAO, 40, i * 8 + k, hnRtE(48));
                    char t[12]; snprintf(t, sizeof(t), (c == AGF_DATA && k == 2) || (c == AGF_FIM && k == 2) ? "%04d" : "%02d", v[k]);
                    hnRtRet(p, x, yy + hnRtE(88), cw, hnRtE(90), ativo ? 0xFF5B4A10u : RT_CARTAO, hnRtE(16));
                    hnRtTexto(p, t, np > 3 ? hnRtE(40) : hnRtE(50), x, yy + hnRtE(88) + (np > 3 ? hnRtE(22) : hnRtE(16)), cw, ativo ? FT_COR_AMARELO : RT_BRANCO, true);
                    hnAlvoRegistrar(x, yy + hnRtE(88), cw, hnRtE(90), i * 8 + k, 39);
                    ftRtBotao(p, x, yy + hnRtE(188), cw, hnRtE(78), "-", RT_BOTAO, 41, i * 8 + k, hnRtE(48));
                }
            }
            else if (c == AGF_COR) {
                int g = hnRtE(14), cw = (aw - 4 * g) / 5, chh = hnRtE(82);
                for (int k = 0; k < AG_CORES; k++) {
                    int x = mx + (k % 5) * (cw + g), y2 = yy + (k / 5) * (chh + g);
                    bool on = agForm.cor % AG_CORES == k;
                    if (on) hnRtRet(p, x - hnRtE(6), y2 - hnRtE(6), cw + hnRtE(12), chh + hnRtE(12), RT_BRANCO, hnRtE(20));
                    hnRtRet(p, x, y2, cw, chh, agCores[k], hnRtE(16));
                    hnAlvoRegistrar(x, y2, cw, chh, k, 42);
                }
            }
            else if (c == AGF_REP || c == AGF_REPDIAS) {
                char t[64];
                if (c == AGF_REP) snprintf(t, sizeof(t), "%s", agRepNomes[agForm.rep % AG_REP]);
                else snprintf(t, sizeof(t), "%d dia%s", agForm.repDias, agForm.repDias == 1 ? "" : "s");
                int bw = hnRtE(110);
                ftRtBotao(p, mx, yy, bw, hnRtE(90), "<", RT_BOTAO, 41, i * 8, hnRtE(44));
                hnRtRet(p, mx + bw + gap, yy, aw - 2 * (bw + gap), hnRtE(90), RT_CARTAO, hnRtE(18));
                hnRtTexto(p, t, hnRtE(34), mx + bw + gap, yy + hnRtE(24), aw - 2 * (bw + gap), RT_BRANCO, true);
                hnAlvoRegistrar(mx + bw + gap, yy, aw - 2 * (bw + gap), hnRtE(90), i, 38);
                ftRtBotao(p, mx + aw - bw, yy, bw, hnRtE(90), ">", RT_BOTAO, 40, i * 8, hnRtE(44));
            }
            else if (c == AGF_NOTIF) {
                int g = hnRtE(12), cw = (aw - g) / 2, chh = hnRtE(88);
                for (int k = 0; k < AG_NOTIF; k++) {
                    int x = mx + (k % 2) * (cw + g), y2 = yy + (k / 2) * (chh + g);
                    bool on = (agForm.notifMask & (1 << k)) != 0;
                    ftRtBotao(p, x, y2, cw, chh, agNotifNomes[k], on ? 0xFF1F7A4Du : RT_BOTAO, 39, i * 8 + k, hnRtE(30));
                }
            }
            break;
        }
        }
        y += h + gap;
    }
    hnRtAviso(p, fy);
}
static void ftRtAgenda(uint32_t* p, int W, int H) {
    agGarantir();
    if (!agEv) { hnRtCabecalho(p, "Agenda", NULL); int fy = hnRtRodape(p, NULL, "Voltar"); hnRtTexto(p, "Sem memória para a agenda.", hnRtE(34), 0, fy / 2, W, FT_COR_VERMELHO, true); return; }
    if (!agSelAno) agIrParaHoje();
    if (agFoco == AG_FOCO_FORM) { ftRtAgendaForm(p, W, H); return; }
    int hh = hnRtCabecalho(p, "Agenda", NULL);
    int fy = hnRtRodape(p, NULL, "Voltar");
    int mx = hnRtE(28), gap = hnRtE(14), aw = W - 2 * mx, bw = hnRtE(110), rh = hnRtE(90);
    int y = hh + hnRtE(16);
    char t[160];
    // Agenda escolhida (L1/R1) e mês (L2/R2)
    snprintf(t, sizeof(t), "%s  (%d de %d)", agAgendas[agAtual].nome, agAtual + 1, agAgendasTotal);
    ftRtBotao(p, mx, y, bw, rh, "<", RT_BOTAO, 22, 9, hnRtE(40));
    hnRtRet(p, mx + bw + gap, y, aw - 2 * (bw + gap), rh, RT_CARTAO, hnRtE(18));
    hnRtTexto(p, t, hnRtE(32), mx + bw + gap, y + hnRtE(26), aw - 2 * (bw + gap), RT_CINZA, true);
    ftRtBotao(p, mx + aw - bw, y, bw, rh, ">", RT_BOTAO, 22, 10, hnRtE(40));
    y += rh + gap;
    static const char* meses[12] = { "Janeiro", "Fevereiro", "Março", "Abril", "Maio", "Junho", "Julho", "Agosto", "Setembro", "Outubro", "Novembro", "Dezembro" };
    snprintf(t, sizeof(t), "%s %d", meses[(agSelMes + 11) % 12], agSelAno);
    ftRtBotao(p, mx, y, bw, rh, "<", RT_BOTAO, 22, 11, hnRtE(40));
    hnRtTexto(p, t, hnRtE(44), mx + bw, y + hnRtE(18), aw - 2 * bw, RT_BRANCO, true);
    ftRtBotao(p, mx + aw - bw, y, bw, rh, ">", RT_BOTAO, 22, 12, hnRtE(40));
    y += rh + hnRtE(16);
    // Calendário
    static const char* sem[7] = { "D", "S", "T", "Q", "Q", "S", "S" };
    int cel = aw / 7;
    for (int c = 0; c < 7; c++) hnRtTexto(p, sem[c], hnRtE(28), mx + c * cel, y, cel, RT_CINZA, true);
    y += hnRtE(50);
    struct tm hoje; ftDataHora(&hoje);
    int primeiro = agDiaSemana(agDia(agSelAno, agSelMes, 1)), dm = agDiasNoMes(agSelMes, agSelAno);
    int linhas = (primeiro + dm + 6) / 7, altCel = hnRtE(104);
    for (int d = 1; d <= dm; d++) {
        int pos = primeiro + d - 1, r = pos / 7, c = pos % 7;
        int x = mx + c * cel, yy = y + r * altCel;
        bool selD = d == agSelDia, ehHoje = d == hoje.tm_mday && agSelMes == hoje.tm_mon + 1 && agSelAno == hoje.tm_year + 1900;
        int m = hnRtE(6);
        if (selD) hnRtRet(p, x + m, yy + m, cel - 2 * m, altCel - 2 * m, agFoco == AG_FOCO_CAL ? RT_SELEC : 0xFF1F4E6Bu, hnRtE(18));
        else if (ehHoje) { hnRtRet(p, x + m, yy + m, cel - 2 * m, altCel - 2 * m, RT_SELEC, hnRtE(18)); hnRtRet(p, x + m + hnRtE(4), yy + m + hnRtE(4), cel - 2 * m - hnRtE(8), altCel - 2 * m - hnRtE(8), 0xFF0E1217u, hnRtE(14)); }
        char num[8]; snprintf(num, sizeof(num), "%d", d);
        hnRtTexto(p, num, hnRtE(34), x, yy + hnRtE(16), cel, RT_BRANCO, true);
        int lista[8]; int ne = agEventosDoDia(d, agSelMes, agSelAno, lista, 8);
        int pts = ne < 3 ? ne : 3, ps = hnRtE(12), px = x + (cel - pts * ps - (pts - 1) * hnRtE(6)) / 2;
        for (int k = 0; k < pts; k++) hnRtRet(p, px + k * (ps + hnRtE(6)), yy + altCel - hnRtE(28), ps, ps, agCores[agEv[lista[k]].cor % AG_CORES], ps / 2);
        hnAlvoRegistrar(x, yy, cel, altCel, d, 35);
    }
    y += linhas * altCel + hnRtE(16);
    // Dia escolhido
    int bh = hnRtE(96), b3 = (aw - 2 * gap) / 3;
    ftRtBotao(p, mx, y, b3, bh, "Novo", RT_SELEC, 22, 4, hnRtE(34));
    ftRtBotao(p, mx + b3 + gap, y, b3, bh, "Hoje", RT_BOTAO, 50, 2, hnRtE(34));
    ftRtBotao(p, mx + 2 * (b3 + gap), y, b3, bh, "Menu", RT_BOTAO, 50, 1, hnRtE(34));
    y += bh + hnRtE(16);
    snprintf(t, sizeof(t), "%02d/%02d/%04d", agSelDia, agSelMes, agSelAno);
    hnRtTexto(p, t, hnRtE(32), mx + hnRtE(8), y, aw, 0xFF7FB2FFu, false);
    y += hnRtE(54);
    int lista[64]; int ne = agEventosDoDia(agSelDia, agSelMes, agSelAno, lista, 64);
    if (agListaSel >= ne) agListaSel = ne ? ne - 1 : 0;
    int ih = hnRtE(124), vis = (fy - hnRtE(16) - y + gap) / (ih + gap); if (vis < 1) vis = 1;
    static int off = 0;
    if (agListaSel < off) off = agListaSel;
    if (agListaSel >= off + vis) off = agListaSel - vis + 1;
    if (off > ne - vis) off = ne - vis;
    if (off < 0) off = 0;
    for (int k = 0; k < vis && off + k < ne; k++) {
        int i = off + k, yy = y + k * (ih + gap);
        AgEvento* e = &agEv[lista[i]];
        bool s = agFoco == AG_FOCO_LISTA && i == agListaSel;
        hnRtRet(p, mx, yy, aw, ih, s ? 0xFF1E3550u : RT_CARTAO, hnRtE(20));
        hnRtRet(p, mx, yy, hnRtE(14), ih, agCores[e->cor % AG_CORES], hnRtE(7));
        char s1[300]; agLinhaEvento(s1, sizeof(s1), e);
        hnRtTexto(p, s1, hnRtE(34), mx + hnRtE(36), yy + hnRtE(16), aw - hnRtE(60), RT_BRANCO, false);
        char d2[300] = "";
        if (e->rep) snprintf(d2, sizeof(d2), "%s%s", agRepNomes[e->rep], e->desc[0] ? "  -  " : "");
        strncat(d2, e->desc, sizeof(d2) - strlen(d2) - 1);
        if (e->notifMask) strncat(d2, "   (lembrete)", sizeof(d2) - strlen(d2) - 1);
        hnRtTexto(p, d2, hnRtE(26), mx + hnRtE(36), yy + hnRtE(72), aw - hnRtE(60), RT_CINZA, false);
        hnAlvoRegistrar(mx, yy, aw, ih, i, 36);
    }
    if (!ne) hnRtTexto(p, "Nada neste dia. Toque em Novo.", hnRtE(32), mx + hnRtE(8), y + hnRtE(10), aw, 0xFF64748Bu, false);
    hnRtAviso(p, fy);
    if (agMenuAberto) {
        static const char* itens[5] = { "Ir para hoje", "Novo evento neste dia", "Nova agenda", "Renomear esta agenda", "Excluir esta agenda" };
        ftRtFolha(p, W, H, "Agenda", itens, 5, agMenuSel, 37, 4);
    }
    if (agBanner[0] && agAgoraMs() < agBannerAte) {
        hnRtRet(p, 0, hh, W, hnRtE(100), 0xFFB45309u, 0);
        hnRtTexto(p, agBanner, hnRtE(32), mx, hh + hnRtE(28), aw, RT_BRANCO, false);
    }
}

// ---------------------------------------------------------------- calculadora: conversões e finanças
static void ftRtCalcRecurso(uint32_t* p, int W, int H, int y, int fy) {
    int mx = hnRtE(28), gap = hnRtE(12), aw = W - 2 * mx, bw = hnRtE(110), rh = hnRtE(100);
    int cat = ftCalcCategoria;
    ftCalcIniciarCampos(cat);
    int inicio = ftCalcCategoriaInicio(), totalCat = ftCalcCategoriaTotal();
    char t[96]; snprintf(t, sizeof(t), "%d de %d", cat - inicio + 1, totalCat);
    ftRtBotao(p, mx, y, bw, rh, "<", RT_BOTAO, 22, 11, hnRtE(44));
    hnRtRet(p, mx + bw + gap, y, aw - 2 * (bw + gap), rh, RT_CARTAO, hnRtE(18));
    hnRtTexto(p, ftCalcCatNomes[cat], hnRtE(38), mx + bw + gap, y + hnRtE(10), aw - 2 * (bw + gap), RT_BRANCO, true);
    hnRtTexto(p, t, hnRtE(24), mx + bw + gap, y + hnRtE(62), aw - 2 * (bw + gap), RT_CINZA, true);
    ftRtBotao(p, mx + aw - bw, y, bw, rh, ">", RT_BOTAO, 22, 12, hnRtE(44));
    y += rh + hnRtE(20);
    int campos = ftCalcCampoTotal(cat), ih = hnRtE(112);
    for (int i = 0; i < campos; i++) {
        int yy = y + i * (ih + gap);
        bool ativo = i == ftCalcCampo && !ftFocoAbas;
        hnRtRet(p, mx, yy, aw, ih, ativo ? 0xFF1E3550u : RT_CARTAO, hnRtE(20));
        char valor[64]; ftCalcCampoTexto(cat, i, valor, sizeof(valor));
        int tv = hnRtE(40), wv = medirLarguraTexto(valor, tv);
        int maxV = aw * 55 / 100;
        while (wv > maxV && tv > hnRtE(24)) { tv -= hnRtE(4); wv = medirLarguraTexto(valor, tv); }
        hnRtTexto(p, ftCalcCampoRotulo(cat, i), hnRtE(30), mx + hnRtE(26), yy + (ih - hnRtE(30)) / 2 - hnRtE(4), aw - wv - hnRtE(80), ativo ? RT_BRANCO : RT_CINZA, false);
        desenharTexto(p, valor, tv, mx + aw - hnRtE(26) - wv, yy + (ih - tv) / 2 - hnRtE(4), ativo ? 0xFF8FB8FFu : RT_BRANCO);
        hnAlvoRegistrar(mx, yy, aw, ih, i, 44);
    }
    y += campos * (ih + gap) + hnRtE(14);
    // Resultado
    int rhh = fy - hnRtE(24) - y;
    if (rhh > hnRtE(160)) {
        hnRtRet(p, mx, y, aw, rhh, 0xFF16212Cu, hnRtE(22));
        hnRtTexto(p, "Resultado", hnRtE(32), mx + hnRtE(26), y + hnRtE(22), aw / 2, FT_COR_VERDE, false);
        ftRtBotao(p, mx + aw - hnRtE(200), y + hnRtE(14), hnRtE(180), hnRtE(70), "Zerar", RT_BOTAO, 22, 4, hnRtE(30));
        char linhas[FT_CALC_LINHAS_MAX][128];
        for (int i = 0; i < FT_CALC_LINHAS_MAX; i++) linhas[i][0] = 0;
        int nl = ftCalcResultados(cat, linhas), ly = y + hnRtE(110), tam = hnRtE(34);
        for (int i = 0; i < nl && i < FT_CALC_LINHAS_MAX; i++) {
            int lim = (y + rhh - hnRtE(20) - ly) / (tam * 13 / 10);
            if (lim <= 0) break;
            ly += ftRtParagrafo(p, linhas[i], tam, mx + hnRtE(26), ly, aw - hnRtE(52), RT_BRANCO, lim) * (tam * 13 / 10) + hnRtE(10);
        }
        if (nl == 0) hnRtTexto(p, "Sem resultado.", hnRtE(32), mx + hnRtE(26), ly, aw, RT_CINZA, false);
    }
    hnRtAviso(p, fy);
    // Lista de unidades
    if (ftCalcListaAberta) {
        int total = ftCalcUnidadeTotal(cat);
        static const char* itens[256];
        if (total > 256) total = 256;
        for (int i = 0; i < total; i++) itens[i] = ftCalcUnidadeNome(cat, i);
        if (total > 0) ftRtFolha(p, W, H, "Escolha a unidade", itens, total, ftCalcListaSel, 45, -1);
    }
}

// ---------------------------------------------------------------- calculadora: cotações e ações
static void ftRtQuote(uint32_t* p, int W, int H, int y, int fy) {
    int grupo = ftCalcRecurso == 4 ? 1 : 0;
    if (ftQuoteGrupo != grupo || ftQuoteTotal <= 0) ftQuoteAbrir(grupo);
    if (ftQuoteTotal <= 0) return;
    if (ftQuoteSel < 0 || ftQuoteSel >= ftQuoteTotal) ftQuoteSel = 0;
    FtQuote* q = &ftQuotes[ftQuoteSel];
    int mx = hnRtE(28), gap = hnRtE(12), aw = W - 2 * mx;
    int dh = hnRtE(740);
    hnRtRet(p, mx, y, aw, dh, RT_CARTAO, hnRtE(24));
    int ix = mx + hnRtE(28), iw = aw - hnRtE(56);
    hnRtTexto(p, q->simbolo, hnRtE(52), ix, y + hnRtE(20), iw / 2, RT_BRANCO, false);
    hnRtTexto(p, q->nome, hnRtE(28), ix, y + hnRtE(90), iw, RT_CINZA, false);
    if (q->ok) {
        char v[96]; snprintf(v, sizeof(v), "R$ %s", q->preco);
        int tv = hnRtE(46), wv = medirLarguraTexto(v, tv);
        desenharTexto(p, v, tv, ix + iw - wv, y + hnRtE(18), RT_BRANCO);
        int wva = medirLarguraTexto(q->variacao, hnRtE(32));
        desenharTexto(p, q->variacao, hnRtE(32), ix + iw - wva, y + hnRtE(80), q->variacao[0] == '-' ? FT_COR_VERMELHO : FT_COR_VERDE);
    }
    else {
        hnRtTexto(p, q->baixando ? "Baixando..." : "Sem cotação", hnRtE(32), ix + iw / 2, y + hnRtE(26), iw / 2, FT_COR_AMARELO, false);
        if (q->erro) { char e[32]; snprintf(e, sizeof(e), "HTTP %d", q->erro); hnRtTexto(p, e, hnRtE(28), ix + iw / 2, y + hnRtE(80), iw / 2, FT_COR_VERMELHO, false); }
    }
    // Períodos
    int py = y + hnRtE(150), pg = hnRtE(10), pw = (iw - 3 * pg) / 4, ph = hnRtE(76);
    for (int i = 0; i < 4; i++) {
        char r[32];
        if (i == 3) snprintf(r, sizeof(r), "%dd", ftQuoteDias); else snprintf(r, sizeof(r), "%s", i == 0 ? "Dia" : i == 1 ? "Mês" : "Ano");
        ftRtBotao(p, ix + i * (pw + pg), py, pw, ph, r, i == ftQuotePeriodo ? RT_SELEC : RT_BOTAO, 48, i, hnRtE(30));
    }
    int gy = py + ph + hnRtE(16);
    if (ftQuotePeriodo == 3) {
        char de[32], ate[32], intervalo[96];
        if (ftQuoteInicioEpoch > 0) ftQuoteFormatarData(ftQuoteInicioEpoch, de, sizeof(de)); else snprintf(de, sizeof(de), "--/--/----");
        if (ftQuoteFimEpoch > 0) ftQuoteFormatarData(ftQuoteFimEpoch, ate, sizeof(ate)); else snprintf(ate, sizeof(ate), "--/--/----");
        snprintf(intervalo, sizeof(intervalo), "De %s até %s (Atualizar escolhe as datas)", de, ate);
        hnRtTexto(p, intervalo, hnRtE(24), ix, gy, iw, FT_COR_AMARELO, false);
        gy += hnRtE(40);
    }
    // Gráfico
    int gx = ix, gw = iw, gh = y + dh - hnRtE(24) - gy;
    hnRtRet(p, gx, gy, gw, gh, 0xFF0B1118u, hnRtE(14));
    for (int i = 1; i < 4; i++) hnRtRet(p, gx, gy + gh * i / 4, gw, 1, 0xFF24303Bu, 0);
    if (q->total >= 2) {
        double minimo = q->minimo, maximo = q->maximo;
        if (maximo - minimo < 0.0000001) maximo = minimo + 1.0;
        int n = q->total;
        uint32_t cor = q->pontos[n - 1] >= q->pontos[0] ? FT_COR_VERDE : FT_COR_VERMELHO;
        float px0 = 0, py0 = 0;
        for (int i = 0; i < n; i++) {
            float x = gx + hnRtE(12) + (float)(gw - hnRtE(24)) * i / (n - 1);
            float yv = gy + gh - hnRtE(20) - (float)((q->pontos[i] - minimo) * (gh - hnRtE(50)) / (maximo - minimo));
            if (i > 0) hnRtLinha(p, px0, py0, x, yv, hnRtE(4), cor);
            px0 = x; py0 = yv;
        }
        char txt[40];
        ftQuotePrecoTexto(maximo, txt, sizeof(txt)); desenharTexto(p, txt, hnRtE(24), gx + hnRtE(10), gy + hnRtE(8), RT_CINZA);
        ftQuotePrecoTexto(minimo, txt, sizeof(txt)); desenharTexto(p, txt, hnRtE(24), gx + hnRtE(10), gy + gh - hnRtE(34), RT_CINZA);
    }
    else hnRtTexto(p, q->baixando ? "Baixando gráfico..." : "Sem gráfico", hnRtE(30), gx, gy + gh / 2 - hnRtE(20), gw, q->baixando ? FT_COR_AMARELO : RT_CINZA, true);
    y += dh + gap;
    // Ações
    int bh = hnRtE(96), b3 = (aw - 2 * gap) / 3;
    ftRtBotao(p, mx, y, b3, bh, "Atualizar", RT_SELEC, 22, 1, hnRtE(32));
    ftRtBotao(p, mx + b3 + gap, y, b3, bh, "Copiar", RT_BOTAO, 22, 4, hnRtE(32));
    ftRtBotao(p, mx + 2 * (b3 + gap), y, b3, bh, "Lista", RT_BOTAO, 22, 3, hnRtE(32));
    y += bh + gap;
    if (ftQuoteAviso[0]) { hnRtTexto(p, ftQuoteAviso, hnRtE(26), mx, y, aw, FT_COR_AMARELO, false); y += hnRtE(44); }
    // Lista
    int ih = hnRtE(112), vis = (fy - hnRtE(16) - y + gap) / (ih + gap); if (vis < 1) vis = 1;
    static int off = 0;
    if (ftQuoteSel < off) off = ftQuoteSel;
    if (ftQuoteSel >= off + vis) off = ftQuoteSel - vis + 1;
    if (off > ftQuoteTotal - vis) off = ftQuoteTotal - vis;
    if (off < 0) off = 0;
    for (int k = 0; k < vis && off + k < ftQuoteTotal; k++) {
        int i = off + k, yy = y + k * (ih + gap);
        FtQuote* a = &ftQuotes[i];
        bool s = i == ftQuoteSel;
        hnRtRet(p, mx, yy, aw, ih, s ? 0xFF1E3550u : RT_CARTAO, hnRtE(20));
        hnRtTexto(p, a->simbolo, hnRtE(36), mx + hnRtE(26), yy + hnRtE(12), aw / 2, s ? 0xFF8FB8FFu : RT_BRANCO, false);
        hnRtTexto(p, a->nome, hnRtE(24), mx + hnRtE(26), yy + hnRtE(64), aw / 2, RT_CINZA, false);
        int dx = mx + aw - hnRtE(26);
        if (a->baixando) { int w = medirLarguraTexto("baixando", hnRtE(28)); desenharTexto(p, "baixando", hnRtE(28), dx - w, yy + hnRtE(38), FT_COR_AMARELO); }
        else if (a->ok) {
            char v[64]; snprintf(v, sizeof(v), "R$ %s", a->preco);
            int w = medirLarguraTexto(v, hnRtE(32)); desenharTexto(p, v, hnRtE(32), dx - w, yy + hnRtE(12), RT_BRANCO);
            w = medirLarguraTexto(a->variacao, hnRtE(26)); desenharTexto(p, a->variacao, hnRtE(26), dx - w, yy + hnRtE(62), a->variacao[0] == '-' ? FT_COR_VERMELHO : FT_COR_VERDE);
        }
        else { int w = medirLarguraTexto("sem dados", hnRtE(28)); desenharTexto(p, "sem dados", hnRtE(28), dx - w, yy + hnRtE(38), FT_COR_VERMELHO); }
        hnAlvoRegistrar(mx, yy, aw, ih, i, 47);
    }
    hnRtAviso(p, fy);
    // Menus (copiar/print, lista e busca)
    if (ftQuoteMenu != FT_QMENU_NENHUM) {
        static char rot[FT_QUOTE_MAX][96]; const char* itens[FT_QUOTE_MAX];
        int total = 0; const char* titulo = "Menu";
        if (ftQuoteMenu == FT_QMENU_COPIAR) {
            titulo = "Copiar ou print";
            const char* r[4] = { "Copiar título e valor", "Print da tela", "Abrir o teclado com o texto", "Voltar" };
            for (int i = 0; i < 4; i++) snprintf(rot[total++], 96, "%s", r[i]);
        }
        else if (ftQuoteMenu == FT_QMENU_OPCOES) {
            titulo = "Atualizar, buscar e lista";
            const char* r[6] = { "Atualizar", "Buscar e adicionar", "Remover o atual", "Subir na lista", "Descer na lista", "Voltar" };
            for (int i = 0; i < 6; i++) snprintf(rot[total++], 96, "%s", r[i]);
        }
        else {
            titulo = ftQuoteBuscaTexto;
            for (int i = 0; i < ftQuoteBuscaTotal && total < FT_QUOTE_MAX; i++) {
                const FtQuoteDef* d = &ftQuoteDefs[ftQuoteBuscaRes[i]];
                snprintf(rot[total++], 96, "%s - %s", d->simbolo, d->nome);
            }
        }
        for (int i = 0; i < total; i++) itens[i] = rot[i];
        if (total > 0) ftRtFolha(p, W, H, titulo, itens, total, ftQuoteMenuSel, 49, ftQuoteMenu == FT_QMENU_OPCOES ? 2 : -1);
    }
}

static void ftRtCalc(uint32_t* p, int W, int H) {
    int hh = hnRtCabecalho(p, ftCalcRecurso == 3 ? "Cotações" : ftCalcRecurso == 4 ? "Ações" : "Calculadora", NULL);
    int fy = hnRtRodape(p, NULL, "Voltar");
    int mx = hnRtE(28);
    static const char* abas[5] = { "Básica", "Conversão", "Financ.", "Cotações", "Ações" };
    int y = ftRtAbas(p, W, hh + hnRtE(20), abas, 5, ftCalcRecurso, 12);
    if (ftCalcRecurso >= 1) {
        if (ftCalcRecurso <= 2) ftRtCalcRecurso(p, W, H, y, fy);
        else ftRtQuote(p, W, H, y, fy);
        return;
    }
    // Visor
    int vh = hnRtE(250);
    hnRtRet(p, mx, y, W - 2 * mx, vh, RT_CARTAO, hnRtE(26));
    hnRtTexto(p, ftCalcExpr[0] ? ftCalcExpr : "Digite uma conta", hnRtE(36), mx + hnRtE(30), y + hnRtE(26), W - 2 * mx - hnRtE(170), RT_CINZA, false);
    hnRtTexto(p, ftCalcGraus ? "DEG" : "RAD", hnRtE(28), W - mx - hnRtE(120), y + hnRtE(28), hnRtE(100), RT_CINZA, false);
    if (ftCalc2nd) hnRtTexto(p, "2nd", hnRtE(28), W - mx - hnRtE(120), y + hnRtE(68), hnRtE(100), FT_COR_AMARELO, false);
    int tamR = hnRtE(96), wr = medirLarguraTexto(ftCalcResultado, tamR);
    while (wr > W - 2 * mx - hnRtE(60) && tamR > hnRtE(40)) { tamR -= hnRtE(6); wr = medirLarguraTexto(ftCalcResultado, tamR); }
    desenharTexto(p, ftCalcResultado, tamR, W - mx - hnRtE(30) - wr, y + vh - tamR - hnRtE(36), ftCalcResultado[0] == 'E' ? FT_COR_VERMELHO : RT_BRANCO);
    y += vh + hnRtE(24);
    // Teclas: as mesmas da tela deitada (e a mesma navegação pelo controle), redistribuídas na área de baixo.
    FtCalcTecla lista[FT_CALC_MAX_TECLAS];
    int n = ftCalcMontarTeclas(lista, FT_CALC_MAX_TECLAS);
    if (n <= 0) return;
    int x0 = lista[0].x, y0 = lista[0].y, x1 = lista[0].x + lista[0].w, y1 = lista[0].y + lista[0].h;
    for (int i = 1; i < n; i++) {
        if (lista[i].x < x0) x0 = lista[i].x;
        if (lista[i].y < y0) y0 = lista[i].y;
        if (lista[i].x + lista[i].w > x1) x1 = lista[i].x + lista[i].w;
        if (lista[i].y + lista[i].h > y1) y1 = lista[i].y + lista[i].h;
    }
    int aw = W - 2 * mx, ah = fy - hnRtE(24) - y;
    float sx = (float)aw / (x1 - x0), sy = (float)ah / (y1 - y0);
    for (int i = 0; i < n; i++) {
        FtCalcTecla* t = &lista[i];
        int kx = mx + (int)((t->x - x0) * sx), ky = y + (int)((t->y - y0) * sy), kw = (int)(t->w * sx), kh = (int)(t->h * sy);
        uint32_t cor = RT_BOTAO;
        if (t->tipo == FT_CT_IGUAL) cor = 0xFF1F7A4Du;
        else if (t->tipo == FT_CT_LIMPAR) cor = 0xFF6A2735u;
        else if (t->tipo == FT_CT_2ND || t->tipo == FT_CT_GRAU || t->tipo == FT_CT_CIENTIFICA) cor = 0xFF23384Du;
        if (i == ftCalcBotao) cor = RT_SELEC;
        int tam = kh * 2 / 5; if (tam > hnRtE(64)) tam = hnRtE(64);
        size_t len = strlen(t->rotulo); if (len > 3) tam = tam * 3 / 4;
        ftRtBotao(p, kx, ky, kw, kh, t->rotulo, cor, 11, i, tam);
    }
    hnRtAviso(p, fy);
}

void ferramentasRenderizarRetrato(uint32_t* p, int W, int H) {
    ftRtUltimoQuadro = frameContadorGlobal;
    ftRelogioAtualizar();   // timer e alarmes correm em qualquer tela
    switch (ftTela) {
        case FT_TELA_GRAVADOR: ftRtGravador(p, W, H); break;
        case FT_TELA_RELOGIO: ftRtRelogio(p, W, H); break;
        case FT_TELA_CALC: ftRtCalc(p, W, H); break;
        case FT_TELA_AFINADOR: ftRtAfinador(p, W, H); break;
        case FT_TELA_CAIXA: ftRtCaixa(p, W, H); break;
        case FT_TELA_TERMINAL: ftRtTerminal(p, W, H); break;
        case FT_TELA_QR: ftRtQr(p, W, H); break;
        case FT_TELA_CONTATOS: ftRtContatos(p, W, H); break;
        case FT_TELA_AGENDA: ftRtAgenda(p, W, H); break;
        default: ftRtMenu(p, W, H); break;
    }
}
#endif
