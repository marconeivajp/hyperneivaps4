// =========================================================================
// SSH E SFTP (libssh2 1.11.1 compilado para o PS4: ssh_ps4/lib/libssh2.a)
// =========================================================================
// O Hyper Neiva de PC tem servidores do tipo FTP, SFTP e SSH (ftp_win.c), mas lá usa o curl.exe e o
// ssh.exe do Windows. No PS4 não há esses programas: aqui o SSH é feito dentro do app.
//  - SFTP: o explorador do FTP (ftp.cpp) usa estas funções quando o servidor não é FTP.
//  - SSH: além dos arquivos, um terminal (tela própria, teclado do sistema).
// Incluído no fim de network.cpp, como o stremio.h. Log em /data/HyperNeiva/ssh_log.txt.
#include "libssh2/libssh2.h"
#include "libssh2/libssh2_sftp.h"
#include <netdb.h>
#include <stdarg.h>
#include <fcntl.h>
#include <time.h>
#include <sys/select.h>
#include "ftp.h"

#ifndef HN_SSH_PC
#define HN_SSH_LOG "/data/HyperNeiva/ssh_log.txt"
#define HN_SSH_HOSTS "/data/HyperNeiva/configuracao/ssh_hosts.txt"
#endif

static void hnSshLog(const char* formato, ...) {
    FILE* f = fopen(HN_SSH_LOG, "a");
    if (!f) return;
    time_t agora = time(NULL); struct tm* t = localtime(&agora);
    fprintf(f, "[%02d:%02d:%02d] ", t ? t->tm_hour : 0, t ? t->tm_min : 0, t ? t->tm_sec : 0);
    va_list a; va_start(a, formato); vfprintf(f, formato, a); va_end(a);
    fputc('\n', f); fclose(f);
}

static pthread_once_t hnSshUmaVez = PTHREAD_ONCE_INIT;
static void hnSshIniciarLib() { libssh2_init(0); }

struct HnSsh {
    int sock;
    LIBSSH2_SESSION* s;
    LIBSSH2_SFTP* sftp;
    char senha[64];
};

static int hnSshPortaPadrao(const FtpServer* sv) { return (sv->port <= 0 || sv->port == 21) ? 22 : sv->port; }

// Conecta com prazo de 6 s (o connect bloqueante do PS4 espera muito quando o IP não existe).
static int hnSshSocket(const char* host, int porta, char* erro, int tamErro) {
    struct sockaddr_in a; memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET; a.sin_port = htons((uint16_t)porta);
    if (inet_pton(AF_INET, host, &a.sin_addr) != 1) {
        struct addrinfo dica, * r = NULL; memset(&dica, 0, sizeof(dica));
        dica.ai_family = AF_INET; dica.ai_socktype = SOCK_STREAM;
        if (getaddrinfo(host, NULL, &dica, &r) != 0 || !r) { snprintf(erro, tamErro, "Nao achei o endereco %s", host); return -1; }
        a.sin_addr = ((struct sockaddr_in*)r->ai_addr)->sin_addr;
        freeaddrinfo(r);
    }
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) { snprintf(erro, tamErro, "Sem socket"); return -1; }
    int flags = fcntl(s, F_GETFL, 0);
    fcntl(s, F_SETFL, flags | O_NONBLOCK);
    int r = connect(s, (struct sockaddr*)&a, sizeof(a));
    if (r < 0 && errno == EINPROGRESS) {
        fd_set w; FD_ZERO(&w); FD_SET(s, &w);
        struct timeval tv; tv.tv_sec = 6; tv.tv_usec = 0;
        r = select(s + 1, NULL, &w, NULL, &tv) > 0 ? 0 : -1;
        if (r == 0) { int e = 0; socklen_t l = sizeof(e); getsockopt(s, SOL_SOCKET, SO_ERROR, &e, &l); if (e) r = -1; }
    }
    if (r < 0) { close(s); snprintf(erro, tamErro, "Servidor %s:%d nao respondeu", host, porta); return -1; }
    fcntl(s, F_SETFL, flags & ~O_NONBLOCK);
    int um = 1; setsockopt(s, IPPROTO_TCP, 1 /* TCP_NODELAY */, &um, sizeof(um));
    return s;
}

// Chave do servidor: a primeira vez é guardada; depois, se mudar, recusa (como o "accept-new" do PC).
static bool hnSshConferirHost(LIBSSH2_SESSION* s, const char* host, int porta, char* erro, int tamErro) {
    const char* h = libssh2_hostkey_hash(s, LIBSSH2_HOSTKEY_HASH_SHA256);
    if (!h) { snprintf(erro, tamErro, "Servidor sem chave"); return false; }
    char hex[65]; for (int i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", (unsigned char)h[i]);
    char nome[160]; snprintf(nome, sizeof(nome), "%s:%d", host, porta);
    FILE* f = fopen(HN_SSH_HOSTS, "r");
    if (f) {
        char linha[300];
        while (fgets(linha, sizeof(linha), f)) {
            char n[160], k[80];
            if (sscanf(linha, "%159s %79s", n, k) != 2 || strcmp(n, nome) != 0) continue;
            fclose(f);
            if (strcmp(k, hex) == 0) return true;
            snprintf(erro, tamErro, "A CHAVE DO SERVIDOR %s MUDOU. Se foi voce que trocou, apague a linha em ssh_hosts.txt", nome);
            hnSshLog("chave de %s mudou: guardada %s, recebida %s", nome, k, hex);
            return false;
        }
        fclose(f);
    }
    f = fopen(HN_SSH_HOSTS, "a");
    if (f) { fprintf(f, "%s %s\n", nome, hex); fclose(f); }
    hnSshLog("chave nova de %s guardada (SHA256 %.16s...)", nome, hex);
    return true;
}

static void hnSshKbd(const char*, int, const char*, int, int num, const LIBSSH2_USERAUTH_KBDINT_PROMPT*,
                     LIBSSH2_USERAUTH_KBDINT_RESPONSE* resp, void** abstrato) {
    const char* senha = (const char*)*abstrato;
    for (int i = 0; i < num; i++) {
        resp[i].text = (char*)malloc(strlen(senha) + 1);
        if (resp[i].text) { strcpy(resp[i].text, senha); resp[i].length = (unsigned)strlen(senha); }
    }
}

static bool hnSshAutenticar(HnSsh* c, const FtpServer* sv, char* erro, int tamErro) {
    const char* user = sv->user[0] && strcmp(sv->user, "anonymous") != 0 ? sv->user : "root";
    char* lista = libssh2_userauth_list(c->s, user, (unsigned)strlen(user));
    if (!lista) {
        if (libssh2_userauth_authenticated(c->s)) return true;
        snprintf(erro, tamErro, "Servidor recusou o usuario %s", user); return false;
    }
    hnSshLog("metodos de login para %s: %s", user, lista);
    if (sv->chave[0] && strstr(lista, "publickey")) {
        if (libssh2_userauth_publickey_fromfile(c->s, user, NULL, sv->chave, sv->pass[0] ? sv->pass : NULL) == 0) return true;
        char* m = NULL; libssh2_session_last_error(c->s, &m, NULL, 0);
        hnSshLog("chave %s recusada: %s", sv->chave, m ? m : "?");
    }
    if (sv->pass[0] && strstr(lista, "password") && libssh2_userauth_password(c->s, user, sv->pass) == 0) return true;
    if (sv->pass[0] && strstr(lista, "keyboard-interactive") && libssh2_userauth_keyboard_interactive(c->s, user, hnSshKbd) == 0) return true;
    char* m = NULL; libssh2_session_last_error(c->s, &m, NULL, 0);
    snprintf(erro, tamErro, "Login recusado para %s (%s)", user, m ? m : lista);
    return false;
}

static void hnSshFechar(HnSsh* c) {
    if (!c) return;
    if (c->sftp) libssh2_sftp_shutdown(c->sftp);
    if (c->s) { libssh2_session_disconnect(c->s, "tchau"); libssh2_session_free(c->s); }
    if (c->sock >= 0) close(c->sock);
    free(c);
}

// Copia o servidor antes: a lista pode ser editada enquanto uma thread conecta.
static HnSsh* hnSshConectar(const FtpServer* svOriginal, bool comSftp, char* erro, int tamErro) {
    pthread_once(&hnSshUmaVez, hnSshIniciarLib);
    FtpServer sv = *svOriginal;
    int porta = hnSshPortaPadrao(&sv);
    HnSsh* c = (HnSsh*)calloc(1, sizeof(HnSsh));
    if (!c) { snprintf(erro, tamErro, "Sem memoria"); return NULL; }
    c->sock = hnSshSocket(sv.ip, porta, erro, tamErro);
    if (c->sock < 0) { free(c); return NULL; }
    snprintf(c->senha, sizeof(c->senha), "%s", sv.pass);
    c->s = libssh2_session_init_ex(NULL, NULL, NULL, c->senha);
    if (!c->s) { snprintf(erro, tamErro, "Sem memoria para o SSH"); hnSshFechar(c); return NULL; }
    libssh2_session_set_blocking(c->s, 1);
    libssh2_session_set_timeout(c->s, 20000);
    int r = libssh2_session_handshake(c->s, c->sock);
    if (r) {
        char* m = NULL; libssh2_session_last_error(c->s, &m, NULL, 0);
        snprintf(erro, tamErro, "Falha no SSH com %s:%d (%s)", sv.ip, porta, m ? m : "?");
        hnSshLog("%s", erro); hnSshFechar(c); return NULL;
    }
    if (!hnSshConferirHost(c->s, sv.ip, porta, erro, tamErro) || !hnSshAutenticar(c, &sv, erro, tamErro)) {
        hnSshLog("%s", erro); hnSshFechar(c); return NULL;
    }
    if (comSftp) {
        c->sftp = libssh2_sftp_init(c->s);
        if (!c->sftp) {
            char* m = NULL; libssh2_session_last_error(c->s, &m, NULL, 0);
            snprintf(erro, tamErro, "O servidor nao aceitou SFTP (%s)", m ? m : "?");
            hnSshLog("%s", erro); hnSshFechar(c); return NULL;
        }
    }
    hnSshLog("conectado em %s@%s:%d%s", sv.user, sv.ip, porta, comSftp ? " (sftp)" : "");
    return c;
}

// ---- SFTP: operações usadas pelo explorador (ftp.cpp) ----
HnSsh* hnSftpAbrir(int srvIdx, char* erro, int tamErro) {
    if (srvIdx < 0 || srvIdx >= totalServidoresFTP) { snprintf(erro, tamErro, "Servidor invalido"); return NULL; }
    return hnSshConectar(&listaServidoresFTP[srvIdx], true, erro, tamErro);
}
void hnSftpFechar(HnSsh* c) { hnSshFechar(c); }

// Pasta inicial: "/" vira a pasta do usuário no servidor (como o ssh/sftp do PC).
bool hnSftpCaminhoReal(HnSsh* c, const char* caminho, char* saida, int tam) {
    char buf[1024];
    int n = libssh2_sftp_realpath(c->sftp, caminho, buf, sizeof(buf) - 1);
    if (n <= 0) return false;
    buf[n] = 0; snprintf(saida, tam, "%s", buf); return true;
}

// Lista uma pasta; devolve quantos itens ou -1. Atalho para pasta conta como pasta.
int hnSftpListar(HnSsh* c, const char* caminho, void (*cb)(void* u, const char* nome, bool pasta, uint64_t tam), void* u) {
    LIBSSH2_SFTP_HANDLE* h = libssh2_sftp_opendir(c->sftp, caminho);
    if (!h) return -1;
    char nome[512], longo[1024]; int total = 0;
    for (;;) {
        LIBSSH2_SFTP_ATTRIBUTES at; memset(&at, 0, sizeof(at));
        int n = libssh2_sftp_readdir_ex(h, nome, sizeof(nome) - 1, longo, sizeof(longo), &at);
        if (n <= 0) break;
        nome[n] = 0;
        if (!strcmp(nome, ".") || !strcmp(nome, "..")) continue;
        bool pasta = (at.flags & LIBSSH2_SFTP_ATTR_PERMISSIONS) && LIBSSH2_SFTP_S_ISDIR(at.permissions);
        if ((at.flags & LIBSSH2_SFTP_ATTR_PERMISSIONS) && LIBSSH2_SFTP_S_ISLNK(at.permissions)) {
            char cheio[1600]; snprintf(cheio, sizeof(cheio), "%s%s%s", caminho, caminho[strlen(caminho) - 1] == '/' ? "" : "/", nome);
            LIBSSH2_SFTP_ATTRIBUTES alvo;
            if (libssh2_sftp_stat(c->sftp, cheio, &alvo) == 0 && LIBSSH2_SFTP_S_ISDIR(alvo.permissions)) pasta = true;
        }
        cb(u, nome, pasta, (at.flags & LIBSSH2_SFTP_ATTR_SIZE) ? at.filesize : 0);
        total++;
    }
    libssh2_sftp_closedir(h);
    return total;
}

int64_t hnSftpTamanho(HnSsh* c, const char* caminho) {
    LIBSSH2_SFTP_ATTRIBUTES at;
    if (libssh2_sftp_stat(c->sftp, caminho, &at) != 0 || !(at.flags & LIBSSH2_SFTP_ATTR_SIZE)) return -1;
    return (int64_t)at.filesize;
}

#define HN_SFTP_BLOCO (1024 * 1024)   // leituras grandes: o libssh2 pede vários pacotes de uma vez
bool hnSftpBaixar(HnSsh* c, const char* remoto, const char* local, void (*progresso)(uint64_t feito, uint64_t total)) {
    LIBSSH2_SFTP_HANDLE* h = libssh2_sftp_open(c->sftp, remoto, LIBSSH2_FXF_READ, 0);
    if (!h) { hnSshLog("baixar %s: nao abriu", remoto); return false; }
    LIBSSH2_SFTP_ATTRIBUTES at; uint64_t total = 0;
    if (libssh2_sftp_fstat(h, &at) == 0 && (at.flags & LIBSSH2_SFTP_ATTR_SIZE)) total = at.filesize;
    FILE* f = fopen(local, "wb");
    char* buf = (char*)malloc(HN_SFTP_BLOCO);
    bool ok = f && buf; uint64_t feito = 0;
    while (ok) {
        ssize_t n = libssh2_sftp_read(h, buf, HN_SFTP_BLOCO);
        if (n == 0) break;
        if (n < 0) { ok = false; hnSshLog("baixar %s: erro %d em %llu", remoto, (int)n, (unsigned long long)feito); break; }
        if (fwrite(buf, 1, (size_t)n, f) != (size_t)n) { ok = false; break; }
        feito += (uint64_t)n;
        if (progresso) progresso(feito, total);
    }
    free(buf);
    if (f && fclose(f) != 0) ok = false;
    libssh2_sftp_close(h);
    if (ok && total && feito != total) { ok = false; hnSshLog("baixar %s: %llu de %llu bytes", remoto, (unsigned long long)feito, (unsigned long long)total); }
    return ok;
}

bool hnSftpEnviar(HnSsh* c, const char* local, const char* remoto, void (*progresso)(uint64_t feito, uint64_t total)) {
    FILE* f = fopen(local, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END); uint64_t total = (uint64_t)ftell(f); fseek(f, 0, SEEK_SET);
    LIBSSH2_SFTP_HANDLE* h = libssh2_sftp_open(c->sftp, remoto, LIBSSH2_FXF_WRITE | LIBSSH2_FXF_CREAT | LIBSSH2_FXF_TRUNC,
                                               LIBSSH2_SFTP_S_IRUSR | LIBSSH2_SFTP_S_IWUSR | LIBSSH2_SFTP_S_IRGRP | LIBSSH2_SFTP_S_IROTH);
    if (!h) { fclose(f); hnSshLog("enviar %s: nao criou", remoto); return false; }
    char* buf = (char*)malloc(HN_SFTP_BLOCO);
    bool ok = buf != NULL; uint64_t feito = 0;
    while (ok) {
        size_t n = fread(buf, 1, HN_SFTP_BLOCO, f);
        if (n == 0) break;
        size_t pos = 0;
        while (pos < n) {
            ssize_t w = libssh2_sftp_write(h, buf + pos, n - pos);
            if (w <= 0) { ok = false; hnSshLog("enviar %s: erro %d", remoto, (int)w); break; }
            pos += (size_t)w;
        }
        feito += pos;
        if (progresso) progresso(feito, total);
    }
    free(buf); fclose(f);
    if (libssh2_sftp_close(h) != 0) ok = false;
    return ok && feito == total;
}

bool hnSftpCriarPasta(HnSsh* c, const char* caminho) {
    return libssh2_sftp_mkdir(c->sftp, caminho, LIBSSH2_SFTP_S_IRWXU | LIBSSH2_SFTP_S_IRGRP | LIBSSH2_SFTP_S_IXGRP | LIBSSH2_SFTP_S_IROTH | LIBSSH2_SFTP_S_IXOTH) == 0;
}
bool hnSftpRenomear(HnSsh* c, const char* de, const char* para) {
    return libssh2_sftp_rename_ex(c->sftp, de, (unsigned)strlen(de), para, (unsigned)strlen(para),
                                  LIBSSH2_SFTP_RENAME_OVERWRITE | LIBSSH2_SFTP_RENAME_ATOMIC | LIBSSH2_SFTP_RENAME_NATIVE) == 0;
}
// Pasta com recursivo: apaga o conteúdo antes (no FTP o RMD só apagava pasta vazia). Sem recursivo
// (recortar), só apaga a pasta se ela estiver vazia: um arquivo que falhou continua lá.
struct HnSftpItens { char (*nome)[256]; bool* pasta; int total, cap; };
static void hnSftpJuntarCb(void* u, const char* nome, bool pasta, uint64_t) {
    HnSftpItens* l = (HnSftpItens*)u;
    if (l->total == l->cap) {
        int cap = l->cap ? l->cap * 2 : 64;
        char (*n)[256] = (char (*)[256])realloc(l->nome, (size_t)cap * 256); bool* p = (bool*)realloc(l->pasta, (size_t)cap);
        if (n) l->nome = n; if (p) l->pasta = p;
        if (!n || !p) return;
        l->cap = cap;
    }
    snprintf(l->nome[l->total], 256, "%s", nome); l->pasta[l->total] = pasta; l->total++;
}
bool hnSftpApagar(HnSsh* c, const char* caminho, bool pasta, bool recursivo) {
    if (!pasta) return libssh2_sftp_unlink(c->sftp, caminho) == 0;
    // Atalho para pasta: apaga só o atalho.
    LIBSSH2_SFTP_ATTRIBUTES at;
    if (libssh2_sftp_lstat(c->sftp, caminho, &at) == 0 && LIBSSH2_SFTP_S_ISLNK(at.permissions)) return libssh2_sftp_unlink(c->sftp, caminho) == 0;
    if (recursivo) {
        HnSftpItens l = { NULL, NULL, 0, 0 };
        hnSftpListar(c, caminho, hnSftpJuntarCb, &l);   // lista tudo antes de apagar
        for (int i = 0; i < l.total; i++) {
            char cheio[1600]; snprintf(cheio, sizeof(cheio), "%s/%s", caminho, l.nome[i]);
            hnSftpApagar(c, cheio, l.pasta[i], true);
        }
        free(l.nome); free(l.pasta);
    }
    return libssh2_sftp_rmdir(c->sftp, caminho) == 0;
}

// =========================================================================
// TERMINAL SSH
// =========================================================================
// Emulador VT100/xterm simples: texto, cores (SGR), cursor, apagar linha/tela e rolagem.
// Basta para bash, ls --color, top e htop em modo texto; o nano funciona sem acentos.
#define HN_TERM_MAX_COLS 160
#define HN_TERM_MAX_LINHAS 60
#define HN_TERM_HIST 600

struct HnCelula { uint32_t cp; uint8_t cor; uint8_t fundo; uint8_t neg; };
struct HnTerm {
    int cols, linhas;
    HnCelula tela[HN_TERM_MAX_LINHAS][HN_TERM_MAX_COLS];
    HnCelula hist[HN_TERM_HIST][HN_TERM_MAX_COLS];
    int histTotal, histInicio;
    int cx, cy, salvoX, salvoY;
    int topo, base;               // região de rolagem
    uint8_t cor, fundo, neg;
    int estado; char seq[64]; int seqLen;
    uint32_t utf; int utfFalta;
    bool cursorVisivel, alternativa, envolverPendente;
};

static void hnTermLimparLinha(HnTerm* t, int y, int de, int ate) {
    for (int x = de; x < ate && x < t->cols; x++) { t->tela[y][x].cp = ' '; t->tela[y][x].cor = t->cor; t->tela[y][x].fundo = t->fundo; t->tela[y][x].neg = 0; }
}
static void hnTermIniciar(HnTerm* t, int cols, int linhas) {
    memset(t, 0, sizeof(*t));
    t->cols = cols < HN_TERM_MAX_COLS ? cols : HN_TERM_MAX_COLS;
    t->linhas = linhas < HN_TERM_MAX_LINHAS ? linhas : HN_TERM_MAX_LINHAS;
    t->cor = 7; t->fundo = 0; t->base = t->linhas - 1; t->cursorVisivel = true;
    for (int y = 0; y < t->linhas; y++) hnTermLimparLinha(t, y, 0, t->cols);
}
static void hnTermRolar(HnTerm* t) {
    // Linha que sai do topo vai para o histórico (só na tela principal, sem região de rolagem).
    if (t->topo == 0 && !t->alternativa) {
        int i = (t->histInicio + t->histTotal) % HN_TERM_HIST;
        memcpy(t->hist[i], t->tela[0], sizeof(t->tela[0]));
        if (t->histTotal < HN_TERM_HIST) t->histTotal++; else t->histInicio = (t->histInicio + 1) % HN_TERM_HIST;
    }
    for (int y = t->topo; y < t->base; y++) memcpy(t->tela[y], t->tela[y + 1], sizeof(t->tela[0]));
    hnTermLimparLinha(t, t->base, 0, t->cols);
}
static void hnTermRolarAcima(HnTerm* t) {
    for (int y = t->base; y > t->topo; y--) memcpy(t->tela[y], t->tela[y - 1], sizeof(t->tela[0]));
    hnTermLimparLinha(t, t->topo, 0, t->cols);
}
static void hnTermNovaLinha(HnTerm* t) { if (t->cy == t->base) hnTermRolar(t); else if (t->cy < t->linhas - 1) t->cy++; }
static void hnTermPor(HnTerm* t, uint32_t cp) {
    if (t->envolverPendente) { t->envolverPendente = false; t->cx = 0; hnTermNovaLinha(t); }
    HnCelula* c = &t->tela[t->cy][t->cx];
    c->cp = cp; c->cor = t->cor; c->fundo = t->fundo; c->neg = t->neg;
    if (t->cx == t->cols - 1) t->envolverPendente = true; else t->cx++;
}
static int hnTermNum(const char* s, int i, int padrao) {
    int k = 0; const char* p = s;
    while (k < i && *p) { if (*p == ';') k++; p++; }
    if (k < i || !*p || *p == ';') return padrao;   // campo vazio
    return atoi(p);
}
static int hnTermNum1(const char* s, int i) { int v = hnTermNum(s, i, 1); return v < 1 ? 1 : v; }   // movimento: 0 vale 1
static void hnTermCsi(HnTerm* t) {
    char fim = t->seq[t->seqLen - 1];
    char* par = t->seq; bool privado = par[0] == '?';
    if (privado || par[0] == '>' || par[0] == '=') par++;
    int n1 = hnTermNum1(par, 0), n2 = hnTermNum1(par, 1);
    switch (fim) {
    case 'A': t->cy -= n1; break;
    case 'B': case 'e': t->cy += n1; break;
    case 'C': case 'a': t->cx += n1; break;
    case 'D': t->cx -= n1; break;
    case 'E': t->cy += n1; t->cx = 0; break;
    case 'F': t->cy -= n1; t->cx = 0; break;
    case 'G': case '`': t->cx = n1 - 1; break;
    case 'd': t->cy = n1 - 1; break;
    case 'H': case 'f': t->cy = n1 - 1; t->cx = n2 - 1; break;
    case 'J': {
        int m = hnTermNum(par, 0, 0);
        if (m == 0) { hnTermLimparLinha(t, t->cy, t->cx, t->cols); for (int y = t->cy + 1; y < t->linhas; y++) hnTermLimparLinha(t, y, 0, t->cols); }
        else if (m == 1) { hnTermLimparLinha(t, t->cy, 0, t->cx + 1); for (int y = 0; y < t->cy; y++) hnTermLimparLinha(t, y, 0, t->cols); }
        else for (int y = 0; y < t->linhas; y++) hnTermLimparLinha(t, y, 0, t->cols);
        break;
    }
    case 'K': {
        int m = hnTermNum(par, 0, 0);
        if (m == 0) hnTermLimparLinha(t, t->cy, t->cx, t->cols); else if (m == 1) hnTermLimparLinha(t, t->cy, 0, t->cx + 1); else hnTermLimparLinha(t, t->cy, 0, t->cols);
        break;
    }
    case 'X': hnTermLimparLinha(t, t->cy, t->cx, t->cx + n1); break;
    case 'P': { for (int x = t->cx; x < t->cols; x++) t->tela[t->cy][x] = x + n1 < t->cols ? t->tela[t->cy][x + n1] : HnCelula{ ' ', t->cor, t->fundo, 0 }; break; }
    case '@': { for (int x = t->cols - 1; x >= t->cx; x--) t->tela[t->cy][x] = x - n1 >= t->cx ? t->tela[t->cy][x - n1] : HnCelula{ ' ', t->cor, t->fundo, 0 }; break; }
    case 'L': { int sv = t->topo; if (t->cy >= t->topo && t->cy <= t->base) { t->topo = t->cy; for (int i = 0; i < n1; i++) hnTermRolarAcima(t); t->topo = sv; } break; }
    case 'M': { int sv = t->topo; if (t->cy >= t->topo && t->cy <= t->base) { t->topo = t->cy; bool alt = t->alternativa; t->alternativa = true; for (int i = 0; i < n1; i++) hnTermRolar(t); t->alternativa = alt; t->topo = sv; } break; }
    case 'S': { bool alt = t->alternativa; t->alternativa = true; for (int i = 0; i < n1; i++) hnTermRolar(t); t->alternativa = alt; break; }
    case 'T': for (int i = 0; i < n1; i++) hnTermRolarAcima(t); break;
    case 'r': { int a = hnTermNum(par, 0, 1), b = hnTermNum(par, 1, t->linhas); if (a < b && b <= t->linhas) { t->topo = a - 1; t->base = b - 1; } t->cx = 0; t->cy = 0; break; }
    case 's': t->salvoX = t->cx; t->salvoY = t->cy; break;
    case 'u': t->cx = t->salvoX; t->cy = t->salvoY; break;
    case 'm': {
        if (!par[0]) { t->cor = 7; t->fundo = 0; t->neg = 0; break; }
        for (int i = 0; i < 16; i++) {
            int v = hnTermNum(par, i, -1);
            if (v < 0) { if (i == 0) v = 0; else break; }
            if (v == 0) { t->cor = 7; t->fundo = 0; t->neg = 0; }
            else if (v == 1) t->neg = 1;
            else if (v == 22) t->neg = 0;
            else if (v == 7) { uint8_t x = t->cor; t->cor = t->fundo; t->fundo = x; }
            else if (v >= 30 && v <= 37) t->cor = (uint8_t)(v - 30);
            else if (v >= 90 && v <= 97) t->cor = (uint8_t)(v - 90 + 8);
            else if (v == 39) t->cor = 7;
            else if (v >= 40 && v <= 47) t->fundo = (uint8_t)(v - 40);
            else if (v >= 100 && v <= 107) t->fundo = (uint8_t)(v - 100 + 8);
            else if (v == 49) t->fundo = 0;
            else if (v == 38 || v == 48) {   // 256 cores ou RGB: aproxima para as 16
                int modo = hnTermNum(par, i + 1, 0), cor = 7;
                if (modo == 5) { int k = hnTermNum(par, i + 2, 7); cor = k < 16 ? k : 7; i += 2; }
                else if (modo == 2) { int r = hnTermNum(par, i + 2, 0), g = hnTermNum(par, i + 3, 0), b = hnTermNum(par, i + 4, 0); cor = (r > 127 ? 1 : 0) | (g > 127 ? 2 : 0) | (b > 127 ? 4 : 0); if (r > 200 || g > 200 || b > 200) cor += 8; i += 4; }
                if (v == 38) t->cor = (uint8_t)cor; else t->fundo = (uint8_t)cor;
            }
        }
        break;
    }
    case 'h': case 'l': {
        bool liga = fim == 'h';
        if (privado) {
            int m = hnTermNum(par, 0, 0);
            if (m == 25) t->cursorVisivel = liga;
            else if (m == 1049 || m == 47 || m == 1047) {
                // Tela alternativa (nano, top, less): começa limpa; ao sair, limpa de novo.
                t->alternativa = liga;
                if (liga) { t->salvoX = t->cx; t->salvoY = t->cy; }
                for (int y = 0; y < t->linhas; y++) hnTermLimparLinha(t, y, 0, t->cols);
                if (!liga) { t->cx = t->salvoX; t->cy = t->salvoY; }
            }
        }
        break;
    }
    }
    if (t->cx < 0) t->cx = 0; if (t->cx >= t->cols) t->cx = t->cols - 1;
    if (t->cy < 0) t->cy = 0; if (t->cy >= t->linhas) t->cy = t->linhas - 1;
    t->envolverPendente = false;
}
static void hnTermEscrever(HnTerm* t, const char* dados, int n) {
    for (int i = 0; i < n; i++) {
        unsigned char ch = (unsigned char)dados[i];
        if (t->estado == 1) {   // depois do ESC
            if (ch == '[') { t->estado = 2; t->seqLen = 0; }
            else if (ch == ']') t->estado = 3;
            else if (ch == '(' || ch == ')' || ch == '#' || ch == '%') t->estado = 4;
            else {
                if (ch == '7') { t->salvoX = t->cx; t->salvoY = t->cy; }
                else if (ch == '8') { t->cx = t->salvoX; t->cy = t->salvoY; }
                else if (ch == 'D') hnTermNovaLinha(t);
                else if (ch == 'E') { t->cx = 0; hnTermNovaLinha(t); }
                else if (ch == 'M') { if (t->cy == t->topo) hnTermRolarAcima(t); else if (t->cy > 0) t->cy--; }
                else if (ch == 'c') hnTermIniciar(t, t->cols, t->linhas);
                t->estado = 0;
            }
            continue;
        }
        if (t->estado == 2) {
            if (t->seqLen < (int)sizeof(t->seq) - 1) t->seq[t->seqLen++] = (char)ch;
            if (ch >= 0x40 && ch <= 0x7E) { t->seq[t->seqLen] = 0; hnTermCsi(t); t->estado = 0; }
            continue;
        }
        if (t->estado == 3) {   // título da janela (OSC): até BEL ou ESC \ .
            if (ch == 7) t->estado = 0; else if (ch == 27) t->estado = 5;
            continue;
        }
        if (t->estado == 4) { t->estado = 0; continue; }
        if (t->estado == 5) { t->estado = 0; continue; }
        if (t->utfFalta) {
            if ((ch & 0xC0) == 0x80) { t->utf = (t->utf << 6) | (ch & 0x3F); if (--t->utfFalta == 0) hnTermPor(t, t->utf); continue; }
            t->utfFalta = 0;
        }
        if (ch == 27) { t->estado = 1; continue; }
        if (ch == '\r') { t->cx = 0; t->envolverPendente = false; continue; }
        if (ch == '\n' || ch == 11 || ch == 12) { t->envolverPendente = false; hnTermNovaLinha(t); continue; }
        if (ch == 8) { if (t->cx > 0) t->cx--; t->envolverPendente = false; continue; }
        if (ch == '\t') { int x = (t->cx / 8 + 1) * 8; t->cx = x < t->cols ? x : t->cols - 1; continue; }
        if (ch == 7 || ch < 32 || ch == 127) continue;
        if (ch >= 0xF0) { t->utf = ch & 0x07; t->utfFalta = 3; continue; }
        if (ch >= 0xE0) { t->utf = ch & 0x0F; t->utfFalta = 2; continue; }
        if (ch >= 0xC0) { t->utf = ch & 0x1F; t->utfFalta = 1; continue; }
        hnTermPor(t, ch);
    }
}

// ---- Sessão do terminal (thread própria; a tela só lê a grade) ----
static HnTerm* hnTerm = NULL;
static pthread_mutex_t hnTermTrava = PTHREAD_MUTEX_INITIALIZER;
static volatile bool hnTermParar = false, hnTermThreadViva = false;
static volatile int hnTermEstado = 0;   // 0 conectando, 1 ligado, 2 encerrado
static char hnTermErro[240] = "", hnTermTitulo[160] = "";
static char hnTermEntrada[8192]; static int hnTermEntradaLen = 0;
static volatile unsigned hnTermVersao = 0;
static FtpServer hnTermServidor;

static void hnTermEnviar(const char* s, int n) {
    pthread_mutex_lock(&hnTermTrava);
    if (n < 0) n = (int)strlen(s);
    if (hnTermEntradaLen + n <= (int)sizeof(hnTermEntrada)) { memcpy(hnTermEntrada + hnTermEntradaLen, s, n); hnTermEntradaLen += n; }
    pthread_mutex_unlock(&hnTermTrava);
}
static void hnTermAviso(const char* texto) {
    pthread_mutex_lock(&hnTermTrava);
    hnTermEscrever(hnTerm, texto, (int)strlen(texto));
    hnTermVersao++;
    pthread_mutex_unlock(&hnTermTrava);
}

static void* hnTermLaco(void*) {
    char erro[240] = "";
    HnSsh* c = hnSshConectar(&hnTermServidor, false, erro, sizeof(erro));
    LIBSSH2_CHANNEL* ch = NULL;
    if (c && !hnTermParar) {
        ch = libssh2_channel_open_session(c->s);
        if (!ch) snprintf(erro, sizeof(erro), "O servidor nao abriu o canal");
        else if (libssh2_channel_request_pty_ex(ch, "xterm", 5, NULL, 0, hnTerm->cols, hnTerm->linhas, 0, 0) != 0) snprintf(erro, sizeof(erro), "O servidor recusou o terminal (pty)");
        else if (libssh2_channel_shell(ch) != 0) snprintf(erro, sizeof(erro), "O servidor recusou o shell");
    }
    if (!c || erro[0] || hnTermParar) {
        snprintf(hnTermErro, sizeof(hnTermErro), "%s", erro[0] ? erro : "Cancelado");
        char aviso[300]; snprintf(aviso, sizeof(aviso), "\r\n\x1b[91m%s\x1b[0m\r\n", hnTermErro);
        hnTermAviso(aviso);
        if (ch) libssh2_channel_free(ch);
        hnSshFechar(c);
        hnTermEstado = 2; hnTermThreadViva = false;
        return NULL;
    }
    hnTermEstado = 1;
    libssh2_session_set_blocking(c->s, 0);
    static char buf[16384];
    static char pendente[8192]; int pendLen = 0;
    while (!hnTermParar) {
        bool fez = false;
        for (int fluxo = 0; fluxo < 2; fluxo++) {
            ssize_t n = libssh2_channel_read_ex(ch, fluxo, buf, sizeof(buf));
            if (n > 0) {
                pthread_mutex_lock(&hnTermTrava);
                hnTermEscrever(hnTerm, buf, (int)n);
                hnTermVersao++;
                pthread_mutex_unlock(&hnTermTrava);
                fez = true;
            }
            else if (n < 0 && n != LIBSSH2_ERROR_EAGAIN) { snprintf(hnTermErro, sizeof(hnTermErro), "Conexao caiu (%d)", (int)n); hnTermParar = true; }
        }
        if (!pendLen) {
            pthread_mutex_lock(&hnTermTrava);
            pendLen = hnTermEntradaLen; memcpy(pendente, hnTermEntrada, pendLen); hnTermEntradaLen = 0;
            pthread_mutex_unlock(&hnTermTrava);
        }
        if (pendLen) {
            ssize_t w = libssh2_channel_write(ch, pendente, pendLen);
            if (w > 0) { memmove(pendente, pendente + w, pendLen - w); pendLen -= (int)w; fez = true; }
            else if (w < 0 && w != LIBSSH2_ERROR_EAGAIN) { snprintf(hnTermErro, sizeof(hnTermErro), "Conexao caiu (%d)", (int)w); break; }
        }
        if (libssh2_channel_eof(ch)) break;
        if (!fez) {
            // Espera o socket (até 20 ms) em vez de girar.
            fd_set r, wr; FD_ZERO(&r); FD_ZERO(&wr);
            int dir = libssh2_session_block_directions(c->s);
            if (!dir || (dir & LIBSSH2_SESSION_BLOCK_INBOUND)) FD_SET(c->sock, &r);
            if (dir & LIBSSH2_SESSION_BLOCK_OUTBOUND) FD_SET(c->sock, &wr);
            struct timeval tv; tv.tv_sec = 0; tv.tv_usec = 20000;
            select(c->sock + 1, &r, &wr, NULL, &tv);
        }
    }
    libssh2_session_set_blocking(c->s, 1);
    libssh2_session_set_timeout(c->s, 3000);
    libssh2_channel_close(ch);
    libssh2_channel_free(ch);
    hnSshFechar(c);
    hnTermAviso(hnTermErro[0] ? "\r\n\x1b[93m[conexao encerrada]\x1b[0m\r\n" : "\r\n\x1b[93m[sessao encerrada - O para sair]\x1b[0m\r\n");
    hnSshLog("terminal encerrado %s", hnTermErro);
    hnTermEstado = 2; hnTermThreadViva = false;
    return NULL;
}

#ifndef HN_SSH_PC
// ---- Tela do terminal ----
bool sshTerminalAberto = false;
static int hnTermFonte = 20, hnTermCw = 11, hnTermLh = 24, hnTermX0 = 20, hnTermY0 = 70;
static uint8_t* hnTermGlifos = NULL;   // máscara de cada caractere ASCII (32..126), hnTermCw x hnTermLh
static int hnTermRolagem = 0;          // linhas do histórico acima da tela
static bool hnTermMenu = false; static int hnTermMenuSel = 0;
static bool hnTermTeclado = false;
static uint32_t hnTermPaleta[16] = {
    0xFF1E1E1E, 0xFFCD3131, 0xFF0DBC79, 0xFFE5E510, 0xFF2472C8, 0xFFBC3FBC, 0xFF11A8CD, 0xFFE5E5E5,
    0xFF666666, 0xFFF14C4C, 0xFF23D18B, 0xFFF5F543, 0xFF3B8EEA, 0xFFD670D6, 0xFF29B8DB, 0xFFFFFFFF };
static const char* hnTermTeclasNome[] = { "Tab", "Esc", "Ctrl+C", "Ctrl+D (sair)", "Ctrl+Z", "Ctrl+L (limpar)", "Ctrl+R (historico)", "Ctrl+A", "Ctrl+E",
    "Ctrl+X (sair do nano)", "Ctrl+O (salvar no nano)", "Ctrl+W", "Ctrl+U", "q", "y", "Page Up", "Page Down", "Home", "End", "Delete", "F10" };
static const char* hnTermTeclasSeq[] = { "\t", "\x1b", "\x03", "\x04", "\x1a", "\x0c", "\x12", "\x01", "\x05",
    "\x18", "\x0f", "\x17", "\x15", "q", "y", "\x1b[5~", "\x1b[6~", "\x1b[H", "\x1b[F", "\x1b[3~", "\x1b[21~" };
#define HN_TERM_TECLAS ((int)(sizeof(hnTermTeclasNome) / sizeof(hnTermTeclasNome[0])))

static void hnTermPrepararGlifos() {
    if (hnTermGlifos) return;
    hnTermCw = edPlatLargura("M", hnTermFonte); if (hnTermCw < 6) hnTermCw = 11;
    hnTermLh = hnTermFonte + 5;
    uint32_t* rasc = (uint32_t*)malloc(1920 * (hnTermLh + 8) * 4);
    hnTermGlifos = (uint8_t*)calloc(95, hnTermCw * hnTermLh);
    if (!rasc || !hnTermGlifos) { free(rasc); free(hnTermGlifos); hnTermGlifos = NULL; return; }
    for (int g = 0; g < 95; g++) {
        memset(rasc, 0, 1920 * (hnTermLh + 8) * 4);
        char s[2] = { (char)(32 + g), 0 };
        edPlatTexto(rasc, s, hnTermFonte, 0, 0, 0xFFFFFFFF);
        uint8_t* m = hnTermGlifos + g * hnTermCw * hnTermLh;
        for (int y = 0; y < hnTermLh; y++) for (int x = 0; x < hnTermCw; x++) {
            uint32_t c = rasc[y * 1920 + x];
            m[y * hnTermCw + x] = (uint8_t)(((c >> 16) & 255) > ((c >> 8) & 255) ? ((c >> 16) & 255) : ((c >> 8) & 255));
        }
    }
    free(rasc);
}

void sshTerminalAbrir(int srvIdx) {
    if (srvIdx < 0 || srvIdx >= totalServidoresFTP) return;
    if (hnTermThreadViva) { remotoAviso("O TERMINAL ANTERIOR AINDA ESTA FECHANDO, TENTE DE NOVO"); return; }
    if (!hnTerm) hnTerm = (HnTerm*)malloc(sizeof(HnTerm));
    if (!hnTerm) { remotoAviso("SEM MEMORIA PARA O TERMINAL"); return; }
    hnTermPrepararGlifos();
    int cols = (1920 - 2 * hnTermX0) / hnTermCw, linhas = (1080 - hnTermY0 - 50) / hnTermLh;
    hnTermIniciar(hnTerm, cols, linhas);
    hnTermServidor = listaServidoresFTP[srvIdx];
    const char* user = hnTermServidor.user[0] && strcmp(hnTermServidor.user, "anonymous") ? hnTermServidor.user : "root";
    snprintf(hnTermTitulo, sizeof(hnTermTitulo), "SSH  %s@%s:%d", user, hnTermServidor.ip, hnSshPortaPadrao(&hnTermServidor));
    hnTermErro[0] = 0; hnTermEntradaLen = 0; hnTermRolagem = 0; hnTermMenu = false; hnTermTeclado = false;
    hnTermParar = false; hnTermEstado = 0; hnTermThreadViva = true;
    char aviso[220]; snprintf(aviso, sizeof(aviso), "Conectando em %s:%d...\r\n", hnTermServidor.ip, hnSshPortaPadrao(&hnTermServidor));
    hnTermEscrever(hnTerm, aviso, (int)strlen(aviso));
    pthread_t t;
    pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 512 * 1024);
    if (pthread_create(&t, &a, hnTermLaco, NULL) != 0) { hnTermThreadViva = false; pthread_attr_destroy(&a); remotoAviso("NAO CONSEGUI INICIAR O TERMINAL"); return; }
    pthread_attr_destroy(&a);
    pthread_detach(t);
    sshTerminalAberto = true;
    hnSshLog("terminal aberto: %s", hnTermTitulo);
}

static void hnTermFechar() {
    hnTermParar = true;
    sshTerminalAberto = false;
    if (hnTermTeclado) { sceImeDialogTerm(); hnTermTeclado = false; }
}

bool sshTerminalControles(uint32_t botoes, uint32_t antigos, int32_t usuario) {
    if (!sshTerminalAberto) return false;
    if (hnTermTeclado) {
        char texto[1100]; int r = edPlatTecladoResultado(texto, sizeof(texto));
        if (r < 0) return true;
        hnTermTeclado = false;
        if (r == 1) { hnTermEnviar(texto, -1); hnTermEnviar("\r", 1); hnTermRolagem = 0; }
        return true;
    }
    uint32_t novos = botoes & ~antigos;
    static int segurado = 0; static uint32_t direcaoAnt = 0;
    uint32_t dir = botoes & (ORBIS_PAD_BUTTON_UP | ORBIS_PAD_BUTTON_DOWN | ORBIS_PAD_BUTTON_LEFT | ORBIS_PAD_BUTTON_RIGHT);
    bool repetir = false;
    if (dir && dir == direcaoAnt) { segurado++; repetir = segurado > 20 && segurado % 4 == 0; } else segurado = 0;
    direcaoAnt = dir;
    uint32_t setas = (novos | (repetir ? dir : 0)) & (ORBIS_PAD_BUTTON_UP | ORBIS_PAD_BUTTON_DOWN | ORBIS_PAD_BUTTON_LEFT | ORBIS_PAD_BUTTON_RIGHT);
    if (hnTermMenu) {
        if (setas & ORBIS_PAD_BUTTON_UP) hnTermMenuSel = (hnTermMenuSel + HN_TERM_TECLAS - 1) % HN_TERM_TECLAS;
        if (setas & ORBIS_PAD_BUTTON_DOWN) hnTermMenuSel = (hnTermMenuSel + 1) % HN_TERM_TECLAS;
        if (novos & ORBIS_PAD_BUTTON_CROSS) { hnTermEnviar(hnTermTeclasSeq[hnTermMenuSel], -1); hnTermMenu = false; hnTermRolagem = 0; }
        if (novos & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_TRIANGLE)) hnTermMenu = false;
        return true;
    }
    if (novos & ORBIS_PAD_BUTTON_CIRCLE) { hnTermFechar(); return true; }
    if (hnTermEstado == 2) return true;   // encerrado: só a Bolinha
    if (novos & ORBIS_PAD_BUTTON_CROSS) { if (edPlatTecladoAbrir(usuario, "Comando (Enter envia)", 1000, "")) hnTermTeclado = true; }
    if (novos & ORBIS_PAD_BUTTON_TRIANGLE) { hnTermMenu = true; }
    if (novos & ORBIS_PAD_BUTTON_SQUARE) { hnTermEnviar("\x03", 1); hnTermRolagem = 0; }
    if (novos & ORBIS_PAD_BUTTON_R2) { hnTermEnviar("\r", 1); hnTermRolagem = 0; }
    if (novos & ORBIS_PAD_BUTTON_R1) hnTermEnviar("\t", 1);
    if (novos & ORBIS_PAD_BUTTON_L1) hnTermEnviar("\x7f", 1);
    if (novos & ORBIS_PAD_BUTTON_L2) hnTermEnviar("\x1b", 1);
    if (setas & ORBIS_PAD_BUTTON_UP) hnTermEnviar("\x1b[A", 3);
    if (setas & ORBIS_PAD_BUTTON_DOWN) hnTermEnviar("\x1b[B", 3);
    if (setas & ORBIS_PAD_BUTTON_RIGHT) hnTermEnviar("\x1b[C", 3);
    if (setas & ORBIS_PAD_BUTTON_LEFT) hnTermEnviar("\x1b[D", 3);
    // Analógico direito: rola o histórico.
    int lx, ly, rx, ry; edPlatAnalogico(&lx, &ly, &rx, &ry);
    static int acum = 0;
    if (ry < -40 || ry > 40) {
        acum += ry; int passo = acum / 300; acum %= 300;
        hnTermRolagem -= passo;
        int max = hnTerm ? hnTerm->histTotal : 0;
        if (hnTermRolagem < 0) hnTermRolagem = 0;
        if (hnTermRolagem > max) hnTermRolagem = max;
    }
    else acum = 0;
    return true;
}

static void hnTermRet(uint32_t* p, int x, int y, int w, int h, uint32_t cor) {
    for (int j = y; j < y + h && j < 1080; j++) { if (j < 0) continue; uint32_t* l = p + j * 1920; for (int i = x; i < x + w && i < 1920; i++) if (i >= 0) l[i] = cor; }
}
static void hnTermCelula(uint32_t* p, int x, int y, const HnCelula* c) {
    uint8_t fg = c->cor, bg = c->fundo;
    if (c->neg && fg < 8) fg += 8;
    if (bg) hnTermRet(p, x, y, hnTermCw, hnTermLh, hnTermPaleta[bg & 15]);
    uint32_t cp = c->cp;
    if (cp <= 32) return;
    uint32_t cor = hnTermPaleta[fg & 15];
    if (cp < 127 && hnTermGlifos) {
        const uint8_t* m = hnTermGlifos + (cp - 32) * hnTermCw * hnTermLh;
        int r = (cor >> 16) & 255, g = (cor >> 8) & 255, b = cor & 255;
        for (int j = 0; j < hnTermLh && y + j < 1080; j++) {
            uint32_t* l = p + (y + j) * 1920 + x; const uint8_t* mm = m + j * hnTermCw;
            for (int i = 0; i < hnTermCw; i++) {
                int a = mm[i]; if (!a) continue;
                uint32_t d = l[i];
                int dr = (d >> 16) & 255, dg = (d >> 8) & 255, db = d & 255;
                l[i] = 0xFF000000u | ((uint32_t)(dr + ((r - dr) * a >> 8)) << 16) | ((uint32_t)(dg + ((g - dg) * a >> 8)) << 8) | (uint32_t)(db + ((b - db) * a >> 8));
            }
        }
        return;
    }
    // Fora do ASCII (acentos, desenhos de caixa): a fonte do app desenha direto.
    char s[5]; int n = 0;
    if (cp < 0x800) { s[n++] = (char)(0xC0 | (cp >> 6)); s[n++] = (char)(0x80 | (cp & 63)); }
    else if (cp < 0x10000) { s[n++] = (char)(0xE0 | (cp >> 12)); s[n++] = (char)(0x80 | ((cp >> 6) & 63)); s[n++] = (char)(0x80 | (cp & 63)); }
    else { s[n++] = (char)(0xF0 | (cp >> 18)); s[n++] = (char)(0x80 | ((cp >> 12) & 63)); s[n++] = (char)(0x80 | ((cp >> 6) & 63)); s[n++] = (char)(0x80 | (cp & 63)); }
    s[n] = 0;
    edPlatTexto(p, s, hnTermFonte, x, y, cor);
}

void sshTerminalRenderizar(uint32_t* p) {
    hnTermRet(p, 0, 0, 1920, 1080, 0xFF0C0C0C);
    hnTermRet(p, 0, 0, 1920, 56, 0xFF1F2933);
    const char* st = hnTermEstado == 0 ? "conectando..." : hnTermEstado == 1 ? "ligado" : "encerrado";
    char t[260]; snprintf(t, sizeof(t), "%s   (%s)", hnTermTitulo, st);
    edPlatTexto(p, t, 24, 20, 14, hnTermEstado == 1 ? 0xFF7CFC9A : hnTermEstado == 0 ? 0xFFFFEB3B : 0xFFFF8A80);
    if (!hnTerm) return;
    pthread_mutex_lock(&hnTermTrava);
    int rol = hnTermRolagem > hnTerm->histTotal ? hnTerm->histTotal : hnTermRolagem;
    for (int y = 0; y < hnTerm->linhas; y++) {
        int fonte = y - rol;   // < 0: vem do histórico
        const HnCelula* linha;
        if (fonte < 0) {
            int k = hnTerm->histTotal + fonte; if (k < 0) continue;
            linha = hnTerm->hist[(hnTerm->histInicio + k) % HN_TERM_HIST];
        }
        else linha = hnTerm->tela[fonte];
        int py = hnTermY0 + y * hnTermLh;
        for (int x = 0; x < hnTerm->cols; x++) hnTermCelula(p, hnTermX0 + x * hnTermCw, py, &linha[x]);
    }
    if (rol == 0 && hnTerm->cursorVisivel && hnTermEstado == 1 && (edPlatAgoraMs() / 500) % 2 == 0)
        hnTermRet(p, hnTermX0 + hnTerm->cx * hnTermCw, hnTermY0 + hnTerm->cy * hnTermLh + hnTermLh - 4, hnTermCw, 3, 0xFFE5E5E5);
    pthread_mutex_unlock(&hnTermTrava);
    if (rol) { char r[80]; snprintf(r, sizeof(r), "historico: -%d linhas", rol); edPlatTexto(p, r, 20, 1920 - 300, 18, 0xFFFFEB3B); }
    hnTermRet(p, 0, 1080 - 42, 1920, 42, 0xFF1F2933);
    edPlatTexto(p, "X digitar   R2 Enter   Quadrado Ctrl+C   R1 Tab   L1 apagar   L2 Esc   Setas   Triangulo teclas especiais   Analogico dir. historico   O sair",
                18, 20, 1080 - 32, 0xFFB0BEC5);
    if (hnTermMenu) {
        int w = 520, h = 60 + HN_TERM_TECLAS * 34, x0 = (1920 - w) / 2, y0 = (1080 - h) / 2;
        hnTermRet(p, x0, y0, w, h, 0xFF263238);
        edPlatTexto(p, "Teclas especiais", 24, x0 + 20, y0 + 12, 0xFFFFFFFF);
        for (int i = 0; i < HN_TERM_TECLAS; i++) {
            int yy = y0 + 50 + i * 34;
            if (i == hnTermMenuSel) hnTermRet(p, x0 + 10, yy - 2, w - 20, 32, 0xFF29B6F6);
            edPlatTexto(p, hnTermTeclasNome[i], 21, x0 + 24, yy + 3, i == hnTermMenuSel ? 0xFF0B1A26 : 0xFFD0D4DA);
        }
    }
}
#endif
