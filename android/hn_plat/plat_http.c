// hn_plat: HTTP do PS4 (sceHttp*, sceHttps*, sceSsl*, sceNet*) sobre libcurl.
// Modelo do PS4: modelo (template) -> conexão -> pedido; cada id aceita os ajustes (prazos,
// redirecionamento, cabeçalhos) e o pedido herda do modelo. sceHttpSendRequest volta quando os
// cabeçalhos da resposta final chegaram; sceHttpReadData entrega o corpo em partes, sem esperar o fim.
// HTTPS: verifica com os certificados do Android, a não ser que o app tenha posto o callback de SSL
// (no PS4 ele serve para aceitar certificado inválido: IPTV, servidores próprios).
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "hn_plat.h"
#include <curl/curl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

#define HN_HTTP_MAX 256
#define HN_ERR_GERAL ((int)0x80431001u)
#define HN_ERR_ABORTADO ((int)0x80431080u)
#define HN_ERR_TEMPO ((int)0x804310A0u)
#define HN_ERR_REDE ((int)0x80431063u)

enum { HN_TPL = 1, HN_CONN, HN_REQ };
typedef struct HnHttp {
    int tipo; bool usado; int pai;
    // ajustes (-1 = herda)
    int redirecionar; int pularSsl; long conectarMs, receberMs, enviarMs;
    char* agente;
    struct curl_slist* cabecalhos;
    // conexão
    char* base;           // esquema://servidor:porta
    // pedido
    char* url; char* metodo; long long tamanhoEnvio;
    CURL* easy; CURLM* multi;
    char* envio; size_t envioTam;
    unsigned char* corpo; size_t corpoIni, corpoQtd, corpoCap;
    char* resposta; size_t respostaTam, respostaCap;   // cabeçalhos da resposta final
    bool cabecalhosProntos, terminou, pausado, abortar; int erro; long status;
} HnHttp;

static HnHttp hnHttp[HN_HTTP_MAX];
static pthread_mutex_t hnHttpTrava = PTHREAD_MUTEX_INITIALIZER;
static char hnCaPath[256] = "";

static char* hnDup(const char* s) { if (!s) return NULL; size_t n = strlen(s); char* d = (char*)malloc(n + 1); if (d) memcpy(d, s, n + 1); return d; }
static HnHttp* hnObj(int id) { return (id >= 1 && id <= HN_HTTP_MAX && hnHttp[id - 1].usado) ? &hnHttp[id - 1] : NULL; }
static int hnNovo(int tipo, int pai) {
    pthread_mutex_lock(&hnHttpTrava);
    for (int i = 0; i < HN_HTTP_MAX; i++) if (!hnHttp[i].usado) {
        memset(&hnHttp[i], 0, sizeof(HnHttp));
        hnHttp[i].usado = true; hnHttp[i].tipo = tipo; hnHttp[i].pai = pai;
        hnHttp[i].redirecionar = -1; hnHttp[i].pularSsl = -1; hnHttp[i].conectarMs = hnHttp[i].receberMs = hnHttp[i].enviarMs = -1;
        pthread_mutex_unlock(&hnHttpTrava);
        return i + 1;
    }
    pthread_mutex_unlock(&hnHttpTrava);
    return HN_ERR_GERAL;
}
// Valor efetivo: o do próprio objeto ou o do primeiro antepassado que definiu.
#define HERDA(campo, padrao) ({ __typeof__(o->campo) _v = (padrao); for (HnHttp* _p = o; _p; _p = hnObj(_p->pai)) if (_p->campo >= 0) { _v = _p->campo; break; } _v; })

int sceHttpInit(int memoria, int ssl, size_t pool) {
    (void)memoria; (void)ssl; (void)pool;
    static bool iniciado = false;
    if (!iniciado) {
        curl_global_init(CURL_GLOBAL_ALL);
        FILE* f = fopen("/system/etc/security/cacerts", "r");
        if (f) { fclose(f); snprintf(hnCaPath, sizeof(hnCaPath), "/system/etc/security/cacerts"); }
        iniciado = true;
    }
    return 1;
}
int sceHttpTerm(int ctx) { (void)ctx; return 0; }
int sceSslInit(size_t pool) { (void)pool; return 1; }
int sceSslTerm(int id) { (void)id; return 0; }
int sceNetInit(void) { return 0; }
int sceNetPoolCreate(const char* nome, int tam, int flags) { (void)nome; (void)tam; (void)flags; return 1; }
int sceNetPoolDestroy(int id) { (void)id; return 0; }

int sceHttpCreateTemplate(int ctx, const char* agente, int versao, int proxy) {
    (void)ctx; (void)versao; (void)proxy;
    int id = hnNovo(HN_TPL, 0);
    if (id > 0) hnHttp[id - 1].agente = hnDup(agente);
    return id;
}
int sceHttpCreateConnectionWithURL(int tpl, const char* url, bool keepAlive) {
    (void)keepAlive;
    int id = hnNovo(HN_CONN, tpl);
    if (id > 0) {
        // guarda esquema://servidor:porta
        char base[1024]; snprintf(base, sizeof(base), "%s", url ? url : "");
        char* p = strstr(base, "://"); if (p) { char* barra = strchr(p + 3, '/'); if (barra) *barra = 0; }
        hnHttp[id - 1].base = hnDup(base);
    }
    return id;
}
int sceHttpCreateConnection(int tpl, const char* servidor, const char* esquema, uint16_t porta, int keepAlive) {
    (void)keepAlive;
    char u[600]; snprintf(u, sizeof(u), "%s://%s:%u", esquema ? esquema : "http", servidor ? servidor : "", (unsigned)porta);
    return sceHttpCreateConnectionWithURL(tpl, u, true);
}
static const char* hnMetodo(int m) {
    static const char* nomes[] = { "GET", "POST", "HEAD", "OPTIONS", "PUT", "DELETE", "TRACE", "CONNECT" };
    return (m >= 0 && m < 8) ? nomes[m] : "GET";
}
static int hnCriarPedido(int conn, const char* metodo, const char* url, long long tamanho) {
    int id = hnNovo(HN_REQ, conn);
    if (id <= 0) return id;
    HnHttp* o = &hnHttp[id - 1];
    o->metodo = hnDup(metodo); o->tamanhoEnvio = tamanho;
    HnHttp* c = hnObj(conn);
    if (url && strstr(url, "://")) o->url = hnDup(url);
    else { char u[4096]; snprintf(u, sizeof(u), "%s%s", c && c->base ? c->base : "", url ? url : "/"); o->url = hnDup(u); }
    return id;
}
int sceHttpCreateRequestWithURL(int conn, int metodo, const char* url, unsigned long long tamanho) { return hnCriarPedido(conn, hnMetodo(metodo), url, (long long)tamanho); }
int sceHttpCreateRequestWithURL2(int conn, const char* metodo, const char* url, uint64_t tamanho) { return hnCriarPedido(conn, metodo, url, (long long)tamanho); }
int sceHttpCreateRequest(int conn, int metodo, const char* caminho, uint64_t tamanho) { return hnCriarPedido(conn, hnMetodo(metodo), caminho, (long long)tamanho); }
int sceHttpCreateRequest2(int conn, const char* metodo, const char* caminho, uint64_t tamanho) { return hnCriarPedido(conn, metodo, caminho, (long long)tamanho); }

int sceHttpAddRequestHeader(int id, const char* nome, const char* valor, int modo) {
    HnHttp* o = hnObj(id); if (!o || !nome) return HN_ERR_GERAL;
    char linha[4096]; snprintf(linha, sizeof(linha), "%s: %s", nome, valor ? valor : "");
    if (modo == 0) {   // substitui: tira o anterior com o mesmo nome
        struct curl_slist* nova = NULL; size_t n = strlen(nome);
        for (struct curl_slist* s = o->cabecalhos; s; s = s->next) if (!(strncasecmp(s->data, nome, n) == 0 && s->data[n] == ':')) nova = curl_slist_append(nova, s->data);
        curl_slist_free_all(o->cabecalhos); o->cabecalhos = nova;
    }
    o->cabecalhos = curl_slist_append(o->cabecalhos, linha);
    return 0;
}
int sceHttpRemoveRequestHeader(int id, const char* nome) { return sceHttpAddRequestHeader(id, nome, NULL, 0) == 0 ? 0 : HN_ERR_GERAL; }
int sceHttpSetRequestContentLength(int id, uint64_t tamanho) { HnHttp* o = hnObj(id); if (!o) return HN_ERR_GERAL; o->tamanhoEnvio = (long long)tamanho; return 0; }
int sceHttpSetAutoRedirect(int id, int ligar) { HnHttp* o = hnObj(id); if (!o) return HN_ERR_GERAL; o->redirecionar = ligar ? 1 : 0; return 0; }
int sceHttpGetAutoRedirect(int id, int* ligado) { HnHttp* o = hnObj(id); if (!o) return HN_ERR_GERAL; if (ligado) *ligado = HERDA(redirecionar, 1); return 0; }
int sceHttpSetConnectTimeOut(int id, unsigned int us) { HnHttp* o = hnObj(id); if (!o) return HN_ERR_GERAL; o->conectarMs = us / 1000; return 0; }
int sceHttpSetRecvTimeOut(int id, unsigned int us) { HnHttp* o = hnObj(id); if (!o) return HN_ERR_GERAL; o->receberMs = us / 1000; return 0; }
int sceHttpSetSendTimeOut(int id, unsigned int us) { HnHttp* o = hnObj(id); if (!o) return HN_ERR_GERAL; o->enviarMs = us / 1000; return 0; }
int sceHttpSetResolveTimeOut(int id, unsigned int us) { (void)us; return hnObj(id) ? 0 : HN_ERR_GERAL; }
int sceHttpSetResponseHeaderMaxSize(int id, size_t tam) { (void)tam; return hnObj(id) ? 0 : HN_ERR_GERAL; }
int sceHttpsSetSslCallback(int id, void* cb, void* arg) { (void)arg; HnHttp* o = hnObj(id); if (!o) return HN_ERR_GERAL; o->pularSsl = cb ? 1 : 0; return 0; }
int sceHttpsDisableOption(int id, unsigned int flags) { HnHttp* o = hnObj(id); if (!o) return HN_ERR_GERAL; if (flags) o->pularSsl = 1; return 0; }
int sceHttpsEnableOption(int id, unsigned int flags) { (void)flags; return hnObj(id) ? 0 : HN_ERR_GERAL; }
int sceHttpsLoadCert(int id, int n, void* lista, void* cert, void* chave) { (void)id; (void)n; (void)lista; (void)cert; (void)chave; return 0; }
int sceHttpGetLastErrno(int id, int* e) { HnHttp* o = hnObj(id); if (e) *e = o ? o->erro : 0; return 0; }
int sceHttpSetNonblock(int id, int ligar) { (void)ligar; return hnObj(id) ? 0 : HN_ERR_GERAL; }

// ---------------------------------------------------------------- transferência
static size_t hnCabecalho(char* d, size_t t, size_t n, void* u) {
    HnHttp* o = (HnHttp*)u; size_t total = t * n;
    if (total >= 5 && !strncmp(d, "HTTP/", 5)) { o->respostaTam = 0; o->cabecalhosProntos = false; }   // nova resposta (redirecionamento)
    if (o->respostaTam + total + 1 > o->respostaCap) {
        size_t cap = (o->respostaTam + total + 1) * 2; char* r = (char*)realloc(o->resposta, cap);
        if (!r) return 0;
        o->resposta = r; o->respostaCap = cap;
    }
    memcpy(o->resposta + o->respostaTam, d, total); o->respostaTam += total; o->resposta[o->respostaTam] = 0;
    if (total <= 2 && (d[0] == '\r' || d[0] == '\n')) {   // fim do bloco de cabeçalhos
        long st = 0; curl_easy_getinfo(o->easy, CURLINFO_RESPONSE_CODE, &st);
        // Resposta 1xx (100 Continue) ou redirecionamento que o curl vai seguir: ainda não é a final.
        bool temLocal = strcasestr(o->resposta, "\nlocation:") != NULL;
        bool segue = st >= 300 && st < 400 && temLocal && HERDA(redirecionar, 1);
        if (st >= 200 && !segue) { o->status = st; o->cabecalhosProntos = true; }
    }
    return total;
}
static size_t hnCorpo(char* d, size_t t, size_t n, void* u) {
    HnHttp* o = (HnHttp*)u; size_t total = t * n;
    if (o->abortar) return 0;
    if (o->corpoQtd > 4u << 20) { o->pausado = true; return CURL_WRITEFUNC_PAUSE; }   // o app não está lendo: espera
    if (o->corpoIni && o->corpoIni + o->corpoQtd + total > o->corpoCap) { memmove(o->corpo, o->corpo + o->corpoIni, o->corpoQtd); o->corpoIni = 0; }
    if (o->corpoIni + o->corpoQtd + total > o->corpoCap) {
        size_t cap = (o->corpoQtd + total) * 2 + 65536; unsigned char* c = (unsigned char*)realloc(o->corpo, cap);
        if (!c) return 0;
        o->corpo = c; o->corpoCap = cap;
    }
    memcpy(o->corpo + o->corpoIni + o->corpoQtd, d, total); o->corpoQtd += total;
    o->cabecalhosProntos = true;
    return total;
}
// Avança a transferência por até 'ms'; devolve false quando terminou.
static bool hnBombear(HnHttp* o, int ms) {
    if (o->terminou) return false;
    int rodando = 0;
    curl_multi_perform(o->multi, &rodando);
    if (rodando) { curl_multi_poll(o->multi, NULL, 0, ms, NULL); curl_multi_perform(o->multi, &rodando); }
    CURLMsg* m; int q;
    while ((m = curl_multi_info_read(o->multi, &q))) if (m->msg == CURLMSG_DONE) {
        o->terminou = true;
        CURLcode r = m->data.result;
        if (r != CURLE_OK) o->erro = (int)r;
        long st = 0; curl_easy_getinfo(o->easy, CURLINFO_RESPONSE_CODE, &st); if (st) o->status = st;
        o->cabecalhosProntos = true;
    }
    return !o->terminou;
}
int sceHttpSendRequest(int id, const void* dados, size_t tam) {
    HnHttp* o = hnObj(id); if (!o || o->tipo != HN_REQ) return HN_ERR_GERAL;
    sceHttpInit(0, 0, 0);
    o->easy = curl_easy_init(); o->multi = curl_multi_init();
    if (!o->easy || !o->multi) return HN_ERR_GERAL;
    CURL* e = o->easy;
    curl_easy_setopt(e, CURLOPT_URL, o->url);
    curl_easy_setopt(e, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(e, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(e, CURLOPT_FOLLOWLOCATION, (long)HERDA(redirecionar, 1));
    curl_easy_setopt(e, CURLOPT_MAXREDIRS, 20L);
    const char* agente = NULL; for (HnHttp* p = o; p; p = hnObj(p->pai)) if (p->agente) { agente = p->agente; break; }
    if (agente) curl_easy_setopt(e, CURLOPT_USERAGENT, agente);
    // cabeçalhos: do modelo, da conexão e do pedido (o pedido por último)
    struct curl_slist* todos = NULL; HnHttp* cadeia[3]; int nc = 0;
    for (HnHttp* p = o; p && nc < 3; p = hnObj(p->pai)) cadeia[nc++] = p;
    for (int i = nc - 1; i >= 0; i--) for (struct curl_slist* s = cadeia[i]->cabecalhos; s; s = s->next) todos = curl_slist_append(todos, s->data);
    if (todos) {
        curl_easy_setopt(e, CURLOPT_HTTPHEADER, todos);
        curl_slist_free_all(o->cabecalhos);   // os do pedido já estão em 'todos'
        o->cabecalhos = todos;                // o curl usa a lista até o fim; sai no sceHttpDeleteRequest
    }
    long conectar = HERDA(conectarMs, 30000L), receber = HERDA(receberMs, 120000L);
    curl_easy_setopt(e, CURLOPT_CONNECTTIMEOUT_MS, conectar);
    curl_easy_setopt(e, CURLOPT_LOW_SPEED_LIMIT, 1L);   // prazo de recepção: parado por 'receber'
    curl_easy_setopt(e, CURLOPT_LOW_SPEED_TIME, receber / 1000 > 0 ? receber / 1000 : 1);
    if (HERDA(pularSsl, 0)) { curl_easy_setopt(e, CURLOPT_SSL_VERIFYPEER, 0L); curl_easy_setopt(e, CURLOPT_SSL_VERIFYHOST, 0L); }
    else if (hnCaPath[0]) curl_easy_setopt(e, CURLOPT_CAPATH, hnCaPath);
    const char* m = o->metodo ? o->metodo : "GET";
    if (!strcmp(m, "HEAD")) curl_easy_setopt(e, CURLOPT_NOBODY, 1L);
    else if (!strcmp(m, "POST") || !strcmp(m, "PUT") || (dados && tam)) {
        o->envio = (char*)malloc(tam ? tam : 1); if (tam && dados) memcpy(o->envio, dados, tam); o->envioTam = tam;
        curl_easy_setopt(e, CURLOPT_POSTFIELDS, o->envio);
        curl_easy_setopt(e, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)tam);
        if (strcmp(m, "POST")) curl_easy_setopt(e, CURLOPT_CUSTOMREQUEST, m);
    }
    else if (strcmp(m, "GET")) curl_easy_setopt(e, CURLOPT_CUSTOMREQUEST, m);
    curl_easy_setopt(e, CURLOPT_HEADERFUNCTION, hnCabecalho); curl_easy_setopt(e, CURLOPT_HEADERDATA, o);
    curl_easy_setopt(e, CURLOPT_WRITEFUNCTION, hnCorpo); curl_easy_setopt(e, CURLOPT_WRITEDATA, o);
    curl_multi_add_handle(o->multi, e);
    // Volta quando os cabeçalhos da resposta final chegaram (ou terminou/errou).
    while (!o->cabecalhosProntos && !o->abortar && hnBombear(o, 50)) {}
    if (o->abortar) return HN_ERR_ABORTADO;
    if (o->terminou && o->erro) {
        hnPlatLog("http %s: %s", o->url, curl_easy_strerror((CURLcode)o->erro));
        return o->erro == CURLE_OPERATION_TIMEDOUT ? HN_ERR_TEMPO : HN_ERR_REDE;
    }
    return 0;
}
int sceHttpReadData(int id, void* destino, unsigned int tam) {
    HnHttp* o = hnObj(id); if (!o || !o->easy) return HN_ERR_GERAL;
    while (!o->corpoQtd && !o->abortar) {
        if (o->pausado) { o->pausado = false; curl_easy_pause(o->easy, CURLPAUSE_CONT); }
        if (!hnBombear(o, 100)) break;
    }
    if (o->abortar) return HN_ERR_ABORTADO;
    if (!o->corpoQtd) return (o->erro && o->erro != CURLE_OK) ? (o->erro == CURLE_OPERATION_TIMEDOUT ? HN_ERR_TEMPO : HN_ERR_REDE) : 0;
    size_t n = o->corpoQtd < tam ? o->corpoQtd : tam;
    memcpy(destino, o->corpo + o->corpoIni, n);
    o->corpoIni += n; o->corpoQtd -= n;
    if (!o->corpoQtd) o->corpoIni = 0;
    if (o->pausado && o->corpoQtd < 1u << 20) { o->pausado = false; curl_easy_pause(o->easy, CURLPAUSE_CONT); }
    return (int)n;
}
int sceHttpGetStatusCode(int id, int* status) { HnHttp* o = hnObj(id); if (!o || !o->easy) return HN_ERR_GERAL; if (status) *status = (int)o->status; return 0; }
int sceHttpGetResponseContentLength(int id, int* resultado, size_t* tamanho) {
    HnHttp* o = hnObj(id); if (!o || !o->easy) return HN_ERR_GERAL;
    curl_off_t t = -1; curl_easy_getinfo(o->easy, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &t);
    if (resultado) *resultado = t >= 0 ? 0 : 1;   // 0 = conhecido
    if (tamanho) *tamanho = t >= 0 ? (size_t)t : 0;
    return 0;
}
int sceHttpGetAllResponseHeaders(int id, char** cabecalho, size_t* tam) {
    HnHttp* o = hnObj(id); if (!o || !o->resposta) return HN_ERR_GERAL;
    if (cabecalho) *cabecalho = o->resposta;
    if (tam) *tam = o->respostaTam;
    return 0;
}
int sceHttpAbortRequest(int id) { HnHttp* o = hnObj(id); if (!o) return HN_ERR_GERAL; o->abortar = true; return 0; }
int sceHttpAbortRequestForce(int id) { return sceHttpAbortRequest(id); }

static int hnApagar(int id, int tipo) {
    HnHttp* o = hnObj(id); if (!o || o->tipo != tipo) return HN_ERR_GERAL;
    if (o->multi && o->easy) curl_multi_remove_handle(o->multi, o->easy);
    if (o->easy) curl_easy_cleanup(o->easy);
    if (o->multi) curl_multi_cleanup(o->multi);
    curl_slist_free_all(o->cabecalhos);
    free(o->agente); free(o->base); free(o->url); free(o->metodo); free(o->envio); free(o->corpo); free(o->resposta);
    pthread_mutex_lock(&hnHttpTrava); memset(o, 0, sizeof(*o)); pthread_mutex_unlock(&hnHttpTrava);
    return 0;
}
int sceHttpDeleteRequest(int id) { return hnApagar(id, HN_REQ); }
int sceHttpDeleteConnection(int id) { return hnApagar(id, HN_CONN); }
int sceHttpDeleteTemplate(int id) { return hnApagar(id, HN_TPL); }
