// Bloco de notas no estilo do Google Docs: página branca, títulos, listas, barra de ferramentas e
// abrir/salvar .txt, .md, .docx e .odt (o .docx sai com títulos em negrito e tamanhos de fonte).
// Cada linha de linhasNotepad é um parágrafo. Estilo no começo do texto: "# " título, "## " subtítulo,
// "- " lista (é assim que fica no .txt).
#include "bloco_de_notas.h"
#include "graphics.h"
#include "menu.h"
#include "explorar.h"
#include "miniz.h"
#include <orbis/Pad.h>
#include <orbis/libkernel.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <ctype.h>
#include <dirent.h>

int estadoNotepad = 0;
bool notepadSomenteLeitura = false;
char linhasNotepad[MAX_LINHAS][MAX_CHARS_LINHA];
int linhaSelecionada = 0;
int totalLinhasNotepad = 1; int scrollHorizontalNotepad = 0;

char pastaDestinoFinal[512] = "";
char nomeArquivo[256] = "";

extern int medirLarguraTexto(const char* texto, int tam);
bool hnTecladoAbrir(int32_t usuario, const char* titulo, int limite, const char* inicial);
int hnTecladoResultado(char* texto, int tam);

// ---------------------------------------------------------------- estado do editor
static bool npModificado = false, npFocoBarra = false, npMenuAberto = false;
static int npBarraSel = 0, npMenuSel = 0, npImeModo = 0, npTopo = 0;
static char npCopia[MAX_CHARS_LINHA] = "";
static char npDesfazer[MAX_CHARS_LINHA] = "";
static int npDesfazerLinha = -1, npDesfazerTipo = 0;   // 1 texto mudou, 2 parágrafo inserido, 3 parágrafo apagado
static uint64_t npSairEm = 0;
static char npAviso[160] = "";
static uint64_t npAvisoAte = 0;
static uint32_t npSeguraDesde = 0, npSeguraUlt = 0, npBotaoSegura = 0;

static uint64_t npMs() { return (uint64_t)sceKernelGetProcessTime() / 1000; }
static void npAvisar(const char* t) { snprintf(npAviso, sizeof(npAviso), "%s", t); npAvisoAte = npMs() + 3500; }

static void npLimparTudo() {
    memset(linhasNotepad, 0, sizeof(linhasNotepad));
    linhaSelecionada = 0; totalLinhasNotepad = 1; estadoNotepad = 0; scrollHorizontalNotepad = 0;
    npModificado = false; npFocoBarra = false; npMenuAberto = false; npImeModo = 0; npTopo = 0; npDesfazerLinha = -1; npSairEm = 0; npAviso[0] = 0;
}

void inicializarNotepad() {
    npLimparTudo();
    notepadSomenteLeitura = false;
    memset(nomeArquivo, 0, sizeof(nomeArquivo));
}

static void npAdicionarParagrafo(int* linha, const char* texto, int n) {
    if (*linha >= MAX_LINHAS) return;
    if (n >= MAX_CHARS_LINHA) n = MAX_CHARS_LINHA - 1;
    if (n < 0) n = 0;
    memcpy(linhasNotepad[*linha], texto, n);
    linhasNotepad[*linha][n] = 0;
    (*linha)++;
}
// Texto corrido -> parágrafos (quebra de linha separa; linha comprida demais é dividida).
static void npCarregarTexto(const char* t) {
    int linha = 0;
    const char* p = t;
    if ((unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) p += 3;
    while (*p && linha < MAX_LINHAS) {
        const char* fim = strchr(p, '\n'); if (!fim) fim = p + strlen(p);
        int n = (int)(fim - p);
        if (n > 0 && p[n - 1] == '\r') n--;
        while (n > MAX_CHARS_LINHA - 1 && linha < MAX_LINHAS) { npAdicionarParagrafo(&linha, p, MAX_CHARS_LINHA - 1); p += MAX_CHARS_LINHA - 1; n -= MAX_CHARS_LINHA - 1; }
        npAdicionarParagrafo(&linha, p, n);
        p = *fim ? fim + 1 : fim;
    }
    totalLinhasNotepad = linha ? linha : 1;
}

void abrirTextoNoNotepad(const char* textoCompleto) {
    npLimparTudo();
    notepadSomenteLeitura = true;
    npCarregarTexto(textoCompleto);
}

// ---------------------------------------------------------------- .docx e .odt
static int npEntidade(const char* c, char* saida) {
    if (!strncmp(c, "&amp;", 5)) { *saida = '&'; return 5; }
    if (!strncmp(c, "&lt;", 4)) { *saida = '<'; return 4; }
    if (!strncmp(c, "&gt;", 4)) { *saida = '>'; return 4; }
    if (!strncmp(c, "&quot;", 6)) { *saida = '"'; return 6; }
    if (!strncmp(c, "&apos;", 6)) { *saida = '\''; return 6; }
    return 0;
}
// Junta o texto de um parágrafo do XML: <w:t> (docx) ou o texto entre tags (odt).
static void npXmlTexto(const char* ini, const char* fim, bool docx, char* saida, int tam) {
    int n = 0;
    const char* p = ini;
    while (p < fim && n < tam - 4) {
        if (*p == '<') {
            const char* f = (const char*)memchr(p, '>', fim - p); if (!f) break;
            if (docx) {
                if (!strncmp(p, "<w:tab/", 7) || !strncmp(p, "<w:tab ", 7)) saida[n++] = '\t';
                else if (!strncmp(p, "<w:br/", 6) || !strncmp(p, "<w:br ", 6)) saida[n++] = ' ';
                else if ((!strncmp(p, "<w:t>", 5) || !strncmp(p, "<w:t ", 5)) && f[-1] != '/') {
                    const char* tf = strstr(f, "</w:t>"); if (!tf || tf > fim) tf = fim;
                    for (const char* c = f + 1; c < tf && n < tam - 4; ) {
                        int k = *c == '&' ? npEntidade(c, &saida[n]) : 0;
                        if (k) { n++; c += k; } else saida[n++] = *c++;
                    }
                    p = tf; continue;
                }
            }
            else {
                if (!strncmp(p, "<text:s", 7)) saida[n++] = ' ';
                else if (!strncmp(p, "<text:tab", 9)) saida[n++] = '\t';
                else if (!strncmp(p, "<text:line-break", 16)) saida[n++] = ' ';
            }
            p = f + 1;
            continue;
        }
        if (!docx) {
            int k = *p == '&' ? npEntidade(p, &saida[n]) : 0;
            if (k) { n++; p += k; continue; }
            saida[n++] = *p;
        }
        p++;
    }
    saida[n] = 0;
}
static bool npCarregarDocx(const char* caminho, bool docx) {
    mz_zip_archive z; memset(&z, 0, sizeof(z));
    if (!mz_zip_reader_init_file(&z, caminho, 0)) return false;
    size_t tam = 0;
    char* x = (char*)mz_zip_reader_extract_file_to_heap(&z, docx ? "word/document.xml" : "content.xml", &tam, 0);
    mz_zip_reader_end(&z);
    if (!x) return false;
    char* fimTudo = x + tam;
    int linha = 0;
    static char par[MAX_CHARS_LINHA * 2];
    static char junto[MAX_CHARS_LINHA];
    const char* p = x;
    while (p && p < fimTudo && linha < MAX_LINHAS) {
        if (docx) {
            const char* a = strstr(p, "<w:p");
            while (a && a < fimTudo && a[4] != '>' && a[4] != ' ' && a[4] != '/') a = strstr(a + 4, "<w:p");   // não confundir com <w:pPr>
            if (!a || a >= fimTudo) break;
            const char* abre = strchr(a, '>');
            if (!abre) break;
            if (abre[-1] == '/') { npAdicionarParagrafo(&linha, "", 0); p = abre + 1; continue; }
            const char* f = strstr(abre, "</w:p>");
            if (!f) f = fimTudo;
            npXmlTexto(abre, f, true, par, sizeof(par));
            const char* estilo = strstr(a, "w:pStyle w:val=\"");
            const char* prefixo = "";
            if (estilo && estilo < f) {
                estilo += 16;
                if (!strncasecmp(estilo, "Title", 5) || !strncasecmp(estilo, "Heading1", 8) || !strncasecmp(estilo, "Titulo1", 7) || !strncasecmp(estilo, "Ttulo1", 6)) prefixo = "# ";
                else if (!strncasecmp(estilo, "Heading", 7) || !strncasecmp(estilo, "Subtitle", 8) || !strncasecmp(estilo, "Titulo", 6) || !strncasecmp(estilo, "Ttulo", 5)) prefixo = "## ";
                else if (!strncasecmp(estilo, "List", 4)) prefixo = "- ";
            }
            const char* num = strstr(a, "<w:numPr>");
            if (!prefixo[0] && num && num < f) prefixo = "- ";
            int n = snprintf(junto, sizeof(junto), "%s%s", prefixo, par);
            npAdicionarParagrafo(&linha, junto, n < (int)sizeof(junto) ? n : (int)sizeof(junto) - 1);
            p = f + 6;
        }
        else {
            const char* ap = strstr(p, "<text:p"), *ah = strstr(p, "<text:h");
            const char* ini = ap && (!ah || ap < ah) ? ap : ah;
            if (!ini || ini >= fimTudo) break;
            bool titulo = ini == ah;
            const char* abre = strchr(ini, '>'); if (!abre) break;
            if (abre[-1] == '/') { npAdicionarParagrafo(&linha, "", 0); p = abre + 1; continue; }
            const char* f = strstr(abre, titulo ? "</text:h>" : "</text:p>"); if (!f) f = fimTudo;
            npXmlTexto(abre + 1, f, false, par, sizeof(par));
            bool item = false;
            for (const char* q = ini - 1; q > x && ini - q < 120; q--) if (!strncmp(q, "<text:list-item", 15)) { item = true; break; }
            const char* nivel1 = strstr(ini, "outline-level=\"1\"");
            const char* prefixo = titulo ? ((nivel1 && nivel1 < abre) ? "# " : "## ") : (item ? "- " : "");
            int n = snprintf(junto, sizeof(junto), "%s%s", prefixo, par);
            npAdicionarParagrafo(&linha, junto, n < (int)sizeof(junto) ? n : (int)sizeof(junto) - 1);
            p = f + 9;
        }
    }
    mz_free(x);
    totalLinhasNotepad = linha ? linha : 1;
    return true;
}
static void npXmlEscapar(const char* t, char* saida, int tam) {
    int n = 0;
    for (; *t && n < tam - 8; t++) {
        if (*t == '&') n += snprintf(saida + n, tam - n, "&amp;");
        else if (*t == '<') n += snprintf(saida + n, tam - n, "&lt;");
        else if (*t == '>') n += snprintf(saida + n, tam - n, "&gt;");
        else if (*t == '"') n += snprintf(saida + n, tam - n, "&quot;");
        else if ((unsigned char)*t >= 32 || *t == '\t') saida[n++] = *t;
    }
    saida[n] = 0;
}
// .docx mínimo que o Word, o Google Docs e o LibreOffice abrem: títulos em negrito e maiores, lista com marcador.
static bool npSalvarDocx(const char* caminho) {
    size_t cap = 4096 + (size_t)totalLinhasNotepad * (MAX_CHARS_LINHA * 6 + 200);
    char* doc = (char*)malloc(cap);
    if (!doc) return false;
    size_t n = (size_t)snprintf(doc, cap, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"><w:body>");
    static char esc[MAX_CHARS_LINHA * 6];
    static char texto[MAX_CHARS_LINHA + 8];
    for (int i = 0; i < totalLinhasNotepad && n < cap - 64; i++) {
        const char* t = linhasNotepad[i];
        const char* rpr = "";
        if (!strncmp(t, "# ", 2)) { rpr = "<w:rPr><w:b/><w:sz w:val=\"40\"/></w:rPr>"; snprintf(texto, sizeof(texto), "%s", t + 2); }
        else if (!strncmp(t, "## ", 3)) { rpr = "<w:rPr><w:b/><w:sz w:val=\"30\"/></w:rPr>"; snprintf(texto, sizeof(texto), "%s", t + 3); }
        else if (!strncmp(t, "- ", 2)) snprintf(texto, sizeof(texto), "\xE2\x80\xA2 %s", t + 2);
        else snprintf(texto, sizeof(texto), "%s", t);
        npXmlEscapar(texto, esc, sizeof(esc));
        n += (size_t)snprintf(doc + n, cap - n, "<w:p><w:r>%s<w:t xml:space=\"preserve\">%s</w:t></w:r></w:p>", rpr, esc);
    }
    n += (size_t)snprintf(doc + n, cap - n, "<w:sectPr/></w:body></w:document>");
    if (n >= cap) n = cap - 1;
    const char* tipos = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?><Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/><Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/word/document.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/></Types>";
    const char* rels = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?><Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"word/document.xml\"/></Relationships>";
    mz_zip_archive z; memset(&z, 0, sizeof(z));
    bool ok = mz_zip_writer_init_file(&z, caminho, 0) &&
        mz_zip_writer_add_mem(&z, "[Content_Types].xml", tipos, strlen(tipos), MZ_DEFAULT_COMPRESSION) &&
        mz_zip_writer_add_mem(&z, "_rels/.rels", rels, strlen(rels), MZ_DEFAULT_COMPRESSION) &&
        mz_zip_writer_add_mem(&z, "word/document.xml", doc, n, MZ_DEFAULT_COMPRESSION) &&
        mz_zip_writer_finalize_archive(&z);
    mz_zip_writer_end(&z);
    free(doc);
    if (!ok) remove(caminho);
    return ok;
}

static bool npTerminaCom(const char* s, const char* fim) { size_t a = strlen(s), b = strlen(fim); return a >= b && !strcasecmp(s + a - b, fim); }

// Abre o arquivo do HD para edição (.txt e texto em geral, .docx e .odt).
void editarArquivoExistente(const char* pasta, const char* arquivo) {
    inicializarNotepad();
    snprintf(pastaDestinoFinal, sizeof(pastaDestinoFinal), "%s", pasta);
    snprintf(nomeArquivo, sizeof(nomeArquivo), "%s", arquivo);
    char caminho[1024];
    int lenPasta = (int)strlen(pasta);
    snprintf(caminho, sizeof(caminho), "%s%s%s", pasta, (lenPasta > 0 && pasta[lenPasta - 1] == '/') ? "" : "/", arquivo);
    bool ok = false;
    if (npTerminaCom(arquivo, ".docx")) ok = npCarregarDocx(caminho, true);
    else if (npTerminaCom(arquivo, ".odt")) ok = npCarregarDocx(caminho, false);
    else {
        FILE* f = fopen(caminho, "rb");
        if (f) {
            fseek(f, 0, SEEK_END); long tam = ftell(f); fseek(f, 0, SEEK_SET);
            if (tam > 8L * 1024 * 1024) tam = 8L * 1024 * 1024;
            if (tam < 0) tam = 0;
            char* t = (char*)malloc(tam + 1);
            if (t) { size_t lido = fread(t, 1, tam, f); t[lido] = 0; npCarregarTexto(t); free(t); ok = true; }
            fclose(f);
        }
    }
    if (!ok) { snprintf(msgStatus, sizeof(msgStatus), "ERRO AO ABRIR O ARQUIVO"); msgTimer = 120; }
    notepadSomenteLeitura = false;
}

void salvarArquivoNotepad() {
    char caminho[1024];
    int lenPasta = (int)strlen(pastaDestinoFinal);
    const char* sep = (lenPasta > 0 && pastaDestinoFinal[lenPasta - 1] == '/') ? "" : "/";
    if (!strrchr(nomeArquivo, '.')) strncat(nomeArquivo, ".txt", sizeof(nomeArquivo) - strlen(nomeArquivo) - 1);
    if (npTerminaCom(nomeArquivo, ".odt")) snprintf(nomeArquivo + strlen(nomeArquivo) - 4, 6, ".docx");   // .odt é salvo como .docx
    snprintf(caminho, sizeof(caminho), "%s%s%s", pastaDestinoFinal, sep, nomeArquivo);
    bool ok;
    if (npTerminaCom(caminho, ".docx")) ok = npSalvarDocx(caminho);
    else {
        FILE* f = fopen(caminho, "w");
        ok = f != NULL;
        if (f) { for (int i = 0; i < totalLinhasNotepad; i++) fprintf(f, "%s\n", linhasNotepad[i]); ok = fclose(f) == 0; }
    }
    if (ok) { npModificado = false; char t[300]; snprintf(t, sizeof(t), "Salvo: %.200s", nomeArquivo); npAvisar(t); estadoNotepad = 0; }
    else npAvisar("Erro ao salvar o arquivo!");
}

void aplicarTextoNotepad(const char* textoDigitado) {
    // Teclado antigo (controle_virtual.cpp): ainda usado pelo painel duplo do Explorar.
    if (estadoNotepad == 1) {
        snprintf(nomeArquivo, sizeof(nomeArquivo), "%s", textoDigitado);
        nomeArquivo[strcspn(nomeArquivo, "\r\n")] = 0;
        if (nomeArquivo[0]) salvarArquivoNotepad();
        return;
    }
    snprintf(linhasNotepad[linhaSelecionada], MAX_CHARS_LINHA, "%s", textoDigitado);
    npModificado = true;
}

// ---------------------------------------------------------------- edição
static void npGuardarDesfazer(int tipo, int linha) { npDesfazerTipo = tipo; npDesfazerLinha = linha; snprintf(npDesfazer, sizeof(npDesfazer), "%s", linha >= 0 && linha < MAX_LINHAS ? linhasNotepad[linha] : ""); }
static void npInserir(int pos, const char* texto) {
    if (totalLinhasNotepad >= MAX_LINHAS) { npAvisar("Documento cheio."); return; }
    if (pos > totalLinhasNotepad) pos = totalLinhasNotepad;
    memmove(linhasNotepad[pos + 1], linhasNotepad[pos], (size_t)(totalLinhasNotepad - pos) * MAX_CHARS_LINHA);
    snprintf(linhasNotepad[pos], MAX_CHARS_LINHA, "%s", texto ? texto : "");
    totalLinhasNotepad++;
    npModificado = true;
}
static void npApagar(int pos) {
    if (totalLinhasNotepad <= 1) { linhasNotepad[0][0] = 0; npModificado = true; return; }
    memmove(linhasNotepad[pos], linhasNotepad[pos + 1], (size_t)(totalLinhasNotepad - pos - 1) * MAX_CHARS_LINHA);
    totalLinhasNotepad--;
    linhasNotepad[totalLinhasNotepad][0] = 0;
    if (linhaSelecionada >= totalLinhasNotepad) linhaSelecionada = totalLinhasNotepad - 1;
    npModificado = true;
}
// Estilo do parágrafo: 0 normal, 1 título, 2 subtítulo, 3 lista.
static int npEstilo(const char* t, const char** texto) {
    if (!strncmp(t, "# ", 2)) { if (texto) *texto = t + 2; return 1; }
    if (!strncmp(t, "## ", 3)) { if (texto) *texto = t + 3; return 2; }
    if (!strncmp(t, "- ", 2)) { if (texto) *texto = t + 2; return 3; }
    if (texto) *texto = t;
    return 0;
}
static const char* NP_PREFIXO[4] = { "", "# ", "## ", "- " };
static void npDefinirEstilo(int estilo) {
    const char* txt; npEstilo(linhasNotepad[linhaSelecionada], &txt);
    char t[MAX_CHARS_LINHA]; snprintf(t, sizeof(t), "%s", txt);
    npGuardarDesfazer(1, linhaSelecionada);
    snprintf(linhasNotepad[linhaSelecionada], MAX_CHARS_LINHA, "%s%s", NP_PREFIXO[estilo], t);
    npModificado = true;
}
static void npEditar(int32_t uId) {
    const char* txt; npEstilo(linhasNotepad[linhaSelecionada], &txt);
    if (hnTecladoAbrir(uId, "Paragrafo", 1000, txt)) npImeModo = 1;
}
static void npPedirNome(int32_t uId, const char* sugestao) {
    if (hnTecladoAbrir(uId, "Nome do arquivo (.txt, .md ou .docx)", 200, sugestao)) npImeModo = 2;
}
static void npSalvar(int32_t uId, bool comoDocx) {
    if (notepadSomenteLeitura) { npAvisar("Somente leitura."); return; }
    if (comoDocx) {
        char n[256]; snprintf(n, sizeof(n), "%s", nomeArquivo[0] ? nomeArquivo : "documento");
        char* ponto = strrchr(n, '.'); if (ponto) *ponto = 0;
        strncat(n, ".docx", sizeof(n) - strlen(n) - 1);
        npPedirNome(uId, n);
        return;
    }
    if (!nomeArquivo[0]) { npPedirNome(uId, "documento.txt"); return; }
    salvarArquivoNotepad();
}

// Barra de ferramentas e menu (Triângulo) têm as mesmas ações.
static const char* NP_ACOES[] = { "Salvar", "Salvar .docx", "Novo paragrafo", "Apagar paragrafo", "Normal", "Titulo", "Subtitulo", "Lista",
                                  "Copiar", "Colar", "Desfazer", "Fechar" };
#define NP_N ((int)(sizeof(NP_ACOES) / sizeof(NP_ACOES[0])))
static bool npAcao(int a, int32_t uId) {
    if (notepadSomenteLeitura && a != 8 && a != 11) { npAvisar("Arquivo somente leitura."); return false; }
    switch (a) {
    case 0: npSalvar(uId, false); break;
    case 1: npSalvar(uId, true); break;
    case 2: npGuardarDesfazer(2, linhaSelecionada + 1); npInserir(linhaSelecionada + 1, ""); linhaSelecionada++; npEditar(uId); break;
    case 3: npGuardarDesfazer(3, linhaSelecionada); npApagar(linhaSelecionada); npAvisar("Paragrafo apagado (Desfazer volta)."); break;
    case 4: case 5: case 6: case 7: npDefinirEstilo(a - 4); break;
    case 8: snprintf(npCopia, sizeof(npCopia), "%s", linhasNotepad[linhaSelecionada]); npAvisar("Paragrafo copiado."); break;
    case 9: if (npCopia[0]) { npGuardarDesfazer(2, linhaSelecionada + 1); npInserir(linhaSelecionada + 1, npCopia); linhaSelecionada++; } else npAvisar("Nada copiado."); break;
    case 10:
        if (npDesfazerLinha < 0) { npAvisar("Nada para desfazer."); break; }
        if (npDesfazerTipo == 1) snprintf(linhasNotepad[npDesfazerLinha], MAX_CHARS_LINHA, "%s", npDesfazer);
        else if (npDesfazerTipo == 2) { linhaSelecionada = npDesfazerLinha; npApagar(npDesfazerLinha); }
        else if (npDesfazerTipo == 3) { npInserir(npDesfazerLinha, npDesfazer); linhaSelecionada = npDesfazerLinha; }
        npDesfazerLinha = -1; npModificado = true; npAvisar("Desfeito.");
        break;
    case 11: return true;
    }
    return false;
}

// Controles do editor (controle.cpp chama com a tela em MENU_NOTEPAD). Devolve true para sair.
bool notepadControles(uint32_t botoes, uint32_t antigos, int32_t uId) {
    if (npImeModo) {
        static char t[MAX_CHARS_LINHA * 4];
        int r = hnTecladoResultado(t, sizeof(t));
        if (r < 0) return false;
        int modo = npImeModo; npImeModo = 0;
        if (r != 1) return false;
        if (modo == 1) {
            // Cada linha digitada vira um parágrafo; o estilo do parágrafo atual continua.
            int est = npEstilo(linhasNotepad[linhaSelecionada], NULL);
            npGuardarDesfazer(1, linhaSelecionada);
            char* p = t; int alvo = linhaSelecionada; bool primeiro = true;
            static char par[MAX_CHARS_LINHA];
            while (p) {
                char* nl = strchr(p, '\n'); if (nl) *nl = 0;
                size_t n = strlen(p); if (n && p[n - 1] == '\r') p[n - 1] = 0;
                snprintf(par, sizeof(par), "%s%s", primeiro ? NP_PREFIXO[est] : (est == 3 ? "- " : ""), p);
                if (primeiro) snprintf(linhasNotepad[alvo], MAX_CHARS_LINHA, "%s", par);
                else { npInserir(alvo + 1, par); alvo++; }
                primeiro = false;
                p = nl ? nl + 1 : NULL;
            }
            linhaSelecionada = alvo;
            npModificado = true;
        }
        else if (modo == 2) {
            t[strcspn(t, "\r\n")] = 0;
            if (!t[0]) { npAvisar("O nome nao pode ser vazio."); return false; }
            for (char* c = t; *c; c++) if (*c == '/' || *c == '\\' || *c == ':') *c = '_';
            snprintf(nomeArquivo, sizeof(nomeArquivo), "%s", t);
            if (!pastaDestinoFinal[0]) snprintf(pastaDestinoFinal, sizeof(pastaDestinoFinal), "/data/HyperNeiva/notas");
            salvarArquivoNotepad();
        }
        return false;
    }
    uint32_t novos = botoes & ~antigos;
    // Repetição ao segurar Cima/Baixo (documentos longos).
    uint32_t setas = botoes & (ORBIS_PAD_BUTTON_UP | ORBIS_PAD_BUTTON_DOWN);
    uint32_t agora = (uint32_t)npMs();
    if (setas && setas == npBotaoSegura) {
        if (agora - npSeguraDesde > 450 && agora - npSeguraUlt > 70) { novos |= setas; npSeguraUlt = agora; }
    }
    else { npBotaoSegura = setas; npSeguraDesde = agora; npSeguraUlt = agora; }

    if (npMenuAberto) {
        if (novos & ORBIS_PAD_BUTTON_UP) npMenuSel = (npMenuSel + NP_N - 1) % NP_N;
        if (novos & ORBIS_PAD_BUTTON_DOWN) npMenuSel = (npMenuSel + 1) % NP_N;
        if (novos & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_TRIANGLE)) { npMenuAberto = false; return false; }
        if (novos & ORBIS_PAD_BUTTON_CROSS) { npMenuAberto = false; return npAcao(npMenuSel, uId); }
        return false;
    }
    if (novos & ORBIS_PAD_BUTTON_CIRCLE) {
        if (npFocoBarra) { npFocoBarra = false; return false; }
        if (npModificado && !notepadSomenteLeitura && npMs() - npSairEm > 3000) { npSairEm = npMs(); npAvisar("Nao salvo! O de novo sai sem salvar (Quadrado salva)."); return false; }
        return true;
    }
    if (novos & ORBIS_PAD_BUTTON_TRIANGLE) { npMenuAberto = true; npMenuSel = 0; return false; }
    if (novos & ORBIS_PAD_BUTTON_SQUARE) { npSalvar(uId, false); return false; }
    if (npFocoBarra) {
        if (novos & ORBIS_PAD_BUTTON_LEFT) npBarraSel = (npBarraSel + NP_N - 1) % NP_N;
        if (novos & ORBIS_PAD_BUTTON_RIGHT) npBarraSel = (npBarraSel + 1) % NP_N;
        if (novos & ORBIS_PAD_BUTTON_DOWN) npFocoBarra = false;
        if (novos & ORBIS_PAD_BUTTON_CROSS) return npAcao(npBarraSel, uId);
        return false;
    }
    if (novos & ORBIS_PAD_BUTTON_UP) { if (linhaSelecionada > 0) linhaSelecionada--; else if (!notepadSomenteLeitura) npFocoBarra = true; }
    if (novos & ORBIS_PAD_BUTTON_DOWN) {
        if (linhaSelecionada < totalLinhasNotepad - 1) linhaSelecionada++;
        else if (!notepadSomenteLeitura && linhasNotepad[linhaSelecionada][0] && totalLinhasNotepad < MAX_LINHAS) { npInserir(totalLinhasNotepad, ""); linhaSelecionada++; }
    }
    if (novos & ORBIS_PAD_BUTTON_L1) { linhaSelecionada -= 10; if (linhaSelecionada < 0) linhaSelecionada = 0; }
    if (novos & ORBIS_PAD_BUTTON_R1) { linhaSelecionada += 10; if (linhaSelecionada >= totalLinhasNotepad) linhaSelecionada = totalLinhasNotepad - 1; }
    if ((novos & ORBIS_PAD_BUTTON_CROSS) && !notepadSomenteLeitura) npEditar(uId);
    if ((novos & ORBIS_PAD_BUTTON_R2) && !notepadSomenteLeitura) npAcao(2, uId);
    return false;
}

// ---------------------------------------------------------------- desenho
static void npRet(uint32_t* p, int x, int y, int w, int h, uint32_t cor) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > 1920) w = 1920 - x;
    if (y + h > 1080) h = 1080 - y;
    for (int yy = 0; yy < h; yy++) { uint32_t* l = p + (y + yy) * 1920 + x; for (int xx = 0; xx < w; xx++) l[xx] = cor; }
}
// Quebra o parágrafo em linhas que cabem em 'largura' (por palavras). Devolve quantas linhas.
static int npQuebrar(const char* t, int tam, int largura, int* inicios, int* tamanhos, int max) {
    int n = 0, len = (int)strlen(t), ini = 0;
    if (!len) { inicios[0] = 0; tamanhos[0] = 0; return 1; }
    static char buf[MAX_CHARS_LINHA];
    while (ini < len && n < max) {
        int melhor = -1, fim = ini;
        while (fim <= len) {
            int prox = fim;
            while (prox < len && t[prox] != ' ') prox++;
            memcpy(buf, t + ini, prox - ini); buf[prox - ini] = 0;
            if (melhor >= 0 && medirLarguraTexto(buf, tam) > largura) break;
            if (melhor < 0 && medirLarguraTexto(buf, tam) > largura) break;
            melhor = prox;
            if (prox >= len) break;
            fim = prox + 1;
        }
        if (melhor <= ini) {   // palavra maior que a linha: corta por letras
            int k = ini + 1;
            while (k < len) { memcpy(buf, t + ini, k - ini + 1); buf[k - ini + 1] = 0; if (medirLarguraTexto(buf, tam) > largura) break; k++; }
            while (k < len && (t[k] & 0xC0) == 0x80) k++;   // não corta no meio de uma letra acentuada
            melhor = k;
        }
        inicios[n] = ini; tamanhos[n] = melhor - ini; n++;
        ini = melhor;
        while (ini < len && t[ini] == ' ') ini++;
    }
    return n ? n : 1;
}
static void npTamanho(int estilo, int* tam, int* altura) {
    if (estilo == 1) { *tam = 44; *altura = 64; }
    else if (estilo == 2) { *tam = 34; *altura = 52; }
    else { *tam = 26; *altura = 40; }
}
// Altura do parágrafo na página (linhas + espaço depois).
static int npAlturaParagrafo(int i, int largura) {
    const char* txt; int est = npEstilo(linhasNotepad[i], &txt);
    int tam, alt; npTamanho(est, &tam, &alt);
    int ini[64], tm[64];
    int n = npQuebrar(txt, tam, largura - (est == 3 ? 40 : 0), ini, tm, 64);
    return n * alt + (est == 1 ? 22 : est == 2 ? 14 : 10);
}

void renderizarNotepad(uint32_t* p) {
    const uint32_t FUNDO = 0xFFF1F3F4, BRANCO = 0xFFFFFFFF, TEXTO = 0xFF202124, CINZA = 0xFF5F6368, AZUL = 0xFF1A73E8, SEL = 0xFFE8F0FE;
    npRet(p, 0, 0, 1920, 1080, FUNDO);
    // Cabeçalho: ícone, nome e estado.
    npRet(p, 0, 0, 1920, 70, BRANCO);
    npRet(p, 30, 14, 34, 42, AZUL);
    for (int k = 0; k < 4; k++) npRet(p, 37, 24 + k * 7, 20, 3, BRANCO);
    char titulo[300]; snprintf(titulo, sizeof(titulo), "%s", nomeArquivo[0] ? nomeArquivo : "Documento sem titulo");
    desenharTexto(p, titulo, 28, 80, 20, TEXTO);
    const char* estado = notepadSomenteLeitura ? "Somente leitura" : npModificado ? "Alteracoes nao salvas" : "Tudo salvo";
    desenharTexto(p, estado, 18, 80 + medirLarguraTexto(titulo, 28) + 30, 28, CINZA);
    // Barra de ferramentas.
    npRet(p, 20, 78, 1880, 54, 0xFFEDF2FA);
    int bx = 34;
    for (int i = 0; i < NP_N; i++) {
        int w = medirLarguraTexto(NP_ACOES[i], 20) + 26;
        bool s = npFocoBarra && i == npBarraSel;
        if (s) npRet(p, bx, 84, w, 42, 0xFFD3E3FD);
        desenharTexto(p, NP_ACOES[i], 20, bx + 13, 94, s ? AZUL : (notepadSomenteLeitura && i != 8 && i != 11 ? 0xFFB0B4B9 : TEXTO));
        bx += w + 6;
        if (i == 1 || i == 3 || i == 7 || i == 9) { npRet(p, bx, 90, 1, 30, 0xFFC4C7C5); bx += 7; }
    }
    // Página.
    const int px = 410, pw = 1100, margem = 90, largura = pw - margem * 2, topoPag = 150, baseVis = 1030;
    if (linhaSelecionada >= totalLinhasNotepad) linhaSelecionada = totalLinhasNotepad - 1;
    if (linhaSelecionada < 0) linhaSelecionada = 0;
    if (npTopo > linhaSelecionada) npTopo = linhaSelecionada;
    for (;;) {   // o parágrafo escolhido aparece inteiro
        int y = topoPag + 70;
        for (int i = npTopo; i <= linhaSelecionada && i < totalLinhasNotepad; i++) y += npAlturaParagrafo(i, largura);
        if (y <= baseVis - 20 || npTopo >= linhaSelecionada) break;
        npTopo++;
    }
    npRet(p, px + 4, topoPag + 4, pw, 1080 - topoPag, 0xFFDADCE0);
    npRet(p, px, topoPag, pw, 1080 - topoPag, BRANCO);
    int y = topoPag + 70;
    static char linha[MAX_CHARS_LINHA];
    for (int i = npTopo; i < totalLinhasNotepad && y < baseVis; i++) {
        const char* txt; int est = npEstilo(linhasNotepad[i], &txt);
        int tam, alt; npTamanho(est, &tam, &alt);
        int recuo = est == 3 ? 40 : 0;
        int ini[64], tm[64];
        int n = npQuebrar(txt, tam, largura - recuo, ini, tm, 64);
        int h = n * alt;
        bool s = i == linhaSelecionada && !npFocoBarra;
        if (s) { npRet(p, px + margem - 14, y - 6, largura + 28, h + 6, SEL); npRet(p, px + margem - 14, y - 6, 4, h + 6, AZUL); }
        if (est == 3) npRet(p, px + margem + 12, y + alt / 2 - 6, 9, 9, TEXTO);
        for (int k = 0; k < n && y + k * alt < baseVis; k++) {
            memcpy(linha, txt + ini[k], tm[k]); linha[tm[k]] = 0;
            int lx = px + margem + recuo, ly = y + k * alt + (alt - tam) / 2 - 4;
            desenharTexto(p, linha, tam, lx, ly, TEXTO);
            if (est == 1 || est == 2) desenharTexto(p, linha, tam, lx + 1, ly, TEXTO);   // negrito
            if (s && k == n - 1 && !notepadSomenteLeitura && ((npMs() / 500) & 1)) npRet(p, lx + medirLarguraTexto(linha, tam) + 3, ly + 2, 3, tam + 4, AZUL);
        }
        if (!txt[0] && totalLinhasNotepad == 1) desenharTexto(p, "Comece a escrever: X edita o paragrafo", 26, px + margem, y, 0xFFB0B4B9);
        y += npAlturaParagrafo(i, largura);
    }
    // Lateral: contagem e dicas.
    int palavras = 0, letras = 0;
    for (int i = 0; i < totalLinhasNotepad; i++) {
        bool dentro = false;
        for (const char* c = linhasNotepad[i]; *c; c++) { if ((*c & 0xC0) != 0x80) letras++; if (*c == ' ' || *c == '\t') dentro = false; else if (!dentro) { dentro = true; palavras++; } }
    }
    char info[160];
    snprintf(info, sizeof(info), "%d palavras", palavras); desenharTexto(p, info, 22, 1560, 170, CINZA);
    snprintf(info, sizeof(info), "%d caracteres", letras); desenharTexto(p, info, 22, 1560, 204, CINZA);
    snprintf(info, sizeof(info), "Paragrafo %d de %d", linhaSelecionada + 1, totalLinhasNotepad); desenharTexto(p, info, 22, 1560, 238, CINZA);
    const char* dicas[] = { "X  editar paragrafo", "R2  novo paragrafo", "Cima no topo: barra", "Triangulo: menu", "(ou segure OK)", "Quadrado  salvar", "L1/R1  pular 10", "O  sair" };
    for (int i = 0; i < 8; i++) desenharTexto(p, dicas[i], 20, 1560, 320 + i * 32, CINZA);
    desenharTexto(p, pastaDestinoFinal, 16, 30, 1050, CINZA);
    // Menu do Triângulo.
    if (npMenuAberto) {
        int mx = 60, my = 160, mw = 320, mh = 20 + NP_N * 52;
        npRet(p, mx + 4, my + 4, mw, mh, 0xFFBDC1C6);
        npRet(p, mx, my, mw, mh, BRANCO);
        for (int i = 0; i < NP_N; i++) {
            if (i == npMenuSel) npRet(p, mx, my + 10 + i * 52, mw, 52, 0xFFE8F0FE);
            desenharTexto(p, NP_ACOES[i], 24, mx + 24, my + 22 + i * 52, i == npMenuSel ? AZUL : TEXTO);
        }
    }
    if (npAviso[0] && npMs() < npAvisoAte) {
        int w = medirLarguraTexto(npAviso, 22) + 40;
        npRet(p, (1920 - w) / 2, 980, w, 50, 0xFF323232);
        desenharTexto(p, npAviso, 22, (1920 - w) / 2 + 20, 992, BRANCO);
    }
}
