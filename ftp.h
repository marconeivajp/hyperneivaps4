#pragma once
#include <stdint.h>
#include <stdbool.h>

struct FtpServer {
    char name[64];
    char ip[64];
    int port;
    char user[64];
    char pass[64];
    int tipo;          // 0 FTP, 1 SFTP, 2 SSH (terminal + arquivos por SFTP), como no Hyper Neiva de PC
    char chave[256];   // chave privada SSH no PS4 (opcional; a senha vira a frase da chave)
};
#define FTP_TIPO_FTP 0
#define FTP_TIPO_SFTP 1
#define FTP_TIPO_SSH 2

extern FtpServer listaServidoresFTP[100];
extern int totalServidoresFTP;
extern int servidorAtualFTPIndex;
extern bool ftpSelecionandoUpload;

extern int ftpL2State;
extern char currentFtpPathEsq[1024];
extern char linksAtuaisEsq[3000][1024];

extern char currentFtpPathDir[1024]; // Caminho do PC no painel direito

extern char ftpClipPaths[100][1024];
extern bool ftpClipIsDir[100];
extern int ftpClipCount;
extern bool ftpClipIsCut;
extern int ftpClipSource;

extern char pathExplorarDireita[512];
extern bool homeDireitaFTP;

// DECLARAÇÕES GLOBAIS BLINDADAS
void listarDiretorioDireitaFTP(const char* dirPath);
void carregarServidoresFTP();
void salvarServidoresFTP();
void preencherMenuFTPServidores(bool isUpload);
void preencherMenuEditarServidor(int index);
void abrirTecladoEdicaoFTP(int32_t uId, int campo);

void acessarFTP(int index, const char* path);
void acessarFTPEsq(int index, const char* path);
void acessarFTPDir(int index, const char* path);

void adicionarFilaFTP(const char* sourcePath, const char* destPath, bool isUpload, bool isDir, bool mover = false);
void iniciarProcessamentoFilaFTP();

void iniciarDownloadFTP(const char* remotePath);
void fazerUploadFTP(const char* localPath);

void acaoL2_FTP();
void preencherOpcoesFTP();
void acaoOpcaoFTP(int idxOpcao, int32_t uId);
void prepararPreviewFTP(const char* remotePath);

bool isFtpPanelLocal(bool isEsq);