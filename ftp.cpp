#include "ftp.h"
#include "menu.h"
#include "network.h"
#include "explorar.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <pthread.h>
#include <orbis/libkernel.h>
#include <dirent.h>
#include <fcntl.h>
#include <sys/select.h>
#include <errno.h>
#include <sys/stat.h>

#include "ImeDialog.h"
#include "CommonDialog.h"
#include "stb_image.h"
#include "remoto_ime.h"   // teclado do PS4 recebe texto do celular

// DECLARAÇÕES PARA O COMPILADOR LER DE CIMA PARA BAIXO E NÃO DAR ERRO
void acessarFTPDir(int index, const char* path);
void acessarFTPEsq(int index, const char* path);
void listarDiretorioDireitaFTP(const char* dirPath);

extern char nomes[3000][256];
extern char linksAtuais[3000][1024];
extern int totalItens;
extern MenuLevel menuAtual;
extern int sel;
extern int off;
extern bool marcados[3000];

extern char nomesEsq[3000][256];
extern bool marcadosEsq[3000];
extern int totalItensEsq;
extern int selEsq;
extern int offEsq;
extern char pathExplorarEsq[256];
extern MenuLevel menuAtualEsq;

extern bool painelDuplo;
extern int painelAtivo;

extern char msgStatus[128];
extern int msgTimer;

extern volatile bool downloadEmSegundoPlano;
extern volatile float progressoAtualDownload;
extern char msgDownloadBg[256];
extern volatile int totalFilaSessao;
extern volatile int baixadosFilaSessao;

extern void atualizarBarra(float progresso);
extern void instalarPkgLocal(const char* caminhoAbsoluto);

extern const char* listaOpcoes[150];
extern int totalOpcoes;
extern bool showOpcoes;
extern int selOpcao;

extern bool visualizandoMidiaImagem;
extern unsigned char* imgMidia;
extern int wM, hM;
extern float zoomMidia;
extern bool fullscreenMidia;
extern int panMidiaX, panMidiaY;
extern bool visualizandoMidiaTexto;
extern char* textoMidiaBuffer;
extern char* linhasTexto[5000];
extern int totalLinhasTexto;
extern int textoMidiaScroll;

FtpServer listaServidoresFTP[100];
int totalServidoresFTP = 0;
int servidorAtualFTPIndex = 0;
bool ftpSelecionandoUpload = false;

char currentFtpPath[1024] = "/";
char pathSendoRenomeado[1024] = "";

int ftpL2State = 0;
char currentFtpPathEsq[1024] = "/";
char linksAtuaisEsq[3000][1024];

char currentFtpPathDir[1024] = "/";

char ftpClipPaths[100][1024];
bool ftpClipIsDir[100];
int ftpClipCount = 0;
bool ftpClipIsCut = false;
int ftpClipSource = 0;

char pathExplorarDireita[512] = "";
bool homeDireitaFTP = false;

// ==============================================================
// VERIFICADOR DE PAINÉIS
// ==============================================================
bool isFtpPanelLocal(bool isEsq) {
    if (ftpSelecionandoUpload) {
        if (!isEsq) return true;
        if (ftpL2State == 1) return true;
        return false;
    }
    else {
        if (!isEsq) return false;
        if (ftpL2State == 1) return false;
        if (ftpL2State == 2) return true;
        return false;
    }
}

// ==============================================================
// BASE DE REDE E CONEXÃO
// ==============================================================
int send_ftp_cmd(int sock, const char* cmd, char* response) {
    if (cmd) { send(sock, cmd, strlen(cmd), 0); send(sock, "\r\n", 2, 0); }
    memset(response, 0, 2048); int total = 0;
    while (total < 2047) {
        char line[512]; memset(line, 0, 512); int idx = 0;
        while (idx < 511) { char c; int n = recv(sock, &c, 1, 0); if (n <= 0) break; line[idx++] = c; if (c == '\n') break; }
        strcat(response, line); total += idx;
        if (idx >= 4 && line[3] == ' ' && isdigit(line[0]) && isdigit(line[1]) && isdigit(line[2])) break;
    } return total;
}

int ftp_connect_control(int srvIdx) {
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in addr; addr.sin_family = AF_INET; addr.sin_port = htons(listaServidoresFTP[srvIdx].port);
    inet_pton(AF_INET, listaServidoresFTP[srvIdx].ip, &addr.sin_addr);
    int flags = fcntl(sock, F_GETFL, 0); fcntl(sock, F_SETFL, flags | O_NONBLOCK);
    int res = connect(sock, (struct sockaddr*)&addr, sizeof(addr));
    if (res < 0) {
        if (errno == EINPROGRESS) {
            fd_set set; FD_ZERO(&set); FD_SET(sock, &set); struct timeval tv; tv.tv_sec = 2; tv.tv_usec = 0;
            res = select(sock + 1, NULL, &set, NULL, &tv); if (res <= 0) { close(sock); return -1; }
            int error = 0; socklen_t len = sizeof(error); getsockopt(sock, SOL_SOCKET, SO_ERROR, &error, &len);
            if (error != 0) { close(sock); return -1; }
        }
        else { close(sock); return -1; }
    }
    fcntl(sock, F_SETFL, flags & ~O_NONBLOCK);
    struct timeval tv2; tv2.tv_sec = 5; tv2.tv_usec = 0;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tv2, sizeof tv2);
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, (const char*)&tv2, sizeof tv2);
    char resp[2048]; send_ftp_cmd(sock, NULL, resp);
    return sock;
}

int ftp_enter_pasv(int ctrl_sock) {
    char resp[2048]; send_ftp_cmd(ctrl_sock, "PASV", resp);
    int h1, h2, h3, h4, p1, p2; char* start = strchr(resp, '('); if (!start) return -1;
    sscanf(start, "(%d,%d,%d,%d,%d,%d)", &h1, &h2, &h3, &h4, &p1, &p2);
    int data_port = (p1 << 8) | p2; char ip[32]; sprintf(ip, "%d.%d.%d.%d", h1, h2, h3, h4);
    int data_sock = socket(AF_INET, SOCK_STREAM, 0); struct sockaddr_in addr;
    addr.sin_family = AF_INET; addr.sin_port = htons(data_port); inet_pton(AF_INET, ip, &addr.sin_addr);
    struct timeval tv; tv.tv_sec = 5; tv.tv_usec = 0; setsockopt(data_sock, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tv, sizeof tv);
    if (connect(data_sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) { close(data_sock); return -1; }
    return data_sock;
}

int ftp_comando_simples(int srvIdx, const char* cmd) {
    int ctrl_sock = ftp_connect_control(srvIdx); if (ctrl_sock < 0) return -1;
    char resp[2048]; char cmdUser[128], cmdPass[128];
    sprintf(cmdUser, "USER %s", listaServidoresFTP[srvIdx].user); send_ftp_cmd(ctrl_sock, cmdUser, resp);
    if (strlen(listaServidoresFTP[srvIdx].pass) > 0) sprintf(cmdPass, "PASS %s", listaServidoresFTP[srvIdx].pass);
    else sprintf(cmdPass, "PASS hyperneiva@ps4.com"); send_ftp_cmd(ctrl_sock, cmdPass, resp);
    int res = send_ftp_cmd(ctrl_sock, cmd, resp);
    send_ftp_cmd(ctrl_sock, "QUIT", resp); close(ctrl_sock); return res;
}

// Igual, mas devolve o código da resposta do servidor (250 = feito), ou -1 sem conexão.
int ftp_comando_codigo(int srvIdx, const char* cmd) {
    int ctrl_sock = ftp_connect_control(srvIdx); if (ctrl_sock < 0) return -1;
    char resp[2048]; char cmdUser[128], cmdPass[128];
    sprintf(cmdUser, "USER %s", listaServidoresFTP[srvIdx].user); send_ftp_cmd(ctrl_sock, cmdUser, resp);
    if (strlen(listaServidoresFTP[srvIdx].pass) > 0) sprintf(cmdPass, "PASS %s", listaServidoresFTP[srvIdx].pass);
    else sprintf(cmdPass, "PASS hyperneiva@ps4.com"); send_ftp_cmd(ctrl_sock, cmdPass, resp);
    send_ftp_cmd(ctrl_sock, cmd, resp);
    int codigo = atoi(resp);
    send_ftp_cmd(ctrl_sock, "QUIT", resp); close(ctrl_sock); return codigo;
}

struct HnSsh;
static bool ftpEhSftp(int idx);
template <typename F> static bool sftpOp(int idx, F op);
bool hnSftpRenomear(struct HnSsh* c, const char* de, const char* para);
void ftp_renomear(int srvIdx, const char* oldPath, const char* newPath) {
    if (ftpEhSftp(srvIdx)) { sftpOp(srvIdx, [&](HnSsh* c) { return hnSftpRenomear(c, oldPath, newPath); }); return; }
    int ctrl_sock = ftp_connect_control(srvIdx); if (ctrl_sock < 0) return;
    char resp[2048]; char cmdUser[128], cmdPass[128];
    sprintf(cmdUser, "USER %s", listaServidoresFTP[srvIdx].user); send_ftp_cmd(ctrl_sock, cmdUser, resp);
    if (strlen(listaServidoresFTP[srvIdx].pass) > 0) sprintf(cmdPass, "PASS %s", listaServidoresFTP[srvIdx].pass);
    else sprintf(cmdPass, "PASS hyperneiva@ps4.com"); send_ftp_cmd(ctrl_sock, cmdPass, resp);
    char cmd1[512], cmd2[512];
    sprintf(cmd1, "RNFR %s", oldPath); send_ftp_cmd(ctrl_sock, cmd1, resp);
    sprintf(cmd2, "RNTO %s", newPath); send_ftp_cmd(ctrl_sock, cmd2, resp);
    send_ftp_cmd(ctrl_sock, "QUIT", resp); close(ctrl_sock);
}

bool parse_ftp_line(char* line, char* nameOut, bool* isDirOut) {
    *isDirOut = false; nameOut[0] = '\0';
    if (line[0] == 'd' || line[0] == '-') {
        *isDirOut = (line[0] == 'd'); char* p = line; int spaces = 0;
        while (*p && spaces < 8) { if (*p == ' ') { spaces++; while (*(p + 1) == ' ') p++; } p++; }
        if (*p) { strcpy(nameOut, p); return true; }
    }
    else if (isdigit(line[0])) {
        if (strstr(line, "<DIR>")) *isDirOut = true; char* p = line; int spaces = 0;
        while (*p && spaces < 3) { if (*p == ' ') { spaces++; while (*(p + 1) == ' ') p++; } p++; }
        if (*p) { strcpy(nameOut, p); return true; }
    } return false;
}

void listarDiretorioDireitaFTP(const char* dirPath) {
    if (strcmp(dirPath, "HOME") == 0) {
        memset(nomes, 0, sizeof(nomes));
        strcpy(nomes[0], "Hyper Neiva"); strcpy(nomes[1], "Raiz"); strcpy(nomes[2], "USB 0"); strcpy(nomes[3], "USB 1");
        totalItens = 4; sel = 0; off = 0; homeDireitaFTP = true; strcpy(pathExplorarDireita, "HOME");
        return;
    }
    homeDireitaFTP = false;
    memset(nomes, 0, sizeof(nomes)); memset(linksAtuais, 0, sizeof(linksAtuais)); memset(marcados, 0, sizeof(marcados)); totalItens = 0;
    strcpy(pathExplorarDireita, dirPath);
    DIR* d = opendir(dirPath);
    if (d) {
        struct dirent* dir;
        while ((dir = readdir(d)) != NULL) {
            if (strcmp(dir->d_name, ".") == 0 || strcmp(dir->d_name, "..") == 0) continue;
            char fullPath[512]; sprintf(fullPath, "%s/%s", dirPath, dir->d_name);
            struct stat st; bool isDir = false;
            if (dir->d_type == DT_DIR || (dir->d_type == DT_UNKNOWN && stat(fullPath, &st) == 0 && S_ISDIR(st.st_mode))) isDir = true;

            if (isDir) { sprintf(nomes[totalItens], "[%s]", dir->d_name); }
            else { strcpy(nomes[totalItens], dir->d_name); }
            totalItens++; if (totalItens >= 2900) break;
        } closedir(d);
    }
    for (int i = 0; i < totalItens - 1; i++) {
        for (int j = 0; j < totalItens - i - 1; j++) {
            bool trocar = false; bool isDir1 = (nomes[j][0] == '['); bool isDir2 = (nomes[j + 1][0] == '[');
            if (isDir1 && !isDir2) trocar = false; else if (!isDir1 && isDir2) trocar = true; else if (strcasecmp(nomes[j], nomes[j + 1]) > 0) trocar = true;
            if (trocar) { char tmp[256]; strcpy(tmp, nomes[j]); strcpy(nomes[j], nomes[j + 1]); strcpy(nomes[j + 1], tmp); }
        }
    }
    if (totalItens == 0) { strcpy(nomes[0], "Pasta Vazia / Acesso Negado"); totalItens = 1; }
    sel = 0; off = 0;
}

// ==============================================================
// FILA INTELIGENTE DE UPLOAD / DOWNLOAD
// ==============================================================
struct FtpTransfer {
    char sourcePath[1024];
    char destPath[1024];
    bool isUpload;
    bool isDir;
    bool mover;      // recortar: apaga a origem depois de confirmar a transferência
    bool concluido;
};

FtpTransfer* ftpFila = NULL;
int ftpFilaCount = 0;
int ftpFilaCurrent = 0;
bool ftpFilaRodando = false;
static int ftpFilaRecusados = 0;

void adicionarFilaFTP(const char* sourcePath, const char* destPath, bool isUpload, bool isDir, bool mover) {
    if (!ftpFila) ftpFila = (FtpTransfer*)malloc(sizeof(FtpTransfer) * 1000);
    if (ftpFilaCount >= 999) { ftpFilaRecusados++; return; }
    strcpy(ftpFila[ftpFilaCount].sourcePath, sourcePath);
    strcpy(ftpFila[ftpFilaCount].destPath, destPath);
    ftpFila[ftpFilaCount].isUpload = isUpload;
    ftpFila[ftpFilaCount].isDir = isDir;
    ftpFila[ftpFilaCount].mover = mover;
    ftpFila[ftpFilaCount].concluido = false;
    ftpFilaCount++;
    if (ftpFilaRodando) totalFilaSessao = ftpFilaCount;
}

void* threadProcessarFilaFTP(void* arg) {
    ftpFilaRodando = true;
    downloadEmSegundoPlano = true; totalFilaSessao = ftpFilaCount;
    progressoAtualDownload = 0.0f; baixadosFilaSessao = 0;
    sprintf(msgDownloadBg, "PREPARANDO FILA FTP...");

    int ctrl_sock = ftp_connect_control(servidorAtualFTPIndex);
    if (ctrl_sock < 0) { ftpFilaRodando = false; ftpFilaCount = 0; ftpFilaCurrent = 0; totalFilaSessao = 0; baixadosFilaSessao = 0; downloadEmSegundoPlano = false; return NULL; }

    char resp[2048]; char cmdUser[128], cmdPass[128]; char cmdSize512[1100];
    sprintf(cmdUser, "USER %s", listaServidoresFTP[servidorAtualFTPIndex].user); send_ftp_cmd(ctrl_sock, cmdUser, resp);
    if (strlen(listaServidoresFTP[servidorAtualFTPIndex].pass) > 0) sprintf(cmdPass, "PASS %s", listaServidoresFTP[servidorAtualFTPIndex].pass); else sprintf(cmdPass, "PASS hyperneiva@ps4.com"); send_ftp_cmd(ctrl_sock, cmdPass, resp);
    send_ftp_cmd(ctrl_sock, "TYPE I", resp);

    while (ftpFilaCurrent < ftpFilaCount) {
        baixadosFilaSessao = ftpFilaCurrent;
        progressoAtualDownload = (float)ftpFilaCurrent / (float)ftpFilaCount;
        FtpTransfer* t = &ftpFila[ftpFilaCurrent];

        if (t->isDir) {
            if (t->isUpload) {
                char cmdMkd[1024]; sprintf(cmdMkd, "MKD %s", t->destPath); send_ftp_cmd(ctrl_sock, cmdMkd, resp);
                DIR* d = opendir(t->sourcePath);
                if (d) {
                    t->concluido = true;
                    struct dirent* dir;
                    while ((dir = readdir(d)) != NULL) {
                        if (strcmp(dir->d_name, ".") == 0 || strcmp(dir->d_name, "..") == 0) continue;
                        char newSrc[1024], newDst[1024];
                        sprintf(newSrc, "%s/%s", t->sourcePath, dir->d_name); sprintf(newDst, "%s/%s", t->destPath, dir->d_name);
                        struct stat st; bool isD = false;
                        if (dir->d_type == DT_DIR || (dir->d_type == DT_UNKNOWN && stat(newSrc, &st) == 0 && S_ISDIR(st.st_mode))) isD = true;
                        adicionarFilaFTP(newSrc, newDst, true, isD, t->mover);
                        totalFilaSessao = ftpFilaCount;
                    } closedir(d);
                }
            }
            else {
                sceKernelMkdir(t->destPath, 0777);
                char cmdCwd[1024]; sprintf(cmdCwd, "CWD %s", t->sourcePath); send_ftp_cmd(ctrl_sock, cmdCwd, resp);
                int data_sock = ftp_enter_pasv(ctrl_sock);
                if (data_sock >= 0) {
                    send_ftp_cmd(ctrl_sock, "LIST", resp);
                    char* list_data = (char*)malloc(1024 * 1024); int list_len = 0; int n;
                    while ((n = recv(data_sock, list_data + list_len, 65536, 0)) > 0) { list_len += n; if (list_len >= 1024 * 1024 - 65536) break; }
                    list_data[list_len] = '\0'; close(data_sock); send_ftp_cmd(ctrl_sock, NULL, resp);
                    t->concluido = resp[0] == '2';

                    char* line = strtok(list_data, "\r\n");
                    while (line) {
                        bool isD = false; char filename[256];
                        if (parse_ftp_line(line, filename, &isD)) {
                            if (strcmp(filename, ".") != 0 && strcmp(filename, "..") != 0) {
                                char newSrc[1024], newDst[1024];
                                sprintf(newSrc, "%s/%s", t->sourcePath, filename); sprintf(newDst, "%s/%s", t->destPath, filename);
                                adicionarFilaFTP(newSrc, newDst, false, isD, t->mover);
                                totalFilaSessao = ftpFilaCount;
                            }
                        } line = strtok(NULL, "\r\n");
                    } free(list_data);
                }
            }
        }
        else {
            if (t->isUpload) {
                char* base = strrchr(t->destPath, '/');
                if (base) {
                    char pPath[1024]; strcpy(pPath, t->destPath); pPath[base - t->destPath] = '\0';
                    char cmdCwd[1024]; sprintf(cmdCwd, "CWD %s", pPath); send_ftp_cmd(ctrl_sock, cmdCwd, resp);
                }
                int data_sock = ftp_enter_pasv(ctrl_sock);
                if (data_sock >= 0) {
                    char* justName = strrchr(t->destPath, '/'); if (justName) justName++; else justName = t->destPath;
                    char cmdStor[512]; sprintf(cmdStor, "STOR %s", justName); send_ftp_cmd(ctrl_sock, cmdStor, resp);
                    bool aceito = resp[0] == '1';
                    bool envioOk = false; uint64_t tamanhoLocal = 0;
                    FILE* f = aceito ? fopen(t->sourcePath, "rb") : NULL;
                    if (f) {
                        fseek(f, 0, SEEK_END); uint64_t totalSize = ftell(f); fseek(f, 0, SEEK_SET);
                        tamanhoLocal = totalSize;
                        unsigned char* buf = (unsigned char*)malloc(65536);
                        if (buf) {
                            int n; uint64_t enviado = 0; int lastPct = -1;
                            envioOk = true;
                            while ((n = fread(buf, 1, 65536, f)) > 0) {
                                if (send(data_sock, buf, n, 0) != n) { envioOk = false; break; }
                                enviado += n;
                                if (totalSize > 0) {
                                    int pct = (int)(((float)enviado / (float)totalSize) * 100.0f);
                                    if (pct != lastPct) { progressoAtualDownload = (float)enviado / (float)totalSize; sprintf(msgDownloadBg, "ENVIANDO LOTE PARA O PC..."); lastPct = pct; }
                                }
                            }
                            if (enviado != totalSize) envioOk = false;
                            free(buf);
                        } fclose(f);
                    }
                    close(data_sock);
                    if (aceito) send_ftp_cmd(ctrl_sock, NULL, resp);
                    t->concluido = aceito && envioOk && resp[0] == '2';
                    // Se o servidor informar o tamanho, ele precisa bater com o arquivo enviado.
                    if (t->concluido && t->mover) {
                        sprintf(cmdSize512, "SIZE %s", t->destPath); send_ftp_cmd(ctrl_sock, cmdSize512, resp);
                        uint64_t tamanhoRemoto = 0;
                        if (strncmp(resp, "213", 3) == 0 && sscanf(resp + 4, "%lu", &tamanhoRemoto) == 1 && tamanhoRemoto != tamanhoLocal) t->concluido = false;
                    }
                }
            }
            else {
                char cmdSize[512]; sprintf(cmdSize, "SIZE %s", t->sourcePath); send_ftp_cmd(ctrl_sock, cmdSize, resp);
                uint64_t totalSize = 0; if (strncmp(resp, "213", 3) == 0) sscanf(resp + 4, "%lu", &totalSize);

                int data_sock = ftp_enter_pasv(ctrl_sock);
                if (data_sock >= 0) {
                    char cmdRetr[512]; sprintf(cmdRetr, "RETR %s", t->sourcePath); send_ftp_cmd(ctrl_sock, cmdRetr, resp);
                    bool aceito = resp[0] == '1';
                    bool recebeuOk = false;
                    FILE* f = aceito ? fopen(t->destPath, "wb") : NULL;
                    if (f) {
                        unsigned char* buf = (unsigned char*)malloc(65536);
                        if (buf) {
                            int n; uint64_t baixado = 0; int lastPct = -1;
                            recebeuOk = true;
                            while ((n = recv(data_sock, buf, 65536, 0)) > 0) {
                                if (fwrite(buf, 1, n, f) != (size_t)n) { recebeuOk = false; break; }
                                baixado += n;
                                if (totalSize > 0) {
                                    int pct = (int)(((float)baixado / (float)totalSize) * 100.0f);
                                    if (pct != lastPct) { progressoAtualDownload = (float)baixado / (float)totalSize; sprintf(msgDownloadBg, "BAIXANDO LOTE..."); lastPct = pct; }
                                }
                            }
                            if (totalSize > 0 && baixado != totalSize) recebeuOk = false;
                            free(buf);
                        }
                        if (fclose(f) != 0) recebeuOk = false;
                    }
                    close(data_sock);
                    if (aceito) send_ftp_cmd(ctrl_sock, NULL, resp);
                    t->concluido = aceito && recebeuOk && resp[0] == '2';
                }

                char* ext = strrchr(t->destPath, '.');
                if (ext && (strcasecmp(ext, ".pkg") == 0 || strcasecmp(ext, ".PKG") == 0)) {
                    char justName[256]; char* bName = strrchr(t->destPath, '/'); if (bName) strcpy(justName, bName + 1); else strcpy(justName, t->destPath);
                    sceKernelMkdir("/data/pkg", 0777); char destino[512]; sprintf(destino, "/data/pkg/%s", justName); rename(t->destPath, destino);
                    downloadEmSegundoPlano = false;
                    instalarPkgLocal(destino);
                    downloadEmSegundoPlano = true;
                }
            }
        }
        ftpFilaCurrent++;
    }

    // Recortar: só apaga o que chegou inteiro. Filhos vêm depois dos pais na fila, então de trás
    // para a frente as pastas ficam vazias antes de serem removidas; uma pasta com arquivo que
    // falhou não está vazia e continua lá, com o arquivo.
    int falhas = ftpFilaRecusados; bool moveu = false;
    for (int i = ftpFilaCount - 1; i >= 0; i--) {
        FtpTransfer* t = &ftpFila[i];
        if (!t->concluido) { falhas++; continue; }
        if (!t->mover) continue;
        moveu = true;
        if (t->isUpload) {
            if (t->isDir) sceKernelRmdir(t->sourcePath); else unlink(t->sourcePath);
        }
        else {
            char cmdApagar[1100]; sprintf(cmdApagar, "%s %s", t->isDir ? "RMD" : "DELE", t->sourcePath);
            send_ftp_cmd(ctrl_sock, cmdApagar, resp);
        }
    }
    ftpFilaRecusados = 0;

    send_ftp_cmd(ctrl_sock, "QUIT", resp); close(ctrl_sock);
    ftpFilaRodando = false; ftpFilaCount = 0; ftpFilaCurrent = 0;
    downloadEmSegundoPlano = false;
    if (falhas > 0) snprintf(msgStatus, sizeof(msgStatus), "%d ITEM(NS) FALHARAM! ORIGEM MANTIDA", falhas);
    else sprintf(msgStatus, moveu ? "ARQUIVOS MOVIDOS!" : "TRANSFERENCIA CONCLUIDA!");
    msgTimer = 240;

    // ATUALIZAÇÃO REMOVIDA A PEDIDO DO UTILIZADOR PARA NÃO REDIRECIONAR / LIMPAR A TELA!

    return NULL;
}


// ==============================================================
// SFTP E SSH (ssh_ps4.h, no network.cpp): servidor do tipo SFTP ou SSH usa estas funções no lugar
// dos comandos FTP. A tela usa uma conexão guardada; as filas e cópias abrem a delas.
// ==============================================================
struct HnSsh;
HnSsh* hnSftpAbrir(int srvIdx, char* erro, int tamErro);
void hnSftpFechar(HnSsh* c);
bool hnSftpCaminhoReal(HnSsh* c, const char* caminho, char* saida, int tam);
int hnSftpListar(HnSsh* c, const char* caminho, void (*cb)(void* u, const char* nome, bool pasta, uint64_t tam), void* u);
int64_t hnSftpTamanho(HnSsh* c, const char* caminho);
bool hnSftpBaixar(HnSsh* c, const char* remoto, const char* local, void (*progresso)(uint64_t feito, uint64_t total));
bool hnSftpEnviar(HnSsh* c, const char* local, const char* remoto, void (*progresso)(uint64_t feito, uint64_t total));
bool hnSftpCriarPasta(HnSsh* c, const char* caminho);
bool hnSftpRenomear(HnSsh* c, const char* de, const char* para);
bool hnSftpApagar(HnSsh* c, const char* caminho, bool pasta, bool recursivo);
void sshTerminalAbrir(int srvIdx);

static bool ftpEhSftp(int idx) { return idx >= 0 && idx < totalServidoresFTP && listaServidoresFTP[idx].tipo != FTP_TIPO_FTP; }

static pthread_mutex_t sftpTrava = PTHREAD_MUTEX_INITIALIZER;
static HnSsh* sftpCache = NULL;
static int sftpCacheIdx = -1;
static void sftpDescartar() { if (sftpCache) hnSftpFechar(sftpCache); sftpCache = NULL; sftpCacheIdx = -1; }
// Roda op na conexão guardada (abre se precisar). Se falhar, reconecta uma vez: o servidor pode ter
// fechado a sessão parada.
template <typename F> static bool sftpOp(int idx, F op) {
    pthread_mutex_lock(&sftpTrava);
    bool ok = false;
    for (int tentativa = 0; tentativa < 2 && !ok; tentativa++) {
        if (!sftpCache || sftpCacheIdx != idx) {
            sftpDescartar();
            char erro[240] = "";
            sftpCache = hnSftpAbrir(idx, erro, sizeof(erro));
            if (!sftpCache) { snprintf(msgStatus, sizeof(msgStatus), "%.120s", erro); msgTimer = 400; break; }
            sftpCacheIdx = idx;
        }
        ok = op(sftpCache);
        if (!ok && tentativa == 0) sftpDescartar();
    }
    pthread_mutex_unlock(&sftpTrava);
    return ok;
}

struct SftpListaCtx { char (*n)[256]; char (*l)[1024]; bool* m; int total; const char* base; };
static void sftpListaCb(void* u, const char* nome, bool pasta, uint64_t) {
    SftpListaCtx* c = (SftpListaCtx*)u;
    if (c->total >= 2900) return;
    const char* sep = strcmp(c->base, "/") == 0 ? "" : "/";
    if (pasta) { snprintf(c->n[c->total], 256, "[%s]", nome); snprintf(c->l[c->total], 1024, "%s%s%s/", c->base, sep, nome); }
    else { snprintf(c->n[c->total], 256, "%s", nome); snprintf(c->l[c->total], 1024, "%s%s%s", c->base, sep, nome); }
    c->total++;
}
// Pastas primeiro, depois por nome (o servidor SFTP devolve fora de ordem).
static void sftpOrdenar(char (*n)[256], char (*l)[1024], int total) {
    static char tn[256], tl[1024];
    for (int i = 1; i < total; i++) {
        memcpy(tn, n[i], 256); memcpy(tl, l[i], 1024);
        bool dirI = tn[0] == '[';
        int j = i - 1;
        while (j >= 0) {
            bool dirJ = n[j][0] == '[';
            bool maior = (dirJ != dirI) ? !dirJ : strcasecmp(n[j], tn) > 0;
            if (!maior) break;
            memcpy(n[j + 1], n[j], 256); memcpy(l[j + 1], l[j], 1024); j--;
        }
        memcpy(n[j + 1], tn, 256); memcpy(l[j + 1], tl, 1024);
    }
}
// Lista no painel (esquerdo ou direito). "/" na primeira abertura vira a pasta do usuário.
static bool sftpListarPainel(int idx, const char* path, bool esq) {
    char* atual = esq ? currentFtpPathEsq : currentFtpPathDir;
    char alvo[1024]; snprintf(alvo, sizeof(alvo), "%s", path && path[0] ? path : "/");
    int tam = (int)strlen(alvo); if (tam > 1 && alvo[tam - 1] == '/') alvo[tam - 1] = 0;
    char (*n)[256] = esq ? nomesEsq : nomes; char (*l)[1024] = esq ? linksAtuaisEsq : linksAtuais; bool* m = esq ? marcadosEsq : marcados;
    int total = -1;
    bool ok = sftpOp(idx, [&](HnSsh* c) {
        memset(n, 0, sizeof(char[256]) * 3000); memset(l, 0, sizeof(char[1024]) * 3000); memset(m, 0, sizeof(bool) * 3000);
        SftpListaCtx ctx = { n, l, m, 0, alvo };
        total = hnSftpListar(c, alvo, sftpListaCb, &ctx);
        if (total < 0) return false;
        total = ctx.total;
        return true;
    });
    if (!ok) { snprintf(msgStatus, sizeof(msgStatus), "SFTP: NAO CONSEGUI ABRIR %.80s", alvo); msgTimer = 300; return false; }
    strcpy(atual, alvo);
    sftpOrdenar(n, l, total);
    if (total == 0) { strcpy(n[0], "Pasta Vazia"); total = 1; }
    if (esq) { totalItensEsq = total; menuAtualEsq = MENU_BAIXAR_FTP_LISTA; selEsq = 0; offEsq = 0; }
    else { totalItens = total; menuAtual = MENU_BAIXAR_FTP_LISTA; sel = 0; off = 0; }
    return true;
}

static const char* sftpMsg = "TRANSFERINDO...";
static void sftpProgresso(uint64_t feito, uint64_t total) {
    static int ultimo = -1;
    if (!total) return;
    int pct = (int)(feito * 100 / total);
    if (pct == ultimo) return;
    ultimo = pct;
    progressoAtualDownload = (float)feito / (float)total;
    snprintf(msgDownloadBg, sizeof(msgDownloadBg), "%s %d%%", sftpMsg, pct);
}

struct SftpFilhosCtx { const char* origem; const char* destino; bool mover; };
static void sftpFilhosCb(void* u, const char* nome, bool pasta, uint64_t) {
    SftpFilhosCtx* c = (SftpFilhosCtx*)u;
    char src[1024], dst[1024];
    snprintf(src, sizeof(src), "%s/%s", c->origem, nome); snprintf(dst, sizeof(dst), "%s/%s", c->destino, nome);
    adicionarFilaFTP(src, dst, false, pasta, c->mover);
    totalFilaSessao = ftpFilaCount;
}

void* threadProcessarFilaSFTP(void*) {
    downloadEmSegundoPlano = true; totalFilaSessao = ftpFilaCount;
    progressoAtualDownload = 0.0f; baixadosFilaSessao = 0;
    sprintf(msgDownloadBg, "CONECTANDO (SFTP)...");
    char erro[240] = "";
    HnSsh* c = hnSftpAbrir(servidorAtualFTPIndex, erro, sizeof(erro));
    if (!c) {
        snprintf(msgStatus, sizeof(msgStatus), "%.120s", erro); msgTimer = 400;
        ftpFilaRodando = false; ftpFilaCount = 0; ftpFilaCurrent = 0; totalFilaSessao = 0; baixadosFilaSessao = 0; downloadEmSegundoPlano = false;
        return NULL;
    }
    while (ftpFilaCurrent < ftpFilaCount) {
        baixadosFilaSessao = ftpFilaCurrent;
        progressoAtualDownload = (float)ftpFilaCurrent / (float)ftpFilaCount;
        FtpTransfer* t = &ftpFila[ftpFilaCurrent];
        if (t->isDir) {
            if (t->isUpload) {
                hnSftpCriarPasta(c, t->destPath);   // se já existe, segue
                DIR* d = opendir(t->sourcePath);
                if (d) {
                    t->concluido = true;
                    struct dirent* dir;
                    while ((dir = readdir(d)) != NULL) {
                        if (strcmp(dir->d_name, ".") == 0 || strcmp(dir->d_name, "..") == 0) continue;
                        char newSrc[1024], newDst[1024];
                        snprintf(newSrc, sizeof(newSrc), "%s/%s", t->sourcePath, dir->d_name); snprintf(newDst, sizeof(newDst), "%s/%s", t->destPath, dir->d_name);
                        struct stat st; bool isD = false;
                        if (dir->d_type == DT_DIR || (dir->d_type == DT_UNKNOWN && stat(newSrc, &st) == 0 && S_ISDIR(st.st_mode))) isD = true;
                        adicionarFilaFTP(newSrc, newDst, true, isD, t->mover);
                        totalFilaSessao = ftpFilaCount;
                    }
                    closedir(d);
                }
            }
            else {
                sceKernelMkdir(t->destPath, 0777);
                SftpFilhosCtx ctx = { t->sourcePath, t->destPath, t->mover };
                t->concluido = hnSftpListar(c, t->sourcePath, sftpFilhosCb, &ctx) >= 0;
            }
        }
        else if (t->isUpload) {
            sftpMsg = "ENVIANDO (SFTP)";
            t->concluido = hnSftpEnviar(c, t->sourcePath, t->destPath, sftpProgresso);
        }
        else {
            sftpMsg = "BAIXANDO (SFTP)";
            t->concluido = hnSftpBaixar(c, t->sourcePath, t->destPath, sftpProgresso);
            char* ext = strrchr(t->destPath, '.');
            if (t->concluido && ext && strcasecmp(ext, ".pkg") == 0) {
                char justName[256]; char* bName = strrchr(t->destPath, '/'); snprintf(justName, sizeof(justName), "%s", bName ? bName + 1 : t->destPath);
                sceKernelMkdir("/data/pkg", 0777); char destino[512]; snprintf(destino, sizeof(destino), "/data/pkg/%s", justName); rename(t->destPath, destino);
                downloadEmSegundoPlano = false;
                instalarPkgLocal(destino);
                downloadEmSegundoPlano = true;
            }
        }
        ftpFilaCurrent++;
    }
    // Recortar: mesma regra do FTP (só o que chegou inteiro; pasta só se ficou vazia).
    int falhas = ftpFilaRecusados; bool moveu = false;
    for (int i = ftpFilaCount - 1; i >= 0; i--) {
        FtpTransfer* t = &ftpFila[i];
        if (!t->concluido) { falhas++; continue; }
        if (!t->mover) continue;
        moveu = true;
        if (t->isUpload) { if (t->isDir) sceKernelRmdir(t->sourcePath); else unlink(t->sourcePath); }
        else hnSftpApagar(c, t->sourcePath, t->isDir, false);
    }
    ftpFilaRecusados = 0;
    hnSftpFechar(c);
    ftpFilaRodando = false; ftpFilaCount = 0; ftpFilaCurrent = 0;
    downloadEmSegundoPlano = false;
    if (falhas > 0) snprintf(msgStatus, sizeof(msgStatus), "%d ITEM(NS) FALHARAM! ORIGEM MANTIDA", falhas);
    else sprintf(msgStatus, moveu ? "ARQUIVOS MOVIDOS!" : "TRANSFERENCIA CONCLUIDA!");
    msgTimer = 240;
    return NULL;
}

// Cópia dentro do servidor (copiar/colar no próprio SFTP): baixa para um temporário e envia de volta.
struct SftpCopiaCtx { HnSsh* c; const char* origem; const char* destino; const char* tmp; int* seq; bool ok; };
static bool sftpCopiarRemoto(HnSsh* c, const char* origem, const char* destino, bool pasta, const char* tmp, int* seq);
static void sftpCopiaCb(void* u, const char* nome, bool pasta, uint64_t) {
    SftpCopiaCtx* x = (SftpCopiaCtx*)u;
    char src[1024], dst[1024];
    snprintf(src, sizeof(src), "%s/%s", x->origem, nome); snprintf(dst, sizeof(dst), "%s/%s", x->destino, nome);
    if (!sftpCopiarRemoto(x->c, src, dst, pasta, x->tmp, x->seq)) x->ok = false;
}
static bool sftpCopiarRemoto(HnSsh* c, const char* origem, const char* destino, bool pasta, const char* tmp, int* seq) {
    if (pasta) {
        hnSftpCriarPasta(c, destino);
        SftpCopiaCtx x = { c, origem, destino, tmp, seq, true };
        return hnSftpListar(c, origem, sftpCopiaCb, &x) >= 0 && x.ok;
    }
    char temp[1024]; snprintf(temp, sizeof(temp), "%s/copia_%d.tmp", tmp, (*seq)++);
    bool ok = hnSftpBaixar(c, origem, temp, NULL) && hnSftpEnviar(c, temp, destino, NULL);
    unlink(temp);
    return ok;
}

void iniciarProcessamentoFilaFTP() {
    if (ftpFilaRodando || ftpFilaCount == 0) return;
    ftpFilaRodando = true;
    pthread_t tId;
    if (pthread_create(&tId, NULL, ftpEhSftp(servidorAtualFTPIndex) ? threadProcessarFilaSFTP : threadProcessarFilaFTP, NULL) != 0) {
        ftpFilaRodando = false; ftpFilaCount = 0; ftpFilaCurrent = 0; totalFilaSessao = 0; baixadosFilaSessao = 0; downloadEmSegundoPlano = false;
        return;
    }
    pthread_detach(tId);
}

void salvarServidoresFTP() {
    pthread_mutex_lock(&sftpTrava); sftpDescartar(); pthread_mutex_unlock(&sftpTrava);   // dados do servidor podem ter mudado
    FILE* f = fopen("/data/HyperNeiva/configuracao/ftp_servers_v2.txt", "w"); if (f) { for (int i = 0; i < totalServidoresFTP; i++) { fprintf(f, "%s|%s|%d|%s|%s|%d|%s\n", listaServidoresFTP[i].name, listaServidoresFTP[i].ip, listaServidoresFTP[i].port, listaServidoresFTP[i].user, listaServidoresFTP[i].pass, listaServidoresFTP[i].tipo, listaServidoresFTP[i].chave); } fclose(f); } }
void carregarServidoresFTP() {
    sceKernelMkdir("/data/HyperNeiva", 0777); sceKernelMkdir("/data/HyperNeiva/configuracao", 0777); totalServidoresFTP = 0;
    FILE* f = fopen("/data/HyperNeiva/configuracao/ftp_servers_v2.txt", "r");
    if (f) {
        char linha[512];
        while (fgets(linha, sizeof(linha), f) && totalServidoresFTP < 100) {
            linha[strcspn(linha, "\r\n")] = 0; if (strlen(linha) < 5) continue;
            char* p1 = strchr(linha, '|'); if (!p1) continue; *p1 = '\0'; char* p2 = strchr(p1 + 1, '|'); if (!p2) continue; *p2 = '\0'; char* p3 = strchr(p2 + 1, '|'); if (!p3) continue; *p3 = '\0'; char* p4 = strchr(p3 + 1, '|'); if (p4) *p4 = '\0';
            char* p5 = p4 ? strchr(p4 + 1, '|') : NULL; if (p5) *p5 = '\0';
            char* p6 = p5 ? strchr(p5 + 1, '|') : NULL; if (p6) *p6 = '\0';
            memset(&listaServidoresFTP[totalServidoresFTP], 0, sizeof(FtpServer));
            if (p5) { int t = atoi(p5 + 1); listaServidoresFTP[totalServidoresFTP].tipo = (t >= 0 && t <= 2) ? t : 0; }
            if (p6) snprintf(listaServidoresFTP[totalServidoresFTP].chave, sizeof(listaServidoresFTP[0].chave), "%s", p6 + 1);
            strcpy(listaServidoresFTP[totalServidoresFTP].name, linha); strcpy(listaServidoresFTP[totalServidoresFTP].ip, p1 + 1);
            listaServidoresFTP[totalServidoresFTP].port = atoi(p2 + 1); strcpy(listaServidoresFTP[totalServidoresFTP].user, p3 + 1);
            if (p4) strcpy(listaServidoresFTP[totalServidoresFTP].pass, p4 + 1); else strcpy(listaServidoresFTP[totalServidoresFTP].pass, ""); totalServidoresFTP++;
        } fclose(f);
    }
    if (totalServidoresFTP == 0) { memset(&listaServidoresFTP[0], 0, sizeof(FtpServer)); strcpy(listaServidoresFTP[0].name, "PC do Marcao"); strcpy(listaServidoresFTP[0].ip, "192.168.0.5"); listaServidoresFTP[0].port = 21; strcpy(listaServidoresFTP[0].user, "anonymous"); strcpy(listaServidoresFTP[0].pass, ""); totalServidoresFTP = 1; salvarServidoresFTP(); }
}

void preencherMenuFTPServidores(bool isUpload) {
    ftpSelecionandoUpload = isUpload; carregarServidoresFTP();
    memset(nomes, 0, sizeof(nomes)); memset(linksAtuais, 0, sizeof(linksAtuais));
    strcpy(nomes[0], "[+] Adicionar Novo Servidor"); totalItens = 1;
    static const char* rotulo[3] = { "", " [SFTP]", " [SSH]" };
    for (int i = 0; i < totalServidoresFTP; i++) { snprintf(nomes[totalItens], 256, "%s%s (%s:%d)", listaServidoresFTP[i].name, rotulo[listaServidoresFTP[i].tipo % 3], listaServidoresFTP[i].ip, listaServidoresFTP[i].port); totalItens++; }
    // O computador com o HyperNeivaPC.exe aberto (network.cpp): ver/controlar a tela e copiar arquivos.
    strcpy(nomes[totalItens++], "[PC] Tela do PC (ver e controlar)");
    strcpy(nomes[totalItens++], "[PC] Arquivos do PC (copiar para o PS4)");
    menuAtual = MENU_BAIXAR_FTP_SERVIDORES; sel = 0; off = 0;
}

void preencherMenuEditarServidor(int index) {
    memset(nomes, 0, sizeof(nomes));
    sprintf(nomes[0], "Nome: %s", listaServidoresFTP[index].name); sprintf(nomes[1], "IP: %s", listaServidoresFTP[index].ip);
    sprintf(nomes[2], "Porta: %d", listaServidoresFTP[index].port); sprintf(nomes[3], "Usuario: %s", listaServidoresFTP[index].user);
    sprintf(nomes[4], "Senha: %s", strlen(listaServidoresFTP[index].pass) > 0 ? "****" : "(vazio)");
    static const char* tipos[3] = { "Tipo: FTP", "Tipo: SFTP (arquivos por SSH)", "Tipo: SSH (terminal e arquivos)" };
    strcpy(nomes[5], tipos[listaServidoresFTP[index].tipo % 3]);
    snprintf(nomes[6], 256, "Chave SSH: %s", listaServidoresFTP[index].chave[0] ? listaServidoresFTP[index].chave : "(nenhuma, usa a senha)");
    strcpy(nomes[7], "[ SALVAR SERVIDOR ]"); strcpy(nomes[8], "[ DELETAR SERVIDOR ]");
    totalItens = 9;
    if (listaServidoresFTP[index].tipo != FTP_TIPO_FTP) { strcpy(nomes[9], "[ ABRIR TERMINAL SSH ]"); strcpy(nomes[10], "[ ABRIR ARQUIVOS (SFTP) ]"); totalItens = 11; }
    menuAtual = MENU_BAIXAR_FTP_EDITAR_SERVIDOR; sel = 0; off = 0;
}

volatile bool esperandoInputFTP = false; wchar_t textoTecladoFTP[256] = L""; int campoSendoEditado = -1;

void* threadPollerIMEFTP(void* arg) {
    while (esperandoInputFTP) {
        int status = (int)sceImeDialogGetStatus();
        if (status != 1 && status != 0) {
            OrbisDialogResult res; memset(&res, 0, sizeof(res)); sceImeDialogGetResult(&res); int32_t buttonId = *(int32_t*)&res;
            if (buttonId == 0) {
                char txtFinal[256]; memset(txtFinal, 0, sizeof(txtFinal)); uint16_t* bufRead = (uint16_t*)textoTecladoFTP; int len = 0;
                for (int i = 0; i < 255; i++) { if (bufRead[i] == 0x0000) break; txtFinal[len++] = (char)bufRead[i]; } txtFinal[len] = '\0';
                if (campoSendoEditado == 0) strcpy(listaServidoresFTP[servidorAtualFTPIndex].name, txtFinal);
                else if (campoSendoEditado == 1) strcpy(listaServidoresFTP[servidorAtualFTPIndex].ip, txtFinal);
                else if (campoSendoEditado == 2) listaServidoresFTP[servidorAtualFTPIndex].port = atoi(txtFinal);
                else if (campoSendoEditado == 3) strcpy(listaServidoresFTP[servidorAtualFTPIndex].user, txtFinal);
                else if (campoSendoEditado == 4) strcpy(listaServidoresFTP[servidorAtualFTPIndex].pass, txtFinal);
                else if (campoSendoEditado == 6) snprintf(listaServidoresFTP[servidorAtualFTPIndex].chave, sizeof(listaServidoresFTP[0].chave), "%s", txtFinal);
                else if (campoSendoEditado == 10) {
                    bool isEsq = (painelDuplo && painelAtivo == 0); bool isLocal = isFtpPanelLocal(isEsq);
                    if (isLocal) {
                        char* pPath = isEsq ? pathExplorarEsq : pathExplorarDireita;
                        if (strcmp(pPath, "HOME") == 0) {
                            sprintf(msgStatus, "NAO PERMITIDO NA TELA HOME!"); msgTimer = 180;
                        }
                        else {
                            char newDir[1024]; sprintf(newDir, "%s%s%s", pPath, strcmp(pPath, "/") == 0 ? "" : "/", txtFinal);
                            sceKernelMkdir(newDir, 0777);
                            if (isEsq) listarDiretorioEsq(pathExplorarEsq); else listarDiretorioDireitaFTP(pathExplorarDireita);
                            sprintf(msgStatus, "PASTA LOCAL CRIADA!"); msgTimer = 180;
                        }
                    }
                    else {
                        char pPath[1024]; strcpy(pPath, isEsq ? currentFtpPathEsq : currentFtpPathDir);
                        char cmd[1024]; sprintf(cmd, "MKD %s%s%s", pPath, strcmp(pPath, "/") == 0 ? "" : "/", txtFinal);
                        if (ftpEhSftp(servidorAtualFTPIndex)) sftpOp(servidorAtualFTPIndex, [&](HnSsh* c) { return hnSftpCriarPasta(c, cmd + 4); });
                        else ftp_comando_simples(servidorAtualFTPIndex, cmd);
                        if (isEsq) acessarFTPEsq(servidorAtualFTPIndex, currentFtpPathEsq); else acessarFTPDir(servidorAtualFTPIndex, currentFtpPathDir);
                        sprintf(msgStatus, "PASTA FTP CRIADA!"); msgTimer = 180;
                    }
                }
                else if (campoSendoEditado == 11) {
                    bool isEsq = (painelDuplo && painelAtivo == 0); bool isLocal = isFtpPanelLocal(isEsq);
                    if (isLocal) {
                        char* pPath = isEsq ? pathExplorarEsq : pathExplorarDireita;
                        if (strcmp(pPath, "HOME") == 0) {
                            sprintf(msgStatus, "NAO PERMITIDO NA TELA HOME!"); msgTimer = 180;
                        }
                        else {
                            char newPath[1024]; sprintf(newPath, "%s%s%s", pPath, strcmp(pPath, "/") == 0 ? "" : "/", txtFinal);
                            rename(pathSendoRenomeado, newPath);
                            if (isEsq) listarDiretorioEsq(pathExplorarEsq); else listarDiretorioDireitaFTP(pathExplorarDireita);
                            sprintf(msgStatus, "RENOMEADO COM SUCESSO!"); msgTimer = 180;
                        }
                    }
                    else {
                        char pPath[1024]; strcpy(pPath, isEsq ? currentFtpPathEsq : currentFtpPathDir);
                        char newP[1024]; sprintf(newP, "%s%s%s", pPath, strcmp(pPath, "/") == 0 ? "" : "/", txtFinal);
                        ftp_renomear(servidorAtualFTPIndex, pathSendoRenomeado, newP);
                        if (isEsq) acessarFTPEsq(servidorAtualFTPIndex, currentFtpPathEsq); else acessarFTPDir(servidorAtualFTPIndex, currentFtpPathDir);
                        sprintf(msgStatus, "RENOMEADO COM SUCESSO!"); msgTimer = 180;
                    }
                }
                if (campoSendoEditado <= 6) preencherMenuEditarServidor(servidorAtualFTPIndex);
            } sceImeDialogTerm(); esperandoInputFTP = false; break;
        } sceKernelUsleep(100 * 1000);
    } return NULL;
}

void abrirTecladoEdicaoFTP(int32_t uId, int campo) {
    campoSendoEditado = campo;
    OrbisImeDialogSetting param; memset(&param, 0, sizeof(param)); memset(textoTecladoFTP, 0, sizeof(textoTecladoFTP));
    char atualText[256] = "";
    if (campo == 0) strcpy(atualText, listaServidoresFTP[servidorAtualFTPIndex].name); else if (campo == 1) strcpy(atualText, listaServidoresFTP[servidorAtualFTPIndex].ip);
    else if (campo == 2) sprintf(atualText, "%d", listaServidoresFTP[servidorAtualFTPIndex].port); else if (campo == 3) strcpy(atualText, listaServidoresFTP[servidorAtualFTPIndex].user);
    else if (campo == 4) strcpy(atualText, listaServidoresFTP[servidorAtualFTPIndex].pass);
    else if (campo == 6) snprintf(atualText, sizeof(atualText), "%s", listaServidoresFTP[servidorAtualFTPIndex].chave[0] ? listaServidoresFTP[servidorAtualFTPIndex].chave : "/data/HyperNeiva/ssh/id_ed25519");
    if (campo == 11) { char* pt = strrchr(pathSendoRenomeado, '/'); if (pt) strcpy(atualText, pt + 1); else strcpy(atualText, pathSendoRenomeado); }

    uint16_t* wPtr = (uint16_t*)textoTecladoFTP; for (int i = 0; atualText[i]; i++) wPtr[i] = atualText[i];
    param.userId = uId; param.maxTextLength = 255; param.inputTextBuffer = textoTecladoFTP;
    if (campo == 0) param.title = L"Editar Nome do Servidor"; else if (campo == 1) param.title = L"Editar IP do Computador";
    else if (campo == 2) param.title = listaServidoresFTP[servidorAtualFTPIndex].tipo != FTP_TIPO_FTP ? L"Editar Porta (SSH normalmente 22)" : L"Editar Porta (Normalmente 21)"; else if (campo == 3) param.title = L"Editar Usuario";
    else if (campo == 4) param.title = L"Editar Senha"; else if (campo == 10) param.title = L"Nome da Nova Pasta";
    else if (campo == 11) param.title = L"Renomear Arquivo/Pasta";
    else if (campo == 6) param.title = L"Chave privada SSH (arquivo no PS4, vazio = senha)";
    param.type = (OrbisImeType)0;

    if (sceImeDialogInit(&param, NULL) >= 0) { esperandoInputFTP = true; pthread_t t; pthread_create(&t, NULL, threadPollerIMEFTP, NULL); pthread_detach(t); }
}

void acessarFTPDir(int index, const char* path) {
    if (ftpEhSftp(index)) { sftpListarPainel(index, path, false); return; }
    int ctrl_sock = ftp_connect_control(index); if (ctrl_sock < 0) return;
    char resp[2048]; char cmdUser[128], cmdPass[128];
    sprintf(cmdUser, "USER %s", listaServidoresFTP[index].user); send_ftp_cmd(ctrl_sock, cmdUser, resp);
    if (strlen(listaServidoresFTP[index].pass) > 0) sprintf(cmdPass, "PASS %s", listaServidoresFTP[index].pass); else sprintf(cmdPass, "PASS hyperneiva@ps4.com"); send_ftp_cmd(ctrl_sock, cmdPass, resp);
    char cmdCwd[1024]; sprintf(cmdCwd, "CWD %s", path); send_ftp_cmd(ctrl_sock, cmdCwd, resp); strcpy(currentFtpPathDir, path);
    int data_sock = ftp_enter_pasv(ctrl_sock); if (data_sock < 0) { close(ctrl_sock); return; }

    send_ftp_cmd(ctrl_sock, "LIST", resp);
    char* list_data = (char*)malloc(1024 * 1024); int list_len = 0; int n;
    while ((n = recv(data_sock, list_data + list_len, 65536, 0)) > 0) { list_len += n; if (list_len >= 1024 * 1024 - 65536) break; }
    list_data[list_len] = '\0'; close(data_sock); send_ftp_cmd(ctrl_sock, NULL, resp); close(ctrl_sock);

    memset(nomes, 0, sizeof(nomes)); memset(linksAtuais, 0, sizeof(linksAtuais)); memset(marcados, 0, sizeof(marcados)); totalItens = 0;
    char* line = strtok(list_data, "\r\n");
    while (line && totalItens < 2900) {
        bool isDir = false; char filename[256];
        if (parse_ftp_line(line, filename, &isDir)) {
            if (strcmp(filename, ".") != 0 && strcmp(filename, "..") != 0) {
                if (isDir) { sprintf(nomes[totalItens], "[%s]", filename); sprintf(linksAtuais[totalItens], "%s%s%s/", currentFtpPathDir, strcmp(currentFtpPathDir, "/") == 0 ? "" : "/", filename); }
                else { strcpy(nomes[totalItens], filename); sprintf(linksAtuais[totalItens], "%s%s%s", currentFtpPathDir, strcmp(currentFtpPathDir, "/") == 0 ? "" : "/", filename); }
                totalItens++;
            }
        } line = strtok(NULL, "\r\n");
    } free(list_data);
    if (totalItens == 0) { strcpy(nomes[0], "Pasta Vazia"); totalItens = 1; }
    menuAtual = MENU_BAIXAR_FTP_LISTA; sel = 0; off = 0;
}

void acessarFTP(int index, const char* path) {
    servidorAtualFTPIndex = index;
    sprintf(msgStatus, "CONECTANDO..."); msgTimer = 180;

    char inicio[1024]; snprintf(inicio, sizeof(inicio), "%s", path);
    if (ftpEhSftp(index)) {
        bool ok = sftpOp(index, [&](HnSsh* c) {
            if (strcmp(inicio, "/") == 0) { char casa[1024]; if (hnSftpCaminhoReal(c, ".", casa, sizeof(casa))) snprintf(inicio, sizeof(inicio), "%s", casa); }
            return true;
        });
        if (!ok) return;   // a mensagem do erro (endereço, login, chave) já está em msgStatus
    }
    else {
        int ctrl_sock = ftp_connect_control(index);
        if (ctrl_sock < 0) { sprintf(msgStatus, "PC NAO ENCONTRADO!"); msgTimer = 400; return; }
        close(ctrl_sock);
    }

    strcpy(currentFtpPathEsq, inicio);
    strcpy(currentFtpPathDir, inicio);

    if (ftpSelecionandoUpload) {
        ftpL2State = 0; painelDuplo = false; painelAtivo = 1;
        listarDiretorioDireitaFTP("HOME");
    }
    else {
        ftpL2State = 0; painelDuplo = false; painelAtivo = 1;
        acessarFTPDir(index, currentFtpPathDir);
    }

    menuAtual = MENU_BAIXAR_FTP_LISTA;
    sprintf(msgStatus, "EXPLORADOR ABERTO. APERTE L2."); msgTimer = 180;
}

void acessarFTPEsq(int index, const char* path) {
    if (ftpEhSftp(index)) { sftpListarPainel(index, path, true); return; }
    int ctrl_sock = ftp_connect_control(index); if (ctrl_sock < 0) return;
    char resp[2048]; char cmdUser[128], cmdPass[128];
    sprintf(cmdUser, "USER %s", listaServidoresFTP[index].user); send_ftp_cmd(ctrl_sock, cmdUser, resp);
    if (strlen(listaServidoresFTP[index].pass) > 0) sprintf(cmdPass, "PASS %s", listaServidoresFTP[index].pass); else sprintf(cmdPass, "PASS hyperneiva@ps4.com"); send_ftp_cmd(ctrl_sock, cmdPass, resp);
    char cmdCwd[1024]; sprintf(cmdCwd, "CWD %s", path); send_ftp_cmd(ctrl_sock, cmdCwd, resp); strcpy(currentFtpPathEsq, path);
    int data_sock = ftp_enter_pasv(ctrl_sock); if (data_sock < 0) { close(ctrl_sock); return; }

    send_ftp_cmd(ctrl_sock, "LIST", resp);
    char* list_data = (char*)malloc(1024 * 1024); int list_len = 0; int n;
    while ((n = recv(data_sock, list_data + list_len, 65536, 0)) > 0) { list_len += n; if (list_len >= 1024 * 1024 - 65536) break; }
    list_data[list_len] = '\0'; close(data_sock); send_ftp_cmd(ctrl_sock, NULL, resp); close(ctrl_sock);

    memset(nomesEsq, 0, sizeof(nomesEsq)); memset(linksAtuaisEsq, 0, sizeof(linksAtuaisEsq)); memset(marcadosEsq, 0, sizeof(marcadosEsq)); totalItensEsq = 0;
    char* line = strtok(list_data, "\r\n");
    while (line && totalItensEsq < 2900) {
        bool isDir = false; char filename[256];
        if (parse_ftp_line(line, filename, &isDir)) {
            if (strcmp(filename, ".") != 0 && strcmp(filename, "..") != 0) {
                if (isDir) { sprintf(nomesEsq[totalItensEsq], "[%s]", filename); sprintf(linksAtuaisEsq[totalItensEsq], "%s%s%s/", currentFtpPathEsq, strcmp(currentFtpPathEsq, "/") == 0 ? "" : "/", filename); }
                else { strcpy(nomesEsq[totalItensEsq], filename); sprintf(linksAtuaisEsq[totalItensEsq], "%s%s%s", currentFtpPathEsq, strcmp(currentFtpPathEsq, "/") == 0 ? "" : "/", filename); }
                totalItensEsq++;
            }
        } line = strtok(NULL, "\r\n");
    } free(list_data);
    if (totalItensEsq == 0) { strcpy(nomesEsq[0], "Pasta Vazia"); totalItensEsq = 1; }
    menuAtualEsq = MENU_BAIXAR_FTP_LISTA; selEsq = 0; offEsq = 0;
}

void acaoL2_FTP() {
    if (menuAtual == MENU_BAIXAR_FTP_LISTA) {
        if (ftpSelecionandoUpload) {
            // UPLOAD: Local -> Local|Local -> FTP|Local -> Local
            if (ftpL2State == 0) {
                ftpL2State = 1; painelDuplo = true; painelAtivo = 0;
                strcpy(pathExplorarEsq, pathExplorarDireita);
                if (strcmp(pathExplorarEsq, "HOME") == 0) {
                    memset(nomesEsq, 0, sizeof(nomesEsq));
                    strcpy(nomesEsq[0], "Hyper Neiva"); strcpy(nomesEsq[1], "Raiz"); strcpy(nomesEsq[2], "USB 0"); strcpy(nomesEsq[3], "USB 1");
                    totalItensEsq = 4; selEsq = 0; offEsq = 0; menuAtualEsq = MENU_EXPLORAR_HOME;
                }
                else {
                    listarDiretorioEsq(pathExplorarEsq);
                }
            }
            else if (ftpL2State == 1) {
                ftpL2State = 2; painelDuplo = true; painelAtivo = 0;
                if (strlen(currentFtpPathEsq) == 0 || strcmp(currentFtpPathEsq, "HOME") == 0) { strcpy(currentFtpPathEsq, "/"); }
                acessarFTPEsq(servidorAtualFTPIndex, currentFtpPathEsq);
            }
            else if (ftpL2State == 2) {
                ftpL2State = 0; painelDuplo = false; painelAtivo = 1;
            }
        }
        else {
            // DOWNLOAD: FTP(Dir) -> L2 -> FTP(Esq)|FTP(Dir) -> L2 -> Local(Esq)|FTP(Dir) -> L2 -> Volta para FTP(Dir)
            if (ftpL2State == 0) {
                ftpL2State = 1; painelDuplo = true; painelAtivo = 0;
                strcpy(currentFtpPathEsq, currentFtpPathDir);
                acessarFTPEsq(servidorAtualFTPIndex, currentFtpPathEsq);
            }
            else if (ftpL2State == 1) {
                ftpL2State = 2; painelDuplo = true; painelAtivo = 0;
                memset(nomesEsq, 0, sizeof(nomesEsq));
                strcpy(nomesEsq[0], "Hyper Neiva"); strcpy(nomesEsq[1], "Raiz"); strcpy(nomesEsq[2], "USB 0"); strcpy(nomesEsq[3], "USB 1");
                totalItensEsq = 4; selEsq = 0; offEsq = 0; menuAtualEsq = MENU_EXPLORAR_HOME; strcpy(pathExplorarEsq, "HOME");
            }
            else if (ftpL2State == 2) {
                ftpL2State = 0; painelDuplo = false; painelAtivo = 1;
            }
        }
    }
}

void preencherOpcoesFTP() {
    bool isEsq = (painelDuplo && painelAtivo == 0);
    bool isLocal = isFtpPanelLocal(isEsq);
    extern int mapOpcoes[150];

    listaOpcoes[0] = isLocal ? "upload para o pc" : "download para o ps4"; mapOpcoes[0] = 500;
    listaOpcoes[1] = "nova pasta"; mapOpcoes[1] = 501;
    listaOpcoes[2] = "renomear"; mapOpcoes[2] = 502;
    listaOpcoes[3] = "deletar"; mapOpcoes[3] = 503;
    listaOpcoes[4] = "copiar"; mapOpcoes[4] = 504;
    listaOpcoes[5] = "recortar"; mapOpcoes[5] = 505;
    listaOpcoes[6] = "colar"; mapOpcoes[6] = 506;
    listaOpcoes[7] = "selecionar"; mapOpcoes[7] = 507;
    listaOpcoes[8] = "selecionar tudo"; mapOpcoes[8] = 508;
    totalOpcoes = 9; showOpcoes = true; selOpcao = 0;
}

void processar_deletar_ftp() {
    bool isEsq = (painelDuplo && painelAtivo == 0);
    bool isLocal = isFtpPanelLocal(isEsq);

    int tItens = isEsq ? totalItensEsq : totalItens;
    bool* mItems = isEsq ? marcadosEsq : marcados;
    char (*nItems)[256] = isEsq ? nomesEsq : nomes;
    char (*lItems)[1024] = isEsq ? linksAtuaisEsq : linksAtuais;
    int sAt = isEsq ? selEsq : sel;

    bool temMarcado = false;
    for (int i = 0; i < tItens; i++) if (mItems[i]) { temMarcado = true; break; }

    if (isLocal) {
        char* checkP = isEsq ? pathExplorarEsq : pathExplorarDireita;
        if (strcmp(checkP, "HOME") == 0) {
            sprintf(msgStatus, "NAO PODE DELETAR NA HOME!"); msgTimer = 180;
            return;
        }
    }

    // Antes a lista não era atualizada (para a tela não piscar) e os itens apagados continuavam
    // aparecendo. Agora cada item é conferido e só os que sumiram de verdade saem da lista, na
    // memória, sem reler a pasta. Pasta do PS4 com arquivos dentro também não apagava (rmdir só
    // apaga pasta vazia).
    extern void deletarPastaRecursivamente(const char* path);
    static bool apagado[3000];
    memset(apagado, 0, sizeof(apagado));
    int apagados = 0, falhas = 0;
    for (int i = 0; i < tItens && i < 3000; i++) {
        if (mItems[i] || (!temMarcado && i == sAt)) {
            char nomeLimpo[256];
            if (nItems[i][0] == '[') { strncpy(nomeLimpo, &nItems[i][1], strlen(nItems[i]) - 2); nomeLimpo[strlen(nItems[i]) - 2] = '\0'; }
            else strcpy(nomeLimpo, nItems[i]);

            if (isLocal) {
                char* pPath = isEsq ? pathExplorarEsq : pathExplorarDireita;
                if (!nomeLimpo[0]) continue;
                char absPath[1024]; snprintf(absPath, sizeof(absPath), "%s%s%s", pPath, strcmp(pPath, "/") == 0 ? "" : "/", nomeLimpo);
                struct stat st;
                if (stat(absPath, &st) == 0) {
                    if (S_ISDIR(st.st_mode)) deletarPastaRecursivamente(absPath); else unlink(absPath);
                }
                apagado[i] = stat(absPath, &st) != 0;
            }
            else {
                if (!lItems[i][0]) continue;   // "Pasta Vazia" não é arquivo
                char cmd[1100]; char urlSel[1024]; strcpy(urlSel, lItems[i]); int tam = strlen(urlSel);
                if (tam > 0 && urlSel[tam - 1] == '/') { urlSel[tam - 1] = '\0'; snprintf(cmd, sizeof(cmd), "RMD %s", urlSel); }
                else { snprintf(cmd, sizeof(cmd), "DELE %s", urlSel); }
                if (ftpEhSftp(servidorAtualFTPIndex)) {
                    bool pasta = tam > 0 && lItems[i][tam - 1] == '/';
                    apagado[i] = sftpOp(servidorAtualFTPIndex, [&](HnSsh* c) { return hnSftpApagar(c, urlSel, pasta, true); });
                }
                else {
                    int codigo = ftp_comando_codigo(servidorAtualFTPIndex, cmd);
                    apagado[i] = codigo >= 200 && codigo < 300;
                }
            }
            if (apagado[i]) apagados++; else falhas++;
        }
    }

    int fica = 0;
    for (int i = 0; i < tItens; i++) {
        if (i < 3000 && apagado[i]) continue;
        if (fica != i) { memcpy(nItems[fica], nItems[i], 256); memcpy(lItems[fica], lItems[i], 1024); }
        mItems[fica] = false;
        fica++;
    }
    for (int i = fica; i < tItens; i++) { nItems[i][0] = '\0'; lItems[i][0] = '\0'; mItems[i] = false; }
    if (fica == 0) { strcpy(nItems[0], "Pasta Vazia"); lItems[0][0] = '\0'; fica = 1; }
    int& totalRef = isEsq ? totalItensEsq : totalItens;
    int& selRef = isEsq ? selEsq : sel;
    int& offRef = isEsq ? offEsq : off;
    totalRef = fica;
    if (selRef >= fica) selRef = fica - 1;
    if (selRef < 0) selRef = 0;
    if (offRef > selRef) offRef = selRef;

    if (falhas) snprintf(msgStatus, sizeof(msgStatus), "APAGADOS: %d. NAO APAGADOS: %d", apagados, falhas);
    else snprintf(msgStatus, sizeof(msgStatus), "APAGADOS: %d", apagados);
    msgTimer = 180;
}

extern void deletarPastaRecursivamente(const char* path);

static void copiarPastaRecursivaFTP(const char* origem, const char* destino) {
    sceKernelMkdir(destino, 0777);
    DIR* d = opendir(origem);
    if (!d) return;
    struct dirent* dir;
    while ((dir = readdir(d)) != NULL) {
        if (strcmp(dir->d_name, ".") == 0 || strcmp(dir->d_name, "..") == 0) continue;
        char src[1024], dst[1024];
        snprintf(src, sizeof(src), "%s/%s", origem, dir->d_name);
        snprintf(dst, sizeof(dst), "%s/%s", destino, dir->d_name);
        struct stat st;
        if (dir->d_type == DT_DIR || (dir->d_type == DT_UNKNOWN && stat(src, &st) == 0 && S_ISDIR(st.st_mode))) copiarPastaRecursivaFTP(src, dst);
        else copiarArquivoReal(src, dst);
    }
    closedir(d);
}

struct FtpCopyJob {
    int count;
    int serverIndex;
    char destFolder[1024];
    char paths[100][1024];
    bool isDir[100];
};

static bool ftp_baixarParaTemporario(int ctrl, const char* remoto, const char* local) {
    char resp[2048];
    int data_sock = ftp_enter_pasv(ctrl);
    if (data_sock < 0) return false;
    char cmd[1024]; snprintf(cmd, sizeof(cmd), "RETR %s", remoto); send_ftp_cmd(ctrl, cmd, resp);
    FILE* f = fopen(local, "wb"); bool ok = false;
    if (f) {
        unsigned char* buf = (unsigned char*)malloc(65536); ok = true;
        if (buf) {
            int n;
            while ((n = recv(data_sock, buf, 65536, 0)) > 0) {
                if (fwrite(buf, 1, n, f) != (size_t)n) { ok = false; break; }
            }
            free(buf);
        }
        else ok = false;
        fclose(f);
    }
    close(data_sock); send_ftp_cmd(ctrl, NULL, resp);
    return ok;
}

static bool ftp_enviarDoTemporario(int ctrl, const char* local, const char* remoto) {
    char resp[2048]; char cmd[1024];
    char parent[1024]; strcpy(parent, remoto);
    char* slash = strrchr(parent, '/');
    char nome[256];
    if (slash) { strncpy(nome, slash + 1, sizeof(nome) - 1); nome[sizeof(nome) - 1] = '\0'; if (slash == parent) parent[1] = '\0'; else *slash = '\0'; }
    else { strncpy(nome, remoto, sizeof(nome) - 1); nome[sizeof(nome) - 1] = '\0'; strcpy(parent, "/"); }
    if (parent[0]) { snprintf(cmd, sizeof(cmd), "CWD %s", parent); send_ftp_cmd(ctrl, cmd, resp); }
    int data_sock = ftp_enter_pasv(ctrl);
    if (data_sock < 0) return false;
    snprintf(cmd, sizeof(cmd), "STOR %s", nome); send_ftp_cmd(ctrl, cmd, resp);
    FILE* f = fopen(local, "rb"); bool ok = false;
    if (f) {
        unsigned char* buf = (unsigned char*)malloc(65536); ok = true;
        if (buf) {
            int n;
            while ((n = fread(buf, 1, 65536, f)) > 0) {
                if (send(data_sock, buf, n, 0) != n) { ok = false; break; }
            }
            free(buf);
        }
        else ok = false;
        fclose(f);
    }
    close(data_sock); send_ftp_cmd(ctrl, NULL, resp);
    return ok;
}

static bool ftp_copiarPastaRemota(int ctrl, const char* origem, const char* destino, const char* tmpRoot, int* seq) {
    char resp[2048]; char cmd[1200];
    snprintf(cmd, sizeof(cmd), "MKD %s", destino); send_ftp_cmd(ctrl, cmd, resp);
    snprintf(cmd, sizeof(cmd), "CWD %s", origem); send_ftp_cmd(ctrl, cmd, resp);

    int data_sock = ftp_enter_pasv(ctrl);
    if (data_sock < 0) return false;
    send_ftp_cmd(ctrl, "LIST", resp);
    char* list_data = (char*)malloc(1024 * 1024);
    if (!list_data) { close(data_sock); send_ftp_cmd(ctrl, NULL, resp); return false; }
    int list_len = 0; int n;
    while ((n = recv(data_sock, list_data + list_len, 65536, 0)) > 0) { list_len += n; if (list_len >= 1024 * 1024 - 65536) break; }
    list_data[list_len] = '\0'; close(data_sock); send_ftp_cmd(ctrl, NULL, resp);

    bool ok = true; char* p = list_data;
    while (*p) {
        char* e = p; while (*e && *e != '\r' && *e != '\n') e++;
        char guarda = *e; *e = '\0';
        if (*p) {
            bool isD = false; char filename[256];
            if (parse_ftp_line(p, filename, &isD) && strcmp(filename, ".") != 0 && strcmp(filename, "..") != 0) {
                char newSrc[1024], newDst[1024];
                snprintf(newSrc, sizeof(newSrc), "%s/%s", origem, filename);
                snprintf(newDst, sizeof(newDst), "%s/%s", destino, filename);
                if (isD) { if (!ftp_copiarPastaRemota(ctrl, newSrc, newDst, tmpRoot, seq)) ok = false; }
                else {
                    char temp[1024]; snprintf(temp, sizeof(temp), "%s/copia_%d.tmp", tmpRoot, (*seq)++);
                    if (ftp_baixarParaTemporario(ctrl, newSrc, temp)) {
                        if (!ftp_enviarDoTemporario(ctrl, temp, newDst)) ok = false;
                        unlink(temp);
                    }
                    else ok = false;
                }
            }
        }
        if (!guarda) break;
        p = e + 1; while (*p == '\r' || *p == '\n') p++;
    }
    free(list_data);
    return ok;
}

static void* threadCopiarRemotoRemoto(void* arg) {
    FtpCopyJob* job = (FtpCopyJob*)arg;
    downloadEmSegundoPlano = true; totalFilaSessao = job->count; baixadosFilaSessao = 0;
    progressoAtualDownload = 0.0f;
    if (ftpEhSftp(job->serverIndex)) {
        char erro[240] = "";
        HnSsh* c = hnSftpAbrir(job->serverIndex, erro, sizeof(erro));
        if (!c) { snprintf(msgStatus, sizeof(msgStatus), "%.120s", erro); msgTimer = 400; downloadEmSegundoPlano = false; free(job); return NULL; }
        char tmpRoot[256] = "/data/HyperNeiva/configuracao/temporario/ftp_copia";
        sceKernelMkdir("/data/HyperNeiva/configuracao", 0777); sceKernelMkdir("/data/HyperNeiva/configuracao/temporario", 0777);
        deletarPastaRecursivamente(tmpRoot); sceKernelMkdir(tmpRoot, 0777);
        int seq = 0, falhas = 0;
        for (int i = 0; i < job->count; i++) {
            baixadosFilaSessao = i; progressoAtualDownload = (float)i / (float)job->count;
            char* base = strrchr(job->paths[i], '/'); if (base) base++; else base = job->paths[i];
            char dest[1024]; snprintf(dest, sizeof(dest), "%s%s%s", job->destFolder, strcmp(job->destFolder, "/") == 0 ? "" : "/", base);
            snprintf(msgDownloadBg, sizeof(msgDownloadBg), "COPIANDO (SFTP): %.80s", base);
            if (!sftpCopiarRemoto(c, job->paths[i], dest, job->isDir[i], tmpRoot, &seq)) falhas++;
        }
        hnSftpFechar(c);
        deletarPastaRecursivamente(tmpRoot);
        baixadosFilaSessao = job->count; downloadEmSegundoPlano = false;
        if (falhas) snprintf(msgStatus, sizeof(msgStatus), "COPIA NO SERVIDOR: %d ITEM(NS) FALHARAM", falhas); else sprintf(msgStatus, "COPIA NO SERVIDOR CONCLUIDA!");
        msgTimer = 240; free(job); return NULL;
    }
    int ctrl = ftp_connect_control(job->serverIndex);
    if (ctrl < 0) {
        sprintf(msgStatus, "PC NAO ENCONTRADO!"); msgTimer = 240;
        downloadEmSegundoPlano = false; free(job); return NULL;
    }
    char resp[2048]; char cmdUser[128], cmdPass[128];
    sprintf(cmdUser, "USER %s", listaServidoresFTP[job->serverIndex].user); send_ftp_cmd(ctrl, cmdUser, resp);
    if (strlen(listaServidoresFTP[job->serverIndex].pass) > 0) sprintf(cmdPass, "PASS %s", listaServidoresFTP[job->serverIndex].pass); else sprintf(cmdPass, "PASS hyperneiva@ps4.com"); send_ftp_cmd(ctrl, cmdPass, resp);
    send_ftp_cmd(ctrl, "TYPE I", resp);

    char tmpRoot[256] = "/data/HyperNeiva/configuracao/temporario/ftp_copia";
    sceKernelMkdir("/data/HyperNeiva/configuracao", 0777); sceKernelMkdir("/data/HyperNeiva/configuracao/temporario", 0777);
    deletarPastaRecursivamente(tmpRoot); sceKernelMkdir(tmpRoot, 0777);

    int seq = 0;
    for (int i = 0; i < job->count; i++) {
        baixadosFilaSessao = i;
        progressoAtualDownload = (float)i / (float)job->count;
        char* base = strrchr(job->paths[i], '/'); if (base) base++; else base = job->paths[i];
        char dest[1024]; snprintf(dest, sizeof(dest), "%s%s%s", job->destFolder, strcmp(job->destFolder, "/") == 0 ? "" : "/", base);
        sprintf(msgDownloadBg, "COPIANDO NO PC: %s", base);
        if (job->isDir[i]) ftp_copiarPastaRemota(ctrl, job->paths[i], dest, tmpRoot, &seq);
        else {
            char temp[1024]; snprintf(temp, sizeof(temp), "%s/copia_%d.tmp", tmpRoot, seq++);
            if (ftp_baixarParaTemporario(ctrl, job->paths[i], temp)) { ftp_enviarDoTemporario(ctrl, temp, dest); unlink(temp); }
        }
    }
    send_ftp_cmd(ctrl, "QUIT", resp); close(ctrl);
    deletarPastaRecursivamente(tmpRoot);

    baixadosFilaSessao = job->count;
    downloadEmSegundoPlano = false;
    sprintf(msgStatus, "COPIA NO PC CONCLUIDA!"); msgTimer = 240;
    free(job);
    return NULL;
}

void acaoOpcaoFTP(int idxOpcao, int32_t uId) {
    extern int mapOpcoes[150];
    int op = mapOpcoes[idxOpcao];

    if (op < 500) {
        extern void acaoArquivo(int idxOpcao);
        acaoArquivo(idxOpcao);
        return;
    }

    bool isEsq = (painelDuplo && painelAtivo == 0);
    bool isLocal = isFtpPanelLocal(isEsq);

    // PROTEÇÃO CONTRA ALTERAÇÕES NA TELA "HOME"
    if (isLocal && op != 500 && op != 507 && op != 508) {
        char* checkP = isEsq ? pathExplorarEsq : pathExplorarDireita;
        if (strcmp(checkP, "HOME") == 0) {
            sprintf(msgStatus, "ACAO NAO PERMITIDA NA TELA HOME"); msgTimer = 180;
            showOpcoes = false;
            return;
        }
    }

    int tItens = isEsq ? totalItensEsq : totalItens;
    bool* mItems = isEsq ? marcadosEsq : marcados;
    char (*nItems)[256] = isEsq ? nomesEsq : nomes;
    char (*lItems)[1024] = isEsq ? linksAtuaisEsq : linksAtuais;
    int sAt = isEsq ? selEsq : sel;

    if (op == 500) {
        bool temMarcado = false; for (int i = 0; i < tItens; i++) if (mItems[i]) { temMarcado = true; break; }
        if (!ftpFilaRodando) { ftpFilaCount = 0; ftpFilaCurrent = 0; }
        for (int i = 0; i < tItens; i++) {
            if (mItems[i] || (!temMarcado && i == sAt)) {
                bool isDir = (nItems[i][0] == '[') ? true : false; char nomeLimpo[256];
                if (isDir) { strncpy(nomeLimpo, &nItems[i][1], strlen(nItems[i]) - 2); nomeLimpo[strlen(nItems[i]) - 2] = '\0'; }
                else strcpy(nomeLimpo, nItems[i]);

                if (isLocal) {
                    char* pPath = isEsq ? pathExplorarEsq : pathExplorarDireita;
                    if (strcmp(pPath, "HOME") == 0) continue; // Ignora se tentar dar upload de drives root

                    char src[1024]; sprintf(src, "%s%s%s", pPath, strcmp(pPath, "/") == 0 ? "" : "/", nomeLimpo);

                    char destFtpPath[1024];
                    if (ftpSelecionandoUpload) {
                        if (ftpL2State == 2) strcpy(destFtpPath, currentFtpPathEsq);
                        else strcpy(destFtpPath, ftpEhSftp(servidorAtualFTPIndex) ? currentFtpPathDir : "/");
                    }
                    else {
                        strcpy(destFtpPath, currentFtpPathDir);
                    }

                    char dst[1024];
                    sprintf(dst, "%s%s%s", destFtpPath, strcmp(destFtpPath, "/") == 0 ? "" : "/", nomeLimpo);
                    adicionarFilaFTP(src, dst, true, isDir);
                }
                else {
                    char src[1024]; strcpy(src, lItems[i]); if (isDir) src[strlen(src) - 1] = '\0';

                    char destLocalPath[1024] = "/data/HyperNeiva/baixado/ftp";
                    sceKernelMkdir("/data/HyperNeiva/baixado", 0777); sceKernelMkdir(destLocalPath, 0777);

                    if (ftpSelecionandoUpload) {
                        if (strcmp(pathExplorarDireita, "HOME") != 0 && strlen(pathExplorarDireita) > 1) strcpy(destLocalPath, pathExplorarDireita);
                    }
                    else {
                        if (painelDuplo && ftpL2State == 2 && strcmp(pathExplorarEsq, "HOME") != 0 && strlen(pathExplorarEsq) > 1) {
                            strcpy(destLocalPath, pathExplorarEsq);
                        }
                    }

                    char dst[1024];
                    sprintf(dst, "%s%s%s", destLocalPath, strcmp(destLocalPath, "/") == 0 ? "" : "/", nomeLimpo);
                    adicionarFilaFTP(src, dst, false, isDir);
                }
            }
        }
        showOpcoes = false; iniciarProcessamentoFilaFTP();
    }
    else if (op == 501) {
        abrirTecladoEdicaoFTP(uId, 10); showOpcoes = false;
    }
    else if (op == 502) {
        bool temMarcado = false; int alvo = sAt; for (int i = 0; i < tItens; i++) if (mItems[i]) { temMarcado = true; alvo = i; break; }
        if (isLocal) {
            char nomeLimpo[256]; if (nItems[alvo][0] == '[') { strncpy(nomeLimpo, &nItems[alvo][1], strlen(nItems[alvo]) - 2); nomeLimpo[strlen(nItems[alvo]) - 2] = '\0'; }
            else strcpy(nomeLimpo, nItems[alvo]);
            char* pPath = isEsq ? pathExplorarEsq : pathExplorarDireita;
            sprintf(pathSendoRenomeado, "%s%s%s", pPath, strcmp(pPath, "/") == 0 ? "" : "/", nomeLimpo);
        }
        else {
            strcpy(pathSendoRenomeado, lItems[alvo]); int tam = strlen(pathSendoRenomeado); if (tam > 0 && pathSendoRenomeado[tam - 1] == '/') pathSendoRenomeado[tam - 1] = '\0';
        }
        abrirTecladoEdicaoFTP(uId, 11); showOpcoes = false;
    }
    else if (op == 503) {
        processar_deletar_ftp(); showOpcoes = false;
    }
    else if (op == 504 || op == 505) {
        ftpClipCount = 0; ftpClipIsCut = (op == 505); ftpClipSource = isLocal ? 2 : 1;
        bool temMarcado = false; for (int i = 0; i < tItens; i++) if (mItems[i]) { temMarcado = true; break; }
        for (int i = 0; i < tItens; i++) {
            if (mItems[i] || (!temMarcado && i == sAt)) {
                if (ftpClipCount >= 100) break;
                bool isDir = (nItems[i][0] == '[') ? true : false; ftpClipIsDir[ftpClipCount] = isDir;
                if (isLocal) {
                    char nomeLimpo[256]; if (isDir) { strncpy(nomeLimpo, &nItems[i][1], strlen(nItems[i]) - 2); nomeLimpo[strlen(nItems[i]) - 2] = '\0'; }
                    else strcpy(nomeLimpo, nItems[i]);
                    char* pPath = isEsq ? pathExplorarEsq : pathExplorarDireita;
                    sprintf(ftpClipPaths[ftpClipCount], "%s%s%s", pPath, strcmp(pPath, "/") == 0 ? "" : "/", nomeLimpo);
                }
                else {
                    strcpy(ftpClipPaths[ftpClipCount], lItems[i]); if (isDir) ftpClipPaths[ftpClipCount][strlen(ftpClipPaths[ftpClipCount]) - 1] = '\0';
                } ftpClipCount++;
            }
        } sprintf(msgStatus, op == 504 ? "COPIADO PRO CLIPBOARD!" : "RECORTADO PRO CLIPBOARD!"); msgTimer = 180; showOpcoes = false;
    }
    else if (op == 506) {
        if (ftpClipCount == 0) { showOpcoes = false; return; }
        char destFolder[1024];
        if (isLocal) strcpy(destFolder, isEsq ? pathExplorarEsq : pathExplorarDireita);
        else strcpy(destFolder, isEsq ? currentFtpPathEsq : currentFtpPathDir);
        if (isLocal && strcmp(destFolder, "HOME") == 0) {
            sprintf(msgStatus, "NAO PODE COLAR NA TELA HOME!"); msgTimer = 180; showOpcoes = false; return;
        }

        if (!isLocal && ftpClipSource == 1 && ftpClipIsCut) {
            for (int i = 0; i < ftpClipCount; i++) {
                char* nomeBase = strrchr(ftpClipPaths[i], '/'); if (nomeBase) nomeBase++; else nomeBase = ftpClipPaths[i];
                char dest[1024]; sprintf(dest, "%s%s%s", destFolder, strcmp(destFolder, "/") == 0 ? "" : "/", nomeBase);
                ftp_renomear(servidorAtualFTPIndex, ftpClipPaths[i], dest);
            } ftpClipCount = 0; ftpClipIsCut = false;

            // ATUALIZAÇÃO REMOVIDA PARA EVITAR REDIRECIONAMENTO E PISCAR DA TELA
            sprintf(msgStatus, "ARQUIVOS MOVIDOS NO PC!"); msgTimer = 180;
        }
        else if (isLocal && ftpClipSource == 2) {
            bool eraCorte = ftpClipIsCut;
            for (int i = 0; i < ftpClipCount; i++) {
                char* nomeBase = strrchr(ftpClipPaths[i], '/'); if (nomeBase) nomeBase++; else nomeBase = ftpClipPaths[i];
                char dest[1024]; sprintf(dest, "%s%s%s", destFolder, strcmp(destFolder, "/") == 0 ? "" : "/", nomeBase);
                if (strcmp(ftpClipPaths[i], dest) == 0) continue;
                bool feito = false;
                if (ftpClipIsCut) feito = (rename(ftpClipPaths[i], dest) == 0);
                if (!feito) {
                    if (ftpClipIsDir[i]) copiarPastaRecursivaFTP(ftpClipPaths[i], dest);
                    else copiarArquivoReal(ftpClipPaths[i], dest);
                    if (ftpClipIsCut) {
                        struct stat st;
                        if (stat(ftpClipPaths[i], &st) == 0 && S_ISDIR(st.st_mode)) deletarPastaRecursivamente(ftpClipPaths[i]);
                        else unlink(ftpClipPaths[i]);
                    }
                }
            }
            if (ftpClipIsCut) { ftpClipCount = 0; ftpClipIsCut = false; }
            if (isEsq) listarDiretorioEsq(pathExplorarEsq); else listarDiretorioDireitaFTP(pathExplorarDireita);
            sprintf(msgStatus, eraCorte ? "ARQUIVOS MOVIDOS NO PS4!" : "ARQUIVOS COPIADOS NO PS4!"); msgTimer = 180;
        }
        else if (!isLocal && ftpClipSource == 1) {
            FtpCopyJob* job = (FtpCopyJob*)malloc(sizeof(FtpCopyJob));
            if (job) {
                job->count = ftpClipCount; job->serverIndex = servidorAtualFTPIndex;
                strcpy(job->destFolder, destFolder);
                for (int i = 0; i < ftpClipCount; i++) { strcpy(job->paths[i], ftpClipPaths[i]); job->isDir[i] = ftpClipIsDir[i]; }
                sprintf(msgStatus, "COPIANDO NO PC..."); msgTimer = 180;
                pthread_t tId; pthread_create(&tId, NULL, threadCopiarRemotoRemoto, job); pthread_detach(tId);
            }
            else { sprintf(msgStatus, "SEM MEMORIA PARA COPIAR!"); msgTimer = 180; }
        }
        else {
            if (ftpFilaRodando) { sprintf(msgStatus, "AGUARDE A TRANSFERENCIA ATUAL!"); msgTimer = 180; showOpcoes = false; return; }
            ftpFilaCount = 0; ftpFilaCurrent = 0;
            for (int i = 0; i < ftpClipCount; i++) {
                char* nomeBase = strrchr(ftpClipPaths[i], '/'); if (nomeBase) nomeBase++; else nomeBase = ftpClipPaths[i];
                char dest[1024]; sprintf(dest, "%s%s%s", destFolder, strcmp(destFolder, "/") == 0 ? "" : "/", nomeBase);
                if (isLocal && ftpClipSource == 1) adicionarFilaFTP(ftpClipPaths[i], dest, false, ftpClipIsDir[i], ftpClipIsCut);
                else if (!isLocal && ftpClipSource == 2) adicionarFilaFTP(ftpClipPaths[i], dest, true, ftpClipIsDir[i], ftpClipIsCut);
            }
            if (ftpClipIsCut) { ftpClipCount = 0; ftpClipIsCut = false; }
            iniciarProcessamentoFilaFTP();
        } showOpcoes = false;
    }
    else if (op == 507) {
        if (sAt >= 0 && sAt < tItens) mItems[sAt] = !mItems[sAt];
        showOpcoes = false;
    }
    else if (op == 508) {
        bool ligar = false; for (int i = 0; i < tItens; i++) if (!mItems[i]) ligar = true; for (int i = 0; i < tItens; i++) mItems[i] = ligar;
        showOpcoes = false;
    }
}

void* threadPreviewFTP(void* arg) {
    char* remotePath = (char*)arg; char nomeArquivo[256];
    char* ref = strrchr(remotePath, '/'); if (ref) strcpy(nomeArquivo, ref + 1); else strcpy(nomeArquivo, remotePath);
    sceKernelMkdir("/data/HyperNeiva/configuracao", 0777); sceKernelMkdir("/data/HyperNeiva/configuracao/temporario", 0777);
    char localPath[512] = "/data/HyperNeiva/configuracao/temporario/preview_ftp.tmp";

    downloadEmSegundoPlano = true;
    totalFilaSessao = 1; baixadosFilaSessao = 0; progressoAtualDownload = 0.0f;
    sprintf(msgDownloadBg, "PREPARANDO VISUALIZACAO...");

    if (ftpEhSftp(servidorAtualFTPIndex)) {
        char erro[240] = ""; HnSsh* c = hnSftpAbrir(servidorAtualFTPIndex, erro, sizeof(erro));
        bool ok = false;
        if (c) { sftpMsg = "ABRINDO"; ok = hnSftpBaixar(c, remotePath, localPath, sftpProgresso); hnSftpFechar(c); }
        downloadEmSegundoPlano = false;
        if (!ok) { snprintf(msgStatus, sizeof(msgStatus), "%.120s", erro[0] ? erro : "NAO CONSEGUI BAIXAR PARA VER"); msgTimer = 300; free(arg); return NULL; }
    }
    else {
    int ctrl_sock = ftp_connect_control(servidorAtualFTPIndex);
    char resp[2048]; char cmdUser[128], cmdPass[128];
    sprintf(cmdUser, "USER %s", listaServidoresFTP[servidorAtualFTPIndex].user); send_ftp_cmd(ctrl_sock, cmdUser, resp);
    if (strlen(listaServidoresFTP[servidorAtualFTPIndex].pass) > 0) sprintf(cmdPass, "PASS %s", listaServidoresFTP[servidorAtualFTPIndex].pass); else sprintf(cmdPass, "PASS hyperneiva@ps4.com"); send_ftp_cmd(ctrl_sock, cmdPass, resp);
    send_ftp_cmd(ctrl_sock, "TYPE I", resp);
    char cmdSize[512]; sprintf(cmdSize, "SIZE %s", remotePath); send_ftp_cmd(ctrl_sock, cmdSize, resp);
    uint64_t totalSize = 0; if (strncmp(resp, "213", 3) == 0) sscanf(resp + 4, "%lu", &totalSize);
    int data_sock = ftp_enter_pasv(ctrl_sock);
    char cmdRetr[512]; sprintf(cmdRetr, "RETR %s", remotePath); send_ftp_cmd(ctrl_sock, cmdRetr, resp);
    FILE* f = fopen(localPath, "wb");
    if (f) {
        unsigned char* buf = (unsigned char*)malloc(65536);
        if (buf) {
            int n; uint64_t baixado = 0; int lastPct = -1;
            while ((n = recv(data_sock, buf, 65536, 0)) > 0) {
                fwrite(buf, 1, n, f); baixado += n;
                if (totalSize > 0) {
                    int pct = (int)(((float)baixado / (float)totalSize) * 100.0f);
                    if (pct != lastPct) { progressoAtualDownload = (float)baixado / (float)totalSize; sprintf(msgDownloadBg, "ABRINDO: %d%%", pct); lastPct = pct; }
                }
            } free(buf);
        } fclose(f);
    } close(data_sock); send_ftp_cmd(ctrl_sock, NULL, resp); close(ctrl_sock);
    downloadEmSegundoPlano = false;
    }

    char* ext = strrchr(nomeArquivo, '.');
    if (ext && (strcasecmp(ext, ".png") == 0 || strcasecmp(ext, ".jpg") == 0 || strcasecmp(ext, ".jpeg") == 0)) {
        if (imgMidia) { stbi_image_free(imgMidia); imgMidia = NULL; } int canais; imgMidia = stbi_load(localPath, &wM, &hM, &canais, 4);
        if (imgMidia) { visualizandoMidiaImagem = true; zoomMidia = 1.0f; fullscreenMidia = true; panMidiaX = 0; panMidiaY = 0; msgTimer = 0; }
        else { sprintf(msgStatus, "ERRO AO ABRIR IMAGEM!"); msgTimer = 120; }
    }
    else if (ext && (strcasecmp(ext, ".txt") == 0 || strcasecmp(ext, ".ini") == 0 || strcasecmp(ext, ".xml") == 0)) {
        FILE* fTxt = fopen(localPath, "rb");
        if (fTxt) { fseek(fTxt, 0, SEEK_END); long sz = ftell(fTxt); fseek(fTxt, 0, SEEK_SET); if (textoMidiaBuffer) free(textoMidiaBuffer); textoMidiaBuffer = (char*)malloc(sz + 1); fread(textoMidiaBuffer, 1, sz, fTxt); textoMidiaBuffer[sz] = '\0'; fclose(fTxt); totalLinhasTexto = 0; char* line = strtok(textoMidiaBuffer, "\n"); while (line && totalLinhasTexto < 5000) { linhasTexto[totalLinhasTexto++] = line; line = strtok(NULL, "\n"); } textoMidiaScroll = 0; visualizandoMidiaTexto = true; msgTimer = 0; }
    } free(arg); return NULL;
}
void prepararPreviewFTP(const char* remotePath) { char* p = strdup(remotePath); pthread_t tId; pthread_create(&tId, NULL, threadPreviewFTP, p); pthread_detach(tId); }

void* threadDownloadFTP(void* arg) {
    char* remotePath = (char*)arg; char nomeArquivo[256];
    char* ref = strrchr(remotePath, '/'); if (ref) strcpy(nomeArquivo, ref + 1); else strcpy(nomeArquivo, remotePath);

    char localPath[512];
    char destFolder[512];

    if (painelDuplo && ftpL2State == 2) {
        strcpy(destFolder, pathExplorarEsq);
        if (strcmp(destFolder, "HOME") == 0 || strlen(destFolder) < 2) {
            strcpy(destFolder, "/data/HyperNeiva/baixado/ftp");
            sceKernelMkdir("/data/HyperNeiva/baixado", 0777); sceKernelMkdir(destFolder, 0777);
        }
    }
    else {
        strcpy(destFolder, "/data/HyperNeiva/baixado/ftp");
        sceKernelMkdir("/data/HyperNeiva/baixado", 0777); sceKernelMkdir(destFolder, 0777);
    }

    sprintf(localPath, "%s/%s", destFolder, nomeArquivo);

    downloadEmSegundoPlano = true; totalFilaSessao = 1; baixadosFilaSessao = 0; progressoAtualDownload = 0.0f;
    sprintf(msgDownloadBg, "INICIANDO DOWNLOAD DO PC...");

    if (ftpEhSftp(servidorAtualFTPIndex)) {
        char erro[240] = ""; HnSsh* c = hnSftpAbrir(servidorAtualFTPIndex, erro, sizeof(erro));
        bool ok = false;
        if (c) { sftpMsg = "BAIXANDO"; ok = hnSftpBaixar(c, remotePath, localPath, sftpProgresso); hnSftpFechar(c); }
        downloadEmSegundoPlano = false;
        if (!ok) { snprintf(msgStatus, sizeof(msgStatus), "%.120s", erro[0] ? erro : "DOWNLOAD SFTP FALHOU"); msgTimer = 300; unlink(localPath); free(arg); return NULL; }
    }
    else {
    int ctrl_sock = ftp_connect_control(servidorAtualFTPIndex);
    char resp[2048]; char cmdUser[128], cmdPass[128];
    sprintf(cmdUser, "USER %s", listaServidoresFTP[servidorAtualFTPIndex].user); send_ftp_cmd(ctrl_sock, cmdUser, resp);
    if (strlen(listaServidoresFTP[servidorAtualFTPIndex].pass) > 0) sprintf(cmdPass, "PASS %s", listaServidoresFTP[servidorAtualFTPIndex].pass); else sprintf(cmdPass, "PASS hyperneiva@ps4.com"); send_ftp_cmd(ctrl_sock, cmdPass, resp);
    send_ftp_cmd(ctrl_sock, "TYPE I", resp);

    char cmdSize[512]; sprintf(cmdSize, "SIZE %s", remotePath); send_ftp_cmd(ctrl_sock, cmdSize, resp);
    uint64_t totalSize = 0; if (strncmp(resp, "213", 3) == 0) sscanf(resp + 4, "%lu", &totalSize);

    int data_sock = ftp_enter_pasv(ctrl_sock);
    char cmdRetr[512]; sprintf(cmdRetr, "RETR %s", remotePath); send_ftp_cmd(ctrl_sock, cmdRetr, resp);

    FILE* f = fopen(localPath, "wb");
    if (f) {
        unsigned char* buf = (unsigned char*)malloc(65536);
        if (buf) {
            int n; uint64_t baixado = 0; int lastPct = -1;
            while ((n = recv(data_sock, buf, 65536, 0)) > 0) {
                fwrite(buf, 1, n, f); baixado += n;
                if (totalSize > 0) {
                    int pct = (int)(((float)baixado / (float)totalSize) * 100.0f);
                    if (pct != lastPct) { progressoAtualDownload = (float)baixado / (float)totalSize; sprintf(msgDownloadBg, "BAIXANDO: %d%%", pct); lastPct = pct; }
                }
            } free(buf);
        } fclose(f);
    } close(data_sock); send_ftp_cmd(ctrl_sock, NULL, resp); close(ctrl_sock);
    downloadEmSegundoPlano = false;
    }

    char* ext = strrchr(nomeArquivo, '.');
    if (ext && (strcasecmp(ext, ".pkg") == 0 || strcasecmp(ext, ".PKG") == 0)) {
        sceKernelMkdir("/data/pkg", 0777); char destino[512]; sprintf(destino, "/data/pkg/%s", nomeArquivo);
        rename(localPath, destino); sprintf(msgStatus, "INSTALANDO NO PS4..."); msgTimer = 300;
        instalarPkgLocal(destino);
    }
    else {
        sprintf(msgStatus, "ARQUIVO BAIXADO COM SUCESSO!"); msgTimer = 240;
        // ATUALIZAÇÃO REMOVIDA PARA EVITAR REDIRECIONAMENTO E PISCAR DA TELA
    }
    free(arg); return NULL;
}

void iniciarDownloadFTP(const char* remotePath) { char* p = strdup(remotePath); pthread_t tId; pthread_create(&tId, NULL, threadDownloadFTP, p); pthread_detach(tId); }

void* threadUploadFTP(void* arg) {
    char* localPath = (char*)arg; char nomeArquivo[256];
    char* ref = strrchr(localPath, '/'); if (ref) strcpy(nomeArquivo, ref + 1); else strcpy(nomeArquivo, localPath);

    downloadEmSegundoPlano = true; totalFilaSessao = 1; baixadosFilaSessao = 0; progressoAtualDownload = 0.0f;
    sprintf(msgDownloadBg, "INICIANDO UPLOAD PARA O PC...");
    if (ftpEhSftp(servidorAtualFTPIndex)) {
        char destFolder[1024];
        if (ftpSelecionandoUpload) strcpy(destFolder, ftpL2State == 2 ? currentFtpPathEsq : currentFtpPathDir);
        else strcpy(destFolder, currentFtpPathDir);
        char remoto[1300]; snprintf(remoto, sizeof(remoto), "%s%s%s", destFolder, strcmp(destFolder, "/") == 0 ? "" : "/", nomeArquivo);
        char erro[240] = ""; HnSsh* c = hnSftpAbrir(servidorAtualFTPIndex, erro, sizeof(erro));
        bool ok = false;
        if (c) { sftpMsg = "ENVIANDO"; ok = hnSftpEnviar(c, localPath, remoto, sftpProgresso); hnSftpFechar(c); }
        downloadEmSegundoPlano = false;
        if (ok) sprintf(msgStatus, "ENVIO PARA O SERVIDOR CONCLUIDO!");
        else snprintf(msgStatus, sizeof(msgStatus), "%.120s", erro[0] ? erro : "ENVIO SFTP FALHOU");
        msgTimer = 240; free(arg); return NULL;
    }

    int ctrl_sock = ftp_connect_control(servidorAtualFTPIndex);
    if (ctrl_sock < 0) { sprintf(msgStatus, "PC NAO ENCONTRADO PARA UPLOAD!"); msgTimer = 240; downloadEmSegundoPlano = false; free(arg); return NULL; }
    char resp[2048]; char cmdUser[128], cmdPass[128];
    sprintf(cmdUser, "USER %s", listaServidoresFTP[servidorAtualFTPIndex].user); send_ftp_cmd(ctrl_sock, cmdUser, resp);
    if (strlen(listaServidoresFTP[servidorAtualFTPIndex].pass) > 0) sprintf(cmdPass, "PASS %s", listaServidoresFTP[servidorAtualFTPIndex].pass); else sprintf(cmdPass, "PASS hyperneiva@ps4.com"); send_ftp_cmd(ctrl_sock, cmdPass, resp);
    send_ftp_cmd(ctrl_sock, "TYPE I", resp);

    char destFolder[1024];
    if (ftpSelecionandoUpload) {
        if (ftpL2State == 2) strcpy(destFolder, currentFtpPathEsq);
        else strcpy(destFolder, "/");
    }
    else {
        strcpy(destFolder, currentFtpPathDir);
    }

    char cmdCwd[1024]; sprintf(cmdCwd, "CWD %s", destFolder); send_ftp_cmd(ctrl_sock, cmdCwd, resp);

    int data_sock = ftp_enter_pasv(ctrl_sock);
    char cmdStor[512]; sprintf(cmdStor, "STOR %s", nomeArquivo); send_ftp_cmd(ctrl_sock, cmdStor, resp);
    FILE* f = fopen(localPath, "rb");
    if (f) {
        fseek(f, 0, SEEK_END); uint64_t totalSize = ftell(f); fseek(f, 0, SEEK_SET);
        unsigned char* buf = (unsigned char*)malloc(65536);
        if (buf) {
            int n; uint64_t enviado = 0; int lastPct = -1;
            while ((n = fread(buf, 1, 65536, f)) > 0) {
                send(data_sock, buf, n, 0); enviado += n;
                if (totalSize > 0) {
                    int pct = (int)(((float)enviado / (float)totalSize) * 100.0f);
                    if (pct != lastPct) { progressoAtualDownload = (float)enviado / (float)totalSize; sprintf(msgDownloadBg, "ENVIANDO: %d%%", pct); lastPct = pct; }
                }
            } free(buf);
        } fclose(f);
    } close(data_sock); send_ftp_cmd(ctrl_sock, NULL, resp); close(ctrl_sock);
    downloadEmSegundoPlano = false;

    sprintf(msgStatus, "ENVIO PARA O COMPUTADOR CONCLUIDO!"); msgTimer = 240;

    // ATUALIZAÇÃO REMOVIDA PARA EVITAR REDIRECIONAMENTO E PISCAR DA TELA

    free(arg); return NULL;
}

void fazerUploadFTP(const char* localPath) { char* p = strdup(localPath); pthread_t tId; pthread_create(&tId, NULL, threadUploadFTP, p); pthread_detach(tId); }