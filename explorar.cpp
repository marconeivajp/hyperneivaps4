#ifdef __INTELLISENSE__
#ifndef __builtin_va_list
#define __builtin_va_list void*
#endif
#endif

#include "explorar.h"
#include "explorar_conversor.h"
#include "explorar_utilitarios.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <ctype.h> 
#include <orbis/libkernel.h>
#include <orbis/ImeDialog.h>
#include <orbis/CommonDialog.h>
#include "bloco_de_notas.h" 
#include <errno.h> 
#include "miniz.h" 
#include "stb_image.h" 
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#include "remoto_ime.h"   // teclado do PS4 recebe texto do celular

#ifndef IME_STATUS_RUNNING
#define IME_STATUS_RUNNING 1
#endif

extern void atualizarBarra(float progresso);
extern bool visualizandoMidiaImagem;
char caminhoImagemAberta[512] = "";
extern unsigned char* imgMidia;
extern int wM, hM;
extern float zoomMidia;
extern bool fullscreenMidia;
extern int panMidiaX, panMidiaY;

char pathExplorar[256] = "";
char baseRaiz[256] = "";
bool marcados[3000];

bool painelDuplo = false;
int painelAtivo = 1;
char pathExplorarEsq[256] = "";
char nomesEsq[3000][256];
bool marcadosEsq[3000];
int totalItensEsq = 0;
int selEsq = 0;
MenuLevel menuAtualEsq = MENU_EXPLORAR_HOME;

char clipboardPaths[100][256];
int clipboardCount = 0;
bool clipboardIsCut = false;
bool showOpcoes = false;
int selOpcao = 0;

const char* listaOpcoes[150] = { "" };
int mapOpcoes[150] = { -1 };
int totalOpcoes = 0;

char caminhoPerfilAlvo[150][256];
char menuStrDinamico[150][128];
int acaoJogoEscolhida = 0;

bool esperandoNomePasta = false;
bool esperandoRenomear = false;
wchar_t textoTeclado[256] = L"";
char oldPathParaRenomear[512] = "";
char oldExtParaRenomear[64] = "";
bool ehPastaParaRenomear = false;

// [SISTEMA DE VÍDEO EXTERN]
extern int comando_trocar_video;
extern void iniciarVideoMP4(const char* caminho);

void preencherOpcoesContexto(const char* nomeArquivo) {
    for (int i = 0; i < 150; i++) { listaOpcoes[i] = ""; mapOpcoes[i] = -1; }
    totalOpcoes = 0;

    if (visualizandoMidiaImagem) {
        listaOpcoes[0] = "personalizar jogos"; mapOpcoes[0] = 30;
        listaOpcoes[1] = "usar no perfil ps4"; mapOpcoes[1] = 12;
        listaOpcoes[2] = "plano de fundo do ps4"; mapOpcoes[2] = 11;
        listaOpcoes[3] = "plano de fundo hyper neiva"; mapOpcoes[3] = 10;
        totalOpcoes = 4; return;
    }

    listaOpcoes[0] = "nova pasta"; mapOpcoes[0] = 0; listaOpcoes[1] = "novo arquivo"; mapOpcoes[1] = 1;
    listaOpcoes[2] = "copiar"; mapOpcoes[2] = 2; listaOpcoes[3] = "recortar"; mapOpcoes[3] = 3;
    listaOpcoes[4] = "colar"; mapOpcoes[4] = 4; listaOpcoes[5] = "renomear"; mapOpcoes[5] = 5;
    listaOpcoes[6] = "deletar"; mapOpcoes[6] = 6; listaOpcoes[7] = "selecionar"; mapOpcoes[7] = 8;
    listaOpcoes[8] = "selecionar tudo"; mapOpcoes[8] = 9;

    bool isZip = false;
    bool isPdfOuManga = false;

    if (nomeArquivo) {
        char temp[256]; strcpy(temp, nomeArquivo);
        for (int i = 0; temp[i]; i++) temp[i] = tolower(temp[i]);
        if (strstr(temp, ".zip") != NULL || strstr(temp, ".xavatar") != NULL || strstr(temp, ".7z") != NULL || strstr(temp, ".rar") != NULL || hnEhParteCompactada(temp)) isZip = true;
        if (strstr(temp, ".pdf") != NULL || strstr(temp, ".cbz") != NULL) isPdfOuManga = true;
    }

    if (isZip) { listaOpcoes[9] = "extrair zip / 7z / rar / avatar"; mapOpcoes[9] = 7; totalOpcoes = 10; }
    else { totalOpcoes = 9; }

    if (isPdfOuManga) {
        listaOpcoes[totalOpcoes] = "ler documento";
        mapOpcoes[totalOpcoes] = 40;
        totalOpcoes++;
    }
}

// Nome que a pasta ainda lista mas cujo arquivo não existe (stat dá ENOENT): ficava na tela
// depois de apagado (baixado/telegram com PKGs já removidos) e "apagar" de novo não mudava nada.
#ifdef HN_ANDROID
#define HN_MSG_SEM_ACESSO "SEM PERMISSAO: Explorar > Liberar acesso a todos os arquivos"
#else
#define HN_MSG_SEM_ACESSO "ERRO 13: SEM PERMISSAO DE ROOT"
#endif
static bool nomeSemArquivo(const char* caminho) {
    struct stat st;
    if (stat(caminho, &st) == 0 || errno != ENOENT) return false;
    FILE* f = fopen("/data/HyperNeiva/zip_debug_log.txt", "a");
    if (f) { fprintf(f, "LISTAR: nome sem arquivo, escondido: %s\n", caminho); fclose(f); }
    return true;
}
void listarDiretorio(const char* path) {
    DIR* d = opendir(path);
    if (!d) {
        if (errno == EACCES) sprintf(msgStatus, HN_MSG_SEM_ACESSO);
        else if (errno == ENOENT) sprintf(msgStatus, "ERRO 2: INVISIVEL (SANDBOX) - %s", path);
        else sprintf(msgStatus, "ERRO %d AO ABRIR USB", errno); msgTimer = 240; return;
    }
    memset(marcados, 0, sizeof(marcados)); memset(nomes, 0, sizeof(nomes));
    ItemLista temp[3000]; int count = 0; struct dirent* dir;

    while ((dir = readdir(d)) != NULL && count < 3000) {
        if (strcmp(dir->d_name, ".") == 0 || strcmp(dir->d_name, "..") == 0) continue;
        char cleanName[256]; strcpy(cleanName, dir->d_name); int len = strlen(cleanName);
        strncpy(temp[count].nome, cleanName, 255); char fullPath[1024]; snprintf(fullPath, sizeof(fullPath), "%s/%s", path, cleanName); struct stat st;
        if (nomeSemArquivo(fullPath)) continue;
        if (dir->d_type == DT_DIR || (dir->d_type == DT_UNKNOWN && stat(fullPath, &st) == 0 && S_ISDIR(st.st_mode))) temp[count].ehPasta = true;
        else temp[count].ehPasta = false; count++;
    } closedir(d);

    for (int i = 0; i < count - 1; i++) for (int j = 0; j < count - i - 1; j++) {
        bool trocar = false;
        if (!temp[j].ehPasta && temp[j + 1].ehPasta) trocar = true;
        else if (temp[j].ehPasta == temp[j + 1].ehPasta && strcasecmp(temp[j].nome, temp[j + 1].nome) > 0) trocar = true;
        if (trocar) { ItemLista aux = temp[j]; temp[j] = temp[j + 1]; temp[j + 1] = aux; }
    }
    for (int i = 0; i < count; i++) {
        if (temp[i].ehPasta) sprintf(nomes[i], "[%s]", temp[i].nome);
        else strcpy(nomes[i], temp[i].nome);
    }
    totalItens = count; strcpy(pathExplorar, path); menuAtual = MENU_EXPLORAR; sel = 0;
}

void listarDiretorioEsq(const char* path) {
    DIR* d = opendir(path);
    if (!d) {
        if (errno == EACCES) sprintf(msgStatus, HN_MSG_SEM_ACESSO);
        else if (errno == ENOENT) sprintf(msgStatus, "ERRO 2: INVISIVEL (SANDBOX) - %s", path);
        else sprintf(msgStatus, "ERRO %d AO ABRIR USB", errno); msgTimer = 240; return;
    }
    memset(marcadosEsq, 0, sizeof(marcadosEsq)); memset(nomesEsq, 0, sizeof(nomesEsq));
    ItemLista temp[3000]; int count = 0; struct dirent* dir;

    while ((dir = readdir(d)) != NULL && count < 3000) {
        if (strcmp(dir->d_name, ".") == 0 || strcmp(dir->d_name, "..") == 0) continue;
        char cleanName[256]; strcpy(cleanName, dir->d_name); int len = strlen(cleanName);
        strncpy(temp[count].nome, cleanName, 255); char fullPath[1024]; snprintf(fullPath, sizeof(fullPath), "%s/%s", path, cleanName); struct stat st;
        if (nomeSemArquivo(fullPath)) continue;
        if (dir->d_type == DT_DIR || (dir->d_type == DT_UNKNOWN && stat(fullPath, &st) == 0 && S_ISDIR(st.st_mode))) temp[count].ehPasta = true;
        else temp[count].ehPasta = false; count++;
    } closedir(d);

    for (int i = 0; i < count - 1; i++) for (int j = 0; j < count - i - 1; j++) {
        bool trocar = false;
        if (!temp[j].ehPasta && temp[j + 1].ehPasta) trocar = true;
        else if (temp[j].ehPasta == temp[j + 1].ehPasta && strcasecmp(temp[j].nome, temp[j + 1].nome) > 0) trocar = true;
        if (trocar) { ItemLista aux = temp[j]; temp[j] = temp[j + 1]; temp[j + 1] = aux; }
    }
    for (int i = 0; i < count; i++) { if (temp[i].ehPasta) sprintf(nomesEsq[i], "[%s]", temp[i].nome); else strcpy(nomesEsq[i], temp[i].nome); }
    totalItensEsq = count; strcpy(pathExplorarEsq, path); menuAtualEsq = MENU_EXPLORAR; selEsq = 0;
}

// Menu do X em imagem e avatar. O .xavatar é um pacote pronto de perfil, então não vira fundo.
static char capaAlvoVideo[512] = "";   // vídeo que espera a imagem da capa (Triângulo > trocar a capa)
void abrirOpcoesImagem(const char* caminho, bool permitirExtrair) {
    char minusculo[512]; snprintf(minusculo, sizeof(minusculo), "%s", caminho);
    for (int i = 0; minusculo[i]; i++) minusculo[i] = tolower(minusculo[i]);
    bool avatar = strstr(minusculo, ".xavatar") != NULL;

    snprintf(caminhoImagemAberta, sizeof(caminhoImagemAberta), "%s", caminho);
    for (int k = 0; k < 150; k++) { listaOpcoes[k] = ""; mapOpcoes[k] = -1; }
    totalOpcoes = 0;
    if (capaAlvoVideo[0] && !avatar) { listaOpcoes[totalOpcoes] = "usar como capa do video"; mapOpcoes[totalOpcoes++] = 195; }
    listaOpcoes[totalOpcoes] = "visualizar"; mapOpcoes[totalOpcoes++] = avatar ? 13 : 14;
    if (!avatar) { listaOpcoes[totalOpcoes] = "editar imagem"; mapOpcoes[totalOpcoes++] = 196; }
    listaOpcoes[totalOpcoes] = "definir imagem de perfil"; mapOpcoes[totalOpcoes++] = 12;
    if (avatar) {
        if (permitirExtrair) { listaOpcoes[totalOpcoes] = "extrair zip / avatar"; mapOpcoes[totalOpcoes++] = 7; }
    }
    else {
        listaOpcoes[totalOpcoes] = "plano de fundo do ps4"; mapOpcoes[totalOpcoes++] = 11;
        listaOpcoes[totalOpcoes] = "plano de fundo hyper neiva"; mapOpcoes[totalOpcoes++] = 10;
        listaOpcoes[totalOpcoes] = "personalizar jogo (appmeta)"; mapOpcoes[totalOpcoes++] = 30;
    }
    showOpcoes = true; selOpcao = 0;
}

// Triângulo em Mídia > videos: tema da lista e capas. "Trocar capa" abre o Explorar nas imagens;
// lá o X numa imagem oferece "usar como capa".
void abrirOpcoesVideos() {
    extern int temaMidiaTema(int midia);
    extern const char* bibliotecaNomeTema(int tema);
    extern bool videoCapaAuto(), videoCapaSalvas();
    static char rotTema[96], rotCapa[200], rotAuto[80], rotSalvas[80];
    for (int k = 0; k < 150; k++) { listaOpcoes[k] = ""; mapOpcoes[k] = -1; }
    totalOpcoes = 0;
    snprintf(rotTema, sizeof(rotTema), "tema da lista: %s", bibliotecaNomeTema(temaMidiaTema(4)));
    listaOpcoes[totalOpcoes] = rotTema; mapOpcoes[totalOpcoes++] = 190;
    if (sel >= 0 && sel < totalItens && strcmp(nomes[sel], "Pasta vazia") != 0) {
        snprintf(rotCapa, sizeof(rotCapa), "trocar a capa de %.150s", nomes[sel]);
        listaOpcoes[totalOpcoes] = rotCapa; mapOpcoes[totalOpcoes++] = 191;
    }
    snprintf(rotAuto, sizeof(rotAuto), "baixar capas da internet: %s", videoCapaAuto() ? "sim" : "nao");
    listaOpcoes[totalOpcoes] = rotAuto; mapOpcoes[totalOpcoes++] = 192;
    snprintf(rotSalvas, sizeof(rotSalvas), "capas baixadas: %s", videoCapaSalvas() ? "ficam salvas" : "temporarias");
    listaOpcoes[totalOpcoes] = rotSalvas; mapOpcoes[totalOpcoes++] = 193;
    showOpcoes = true; selOpcao = 0;
}

// Menu do X em áudio: tocar/parar e transcrever com a IA (network.cpp grava o .txt ao lado).
static char caminhoAudioAberto[512] = "";
void abrirOpcoesAudio(const char* caminho, bool tocavel, bool tocando) {
    snprintf(caminhoAudioAberto, sizeof(caminhoAudioAberto), "%s", caminho);
    for (int k = 0; k < 150; k++) { listaOpcoes[k] = ""; mapOpcoes[k] = -1; }
    totalOpcoes = 0;
    if (tocavel) { listaOpcoes[totalOpcoes] = tocando ? "parar" : "tocar"; mapOpcoes[totalOpcoes++] = 180; }
    listaOpcoes[totalOpcoes] = "transcrever com IA (gera .txt)"; mapOpcoes[totalOpcoes++] = 181;
    showOpcoes = true; selOpcao = 0;
}

void acaoArquivo(int idxOpcao) {
    if (idxOpcao < 0 || idxOpcao >= 150) return;
    int op = mapOpcoes[idxOpcao]; if (op == -1) return;
    extern void conquistaGanhar(const char* chave);
    if (op == 10) conquistaGanhar("fundo_hn");
    else if (op == 11) conquistaGanhar("fundo_ps4");
    else if (op == 12) conquistaGanhar(strstr(caminhoImagemAberta, ".xavatar") || strstr(caminhoImagemAberta, ".XAVATAR") ? "xavatar" : "avatar");

    bool ehEsq = (painelDuplo && painelAtivo == 0);
    int tItens = ehEsq ? totalItensEsq : totalItens; bool* mItems = ehEsq ? marcadosEsq : marcados;
    char (*nItems)[256] = ehEsq ? nomesEsq : nomes; char* pExplorar = ehEsq ? pathExplorarEsq : pathExplorar;
    int sAtual = ehEsq ? selEsq : sel;

    bool temMarcado = false;
    for (int i = 0; i < tItens; i++) if (mItems[i]) { temMarcado = true; break; }

    switch (op) {
    case 0: {
        OrbisImeDialogSetting param; memset(&param, 0, sizeof(param)); memset(textoTeclado, 0, sizeof(textoTeclado));
        param.maxTextLength = 255; param.inputTextBuffer = textoTeclado; param.title = L"Nome da Nova Pasta"; param.type = (OrbisImeType)0;
        if (sceImeDialogInit(&param, NULL) >= 0) { esperandoNomePasta = true; showOpcoes = false; } break;
    }
    case 1: {
        inicializarNotepad(); strcpy(pastaDestinoFinal, pExplorar);
        if (ehEsq) menuAtualEsq = MENU_NOTEPAD; else menuAtual = MENU_NOTEPAD; showOpcoes = false; break;
    }
    case 2: case 3: {
        clipboardCount = 0; clipboardIsCut = (op == 3);
        for (int i = 0; i < tItens; i++) {
            if (temMarcado ? mItems[i] : (i == sAtual)) {
                char* l = (nItems[i][0] == '[') ? &nItems[i][1] : nItems[i];
                sprintf(clipboardPaths[clipboardCount], "%s/%s", pExplorar, l);
                if (nItems[i][0] == '[') clipboardPaths[clipboardCount][strlen(clipboardPaths[clipboardCount]) - 1] = '\0';
                clipboardCount++;
            }
        } sprintf(msgStatus, op == 2 ? "ARQUIVO(S) COPIADO(S)" : "ARQUIVO(S) RECORTADO(S)"); msgTimer = 90; break;
    }
    case 4: {
        for (int i = 0; i < clipboardCount; i++) {
            char* baseName = strrchr(clipboardPaths[i], '/'); if (baseName) baseName++; else baseName = clipboardPaths[i];
            char dest[512]; snprintf(dest, sizeof(dest), "%s/%s", pExplorar, baseName);
            hnEnfileirarColar(clipboardPaths[i], dest, clipboardIsCut);
        }
        if (clipboardIsCut) { clipboardCount = 0; clipboardIsCut = false; }
        break;
    }
    case 5: {
        int alvo = sAtual; for (int i = 0; i < tItens; i++) if (mItems[i]) { alvo = i; break; }
        char* nomeReal = nItems[alvo]; ehPastaParaRenomear = (nomeReal[0] == '[') ? true : false;
        char nomeLimpo[256];
        if (ehPastaParaRenomear) { strncpy(nomeLimpo, &nomeReal[1], strlen(nomeReal) - 2); nomeLimpo[strlen(nomeReal) - 2] = '\0'; }
        else { strcpy(nomeLimpo, nomeReal); }
        sprintf(oldPathParaRenomear, "%s/%s", pExplorar, nomeLimpo); memset(oldExtParaRenomear, 0, sizeof(oldExtParaRenomear));
        if (!ehPastaParaRenomear) { char* dot = strrchr(nomeLimpo, '.'); if (dot) strcpy(oldExtParaRenomear, dot); }

        OrbisImeDialogSetting param; memset(&param, 0, sizeof(param)); memset(textoTeclado, 0, sizeof(textoTeclado));
        uint16_t* bufWrite = (uint16_t*)textoTeclado;
        for (int i = 0; nomeLimpo[i] != '\0' && i < 255; i++) bufWrite[i] = (uint16_t)nomeLimpo[i];
        param.maxTextLength = 255; param.inputTextBuffer = textoTeclado; param.title = L"Renomear Arquivo/Pasta"; param.type = (OrbisImeType)0;
        if (sceImeDialogInit(&param, NULL) >= 0) { esperandoRenomear = true; showOpcoes = false; } break;
    }
    case 6: {
        for (int i = 0; i < tItens; i++) {
            if (temMarcado ? mItems[i] : (i == sAtual)) {
                char f[1024]; char* l = (nItems[i][0] == '[') ? &nItems[i][1] : nItems[i];
                snprintf(f, sizeof(f), "%s/%s", pExplorar, l);
                if (nItems[i][0] == '[') f[strlen(f) - 1] = '\0';
                hnEnfileirarApagar(f);
            }
        } break;
    }
    case 7: {
        int alvo = sAtual;
        if (alvo < 0 || alvo >= tItens) { sprintf(msgStatus, "SELECIONE UM ARQUIVO .ZIP, .7Z OU .RAR"); msgTimer = 120; break; }
        char* nomeReal = nItems[alvo]; if (nomeReal[0] == '[') { sprintf(msgStatus, "SELECIONE UM ARQUIVO .ZIP, .7Z OU .RAR"); msgTimer = 120; break; }
        char pathFinal[1024]; snprintf(pathFinal, sizeof(pathFinal), "%s/%s", pExplorar, nomeReal);
        char temp[512]; strcpy(temp, pathFinal); for (int i = 0; temp[i]; i++) temp[i] = tolower(temp[i]);

        // extrairZip olha o começo do arquivo e passa 7z e rar adiante, mesmo com a extensão trocada.
        if (strstr(temp, ".zip") != NULL || strstr(temp, ".xavatar") != NULL || strstr(temp, ".7z") != NULL || strstr(temp, ".rar") != NULL || hnEhParteCompactada(temp)) hnEnfileirarExtracao(pathFinal, pExplorar);
        else { sprintf(msgStatus, "SOMENTE ARQUIVOS .ZIP, .7Z, .RAR OU .XAVATAR SAO SUPORTADOS"); msgTimer = 120; }
        if (ehEsq) listarDiretorioEsq(pExplorar); else listarDiretorio(pExplorar); break;
    }
    case 8: { mItems[sAtual] = !mItems[sAtual]; break; }
    case 9: { bool ligar = false; for (int i = 0; i < tItens; i++) if (!mItems[i]) ligar = true; for (int i = 0; i < tItens; i++) mItems[i] = ligar; break; }

    case 10: {
        remove("/data/HyperNeiva/configuracao/imagens/0_Defalt_Background.png"); remove("/data/HyperNeiva/configuracao/imagens/0_Defalt_Background.jpg");
        char caminhoCopia[512]; char* extCheck = strrchr(caminhoImagemAberta, '.');
        if (extCheck && strcasecmp(extCheck, ".xavatar") == 0) strcpy(caminhoCopia, "/data/HyperNeiva/configuracao/temporario/temp_avatar.png");
        else strcpy(caminhoCopia, caminhoImagemAberta);

        FILE* src = fopen(caminhoCopia, "rb");
        if (src) {
            char dest[512];
            if (extCheck && (strcasecmp(extCheck, ".jpg") == 0 || strcasecmp(extCheck, ".jpeg") == 0)) strcpy(dest, "/data/HyperNeiva/configuracao/imagens/0_Defalt_Background.jpg");
            else strcpy(dest, "/data/HyperNeiva/configuracao/imagens/0_Defalt_Background.png");
            FILE* dst = fopen(dest, "wb");
            if (dst) {
                char buf[8192]; size_t bytes;
                while ((bytes = fread(buf, 1, sizeof(buf), src)) > 0) fwrite(buf, 1, bytes, dst);
                fclose(dst); sprintf(msgStatus, "PLANO DE FUNDO APLICADO COM SUCESSO!");
            }
            else { sprintf(msgStatus, "ERRO AO SALVAR PLANO DE FUNDO"); }
            fclose(src); msgTimer = 180;
        } visualizandoMidiaImagem = false; if (imgMidia) { stbi_image_free(imgMidia); imgMidia = NULL; } break;
    }
    case 11: {
        DIR* d = opendir("/system_data/priv/home");
        if (d) {
            int pCount = 0; struct dirent* dir;
            while ((dir = readdir(d)) != NULL && pCount < 150) {
                if (dir->d_name[0] == '1' || dir->d_name[0] == '0') {
                    sprintf(menuStrDinamico[pCount], "Aplicar a: Conta ID %s", dir->d_name);
                    strcpy(caminhoPerfilAlvo[pCount], dir->d_name);
                    listaOpcoes[pCount] = menuStrDinamico[pCount];
                    mapOpcoes[pCount] = 200 + pCount;
                    pCount++;
                }
            } closedir(d);

            if (pCount > 0) {
                for (int k = pCount; k < 150; k++) { listaOpcoes[k] = ""; mapOpcoes[k] = -1; }
                totalOpcoes = pCount; showOpcoes = true; selOpcao = 0; return;
            }
            else { sprintf(msgStatus, "NENHUMA CONTA ENCONTRADA!"); msgTimer = 180; }
        }
        else { sprintf(msgStatus, "ERRO AO LER PASTAS DAS CONTAS!"); msgTimer = 180; }

        visualizandoMidiaImagem = false; if (imgMidia) { stbi_image_free(imgMidia); imgMidia = NULL; }
        break;
    }

    case 30: {
        listaOpcoes[0] = "icone do jogo (icon0)"; mapOpcoes[0] = 31;
        listaOpcoes[1] = "fundo do jogo (pic1)"; mapOpcoes[1] = 32;
        listaOpcoes[2] = "logo do jogo (pic0)"; mapOpcoes[2] = 33;
        listaOpcoes[3] = "tela loading (splash)"; mapOpcoes[3] = 34;
        listaOpcoes[4] = "icone do save (icon0)"; mapOpcoes[4] = 35;
        for (int i = 5; i < 150; i++) { listaOpcoes[i] = ""; mapOpcoes[i] = -1; }
        totalOpcoes = 5; showOpcoes = true; selOpcao = 0; return;
    }

    case 31: case 32: case 33: case 34: case 35: {
        acaoJogoEscolhida = op;
        int pCount = 0;
        DIR* d = opendir("/user/appmeta");
        if (d) {
            struct dirent* dir;
            while ((dir = readdir(d)) != NULL && pCount < 150) {
                if (dir->d_name[0] == 'C' && dir->d_name[1] == 'U' && dir->d_name[2] == 'S' && dir->d_name[3] == 'A') {
                    char gameName[100];
                    obterNomeJogoSFO(dir->d_name, gameName);
                    sprintf(menuStrDinamico[pCount], "%s (%s)", gameName, dir->d_name);
                    strcpy(caminhoPerfilAlvo[pCount], dir->d_name);
                    listaOpcoes[pCount] = menuStrDinamico[pCount];
                    mapOpcoes[pCount] = 400 + pCount;
                    pCount++;
                }
            } closedir(d);
        }
        if (pCount > 0) {
            for (int k = pCount; k < 150; k++) { listaOpcoes[k] = ""; mapOpcoes[k] = -1; }
            totalOpcoes = pCount; showOpcoes = true; selOpcao = 0; return;
        }
        else { sprintf(msgStatus, "NENHUM JOGO ENCONTRADO!"); msgTimer = 180; }
        visualizandoMidiaImagem = false; if (imgMidia) { stbi_image_free(imgMidia); imgMidia = NULL; } break;
    }

    case 12: {
        DIR* d = opendir("/system_data/priv/cache/profile");
        if (d) {
            int pCount = 0; struct dirent* dir;
            while ((dir = readdir(d)) != NULL && pCount < 150) {
                if (dir->d_name[0] == '0' && dir->d_name[1] == 'x') {
                    char onlineJsonPath[512]; sprintf(onlineJsonPath, "/system_data/priv/cache/profile/%s/online.json", dir->d_name);
                    char profileName[64] = "Desconhecido"; FILE* f = fopen(onlineJsonPath, "r");
                    if (f) {
                        char buf[1024]; size_t bytes = fread(buf, 1, sizeof(buf) - 1, f); buf[bytes] = '\0'; fclose(f);
                        char* ptr = strstr(buf, "\"firstName\":\"");
                        if (ptr) {
                            ptr += 13; char* end = strchr(ptr, '\"');
                            if (end && (end - ptr) < 63) { strncpy(profileName, ptr, end - ptr); profileName[end - ptr] = '\0'; }
                        }
                    }
                    sprintf(menuStrDinamico[pCount], "Aplicar a: %s (%s)", profileName, dir->d_name);
                    strcpy(caminhoPerfilAlvo[pCount], dir->d_name);
                    listaOpcoes[pCount] = menuStrDinamico[pCount]; mapOpcoes[pCount] = 20 + pCount; pCount++;
                }
            } closedir(d);

            if (pCount > 0) {
                for (int k = pCount; k < 150; k++) { listaOpcoes[k] = ""; mapOpcoes[k] = -1; }
                totalOpcoes = pCount; showOpcoes = true; selOpcao = 0; return;
            }
            else { sprintf(msgStatus, "NENHUM PERFIL ENCONTRADO!"); msgTimer = 180; }
        }
        else { sprintf(msgStatus, "ERRO AO LER PASTA DE PERFIS!"); msgTimer = 180; }
        visualizandoMidiaImagem = false; if (imgMidia) { stbi_image_free(imgMidia); imgMidia = NULL; } break;
    }

    case 13: {
        // Vem de Explorar, FTP ou Mídia: quem abriu o menu já guardou o caminho.
        char caminhoArquivo[512]; snprintf(caminhoArquivo, sizeof(caminhoArquivo), "%s", caminhoImagemAberta);

        if (imgMidia) { stbi_image_free(imgMidia); imgMidia = NULL; }
        mz_zip_archive zip_archive; memset(&zip_archive, 0, sizeof(zip_archive));
        if (mz_zip_reader_init_file(&zip_archive, caminhoArquivo, 0)) {
            const char* tempPath = "/data/HyperNeiva/configuracao/temporario/temp_avatar.png"; bool extraiu = false;
            mz_uint num_files = mz_zip_reader_get_num_files(&zip_archive);
            for (mz_uint i = 0; i < num_files; i++) {
                mz_zip_archive_file_stat file_stat;
                if (!mz_zip_reader_file_stat(&zip_archive, i, &file_stat)) continue;
                if (mz_zip_reader_is_file_a_directory(&zip_archive, i)) continue;
                char tempExtZip[256]; strcpy(tempExtZip, file_stat.m_filename);
                for (int k = 0; tempExtZip[k]; k++) tempExtZip[k] = tolower(tempExtZip[k]);
                if (strstr(tempExtZip, ".png") || strstr(tempExtZip, ".jpg") || strstr(tempExtZip, ".jpeg")) {
                    if (mz_zip_reader_extract_to_file(&zip_archive, i, tempPath, 0)) { extraiu = true; break; }
                }
            }
            if (extraiu) {
                int canais = 0; imgMidia = stbi_load(tempPath, &wM, &hM, &canais, 4);
                if (imgMidia) { visualizandoMidiaImagem = true; zoomMidia = 1.0f; fullscreenMidia = true; panMidiaX = 0; panMidiaY = 0; strcpy(caminhoImagemAberta, tempPath); }
                else { sprintf(msgStatus, "ERRO AO PROCESSAR A IMAGEM"); msgTimer = 120; }
            }
            else { sprintf(msgStatus, "AVATAR INVALIDO"); msgTimer = 120; }
            mz_zip_reader_end(&zip_archive);
        }
        else { sprintf(msgStatus, "FALHA AO ABRIR O ARQUIVO .xavatar"); msgTimer = 120; } break;
    }

    case 14: {
        if (imgMidia) { stbi_image_free(imgMidia); imgMidia = NULL; }
        int canais = 0; imgMidia = stbi_load(caminhoImagemAberta, &wM, &hM, &canais, 4);
        if (imgMidia) { visualizandoMidiaImagem = true; zoomMidia = 1.0f; fullscreenMidia = true; panMidiaX = 0; panMidiaY = 0; }
        else { sprintf(msgStatus, "ERRO AO CARREGAR IMAGEM"); msgTimer = 90; } break;
    }

    case 40: {
        int alvo = sAtual; for (int i = 0; i < tItens; i++) if (mItems[i]) { alvo = i; break; }
        char* nomeReal = nItems[alvo]; if (nomeReal[0] == '[') break; // Ignora se for pasta
        char caminhoArquivo[512]; sprintf(caminhoArquivo, "%s/%s", pExplorar, nomeReal);

        extern void abrirLeitor(const char* caminho);
        abrirLeitor(caminhoArquivo);
        showOpcoes = false;
        break;
    }

    case 190: {
        extern int temaMidiaTema(int midia);
        extern void temaMidiaDefinir(int midia, int tema);
        temaMidiaDefinir(4, (temaMidiaTema(4) + 1) % 5);
        int volta = selOpcao; abrirOpcoesVideos(); selOpcao = volta;
        break;
    }
    case 191: {
        extern void listarDiretorio(const char* path);
        snprintf(capaAlvoVideo, sizeof(capaAlvoVideo), "%s/%s", caminhoMidiaAtual, nomes[sel]);
        showOpcoes = false;
        listarDiretorio("/data/HyperNeiva/midia/imagens");
        snprintf(msgStatus, sizeof(msgStatus), "ESCOLHA A IMAGEM DA CAPA (X > USAR COMO CAPA)");
        msgTimer = 240;
        break;
    }
    case 192: { extern void videoCapaAlternarAuto(); videoCapaAlternarAuto(); int volta = selOpcao; abrirOpcoesVideos(); selOpcao = volta; break; }
    case 193: { extern void videoCapaAlternarSalvas(); videoCapaAlternarSalvas(); int volta = selOpcao; abrirOpcoesVideos(); selOpcao = volta; break; }
    case 196: {
        // Editor de imagem (network.cpp / editor_imagem_ui.h)
        extern bool editorImagemAbrir(const char* caminho);
        showOpcoes = false;
        visualizandoMidiaImagem = false;
        if (!editorImagemAbrir(caminhoImagemAberta)) { snprintf(msgStatus, sizeof(msgStatus), "NAO CONSEGUI ABRIR NO EDITOR"); msgTimer = 150; }
        break;
    }
    case 195: {
        extern bool videoDefinirCapa(const char* video, const char* imagem);
        extern void voltarNavegacao();
        bool ok = videoDefinirCapa(capaAlvoVideo, caminhoImagemAberta);
        capaAlvoVideo[0] = 0;
        showOpcoes = false;
        snprintf(msgStatus, sizeof(msgStatus), ok ? "CAPA TROCADA" : "NAO CONSEGUI GRAVAR A CAPA");
        msgTimer = 150;
        voltarNavegacao();
        break;
    }
    case 180: {
        extern void explorarTocarAudio(const char* caminhoArquivo);
        explorarTocarAudio(caminhoAudioAberto);
        showOpcoes = false;
        break;
    }
    case 181: {
        extern bool iaTranscreverArquivo(const char* caminho);
        iaTranscreverArquivo(caminhoAudioAberto);
        showOpcoes = false;
        break;
    }

    default: {
        if (op >= 20 && op < 170) {
            int pIdx = op - 20; char profileDir[512]; sprintf(profileDir, "/system_data/priv/cache/profile/%s", caminhoPerfilAlvo[pIdx]);

            DIR* d = opendir(profileDir);
            if (d) {
                struct dirent* dir;
                while ((dir = readdir(d)) != NULL) {
                    if (strcmp(dir->d_name, ".") != 0 && strcmp(dir->d_name, "..") != 0) {
                        char delPath[1024]; sprintf(delPath, "%s/%s", profileDir, dir->d_name); unlink(delPath);
                    }
                } closedir(d);
            }

            char* extCheck = strrchr(caminhoImagemAberta, '.');
            if (extCheck && strcasecmp(extCheck, ".xavatar") == 0) {
                mz_zip_archive zip_archive; memset(&zip_archive, 0, sizeof(zip_archive));
                if (mz_zip_reader_init_file(&zip_archive, caminhoImagemAberta, 0)) {
                    mz_uint num_files = mz_zip_reader_get_num_files(&zip_archive);
                    for (mz_uint i = 0; i < num_files; i++) {
                        mz_zip_archive_file_stat file_stat;
                        if (!mz_zip_reader_file_stat(&zip_archive, i, &file_stat)) continue;
                        if (mz_zip_reader_is_file_a_directory(&zip_archive, i)) continue;
                        char extPath[1024]; sprintf(extPath, "%s/%s", profileDir, file_stat.m_filename);
                        mz_zip_reader_extract_to_file(&zip_archive, i, extPath, 0);
                    }
                    mz_zip_reader_end(&zip_archive);
                }
            }
            else {
                int tw = 0, th = 0, tc = 0;
                unsigned char* tempImg = stbi_load(caminhoImagemAberta, &tw, &th, &tc, 4);
                if (tempImg) {
                    char destPng[1024]; char ddsPath[1024];
                    sprintf(destPng, "%s/avatar.png", profileDir);

                    unsigned char* img440 = (unsigned char*)malloc(440 * 440 * 4);
                    if (img440) {
                        redimensionarImagem(tempImg, tw, th, img440, 440, 440);
                        stbi_write_png(destPng, 440, 440, 4, img440, 440 * 4);

                        sprintf(ddsPath, "%s/avatar440.dds", profileDir); salvarComoDDS(ddsPath, img440, 440, 440);
                        free(img440);

                        unsigned char* img64 = (unsigned char*)malloc(64 * 64 * 4);
                        redimensionarImagem(tempImg, tw, th, img64, 64, 64);
                        sprintf(ddsPath, "%s/avatar64.dds", profileDir); salvarComoDDS(ddsPath, img64, 64, 64);
                        free(img64);

                        unsigned char* img128 = (unsigned char*)malloc(128 * 128 * 4);
                        redimensionarImagem(tempImg, tw, th, img128, 128, 128);
                        sprintf(ddsPath, "%s/avatar128.dds", profileDir); salvarComoDDS(ddsPath, img128, 128, 128);
                        free(img128);

                        unsigned char* img260 = (unsigned char*)malloc(260 * 260 * 4);
                        redimensionarImagem(tempImg, tw, th, img260, 260, 260);
                        sprintf(ddsPath, "%s/avatar.dds", profileDir); salvarComoDDS(ddsPath, img260, 260, 260);
                        sprintf(ddsPath, "%s/avatar260.dds", profileDir); salvarComoDDS(ddsPath, img260, 260, 260);
                        free(img260);
                    }
                    stbi_image_free(tempImg);
                }

                char vJson[1024]; sprintf(vJson, "%s/version.json", profileDir);
                FILE* fV = fopen(vJson, "w");
                if (fV) { fprintf(fV, "{\"cacheVersion\":\"5\"}"); fclose(fV); }

                char oJson[1024]; sprintf(oJson, "%s/online.json", profileDir);
                FILE* fO = fopen(oJson, "w");
                if (fO) {
                    fprintf(fO, "{\"avatarUrl\":\"http:\\/\\/static-resource.np.community.playstation.net\\/avatar_xl\\/WWS_E\\/E2096_xl.png\",\"firstName\":\"vamosjogarr\",\"lastName\":\"agora\",\"trophySummary\":\"{\\\"level\\\":1,\\\"progress\\\":25,\\\"earnedTrophies\\\":{\\\"platinum\\\":0,\\\"gold\\\":0,\\\"silver\\\":0,\\\"bronze\\\":1}}\",\"isOfficiallyVerified\":\"false\"}");
                    fclose(fO);
                }
            }
            sprintf(msgStatus, "PERFIL APLICADO! REINICIE O PS4."); msgTimer = 240;
            visualizandoMidiaImagem = false; if (imgMidia) { stbi_image_free(imgMidia); imgMidia = NULL; } break;
        }

        else if (op >= 200 && op < 350) {
            int pIdx = op - 200;
            char contaHomeDir[512];
            sprintf(contaHomeDir, "/system_data/priv/home/%s", caminhoPerfilAlvo[pIdx]);

            DIR* dh = opendir(contaHomeDir);
            if (dh) {
                closedir(dh);
                char themeDir[512];
                sprintf(themeDir, "%s/theme", contaHomeDir);
                sceKernelMkdir(themeDir, 0777);

                int tw = 0, th = 0, tc = 0;
                unsigned char* tempImg = stbi_load(caminhoImagemAberta, &tw, &th, &tc, 4);
                if (tempImg) {
                    char finalWallPath[1024];
                    sprintf(finalWallPath, "%s/wallpaper.png", themeDir);

                    unsigned char* img1080p = (unsigned char*)malloc(1920 * 1080 * 4);
                    if (img1080p) {
                        redimensionarImagem(tempImg, tw, th, img1080p, 1920, 1080);
                        stbi_write_png(finalWallPath, 1920, 1080, 4, img1080p, 1920 * 4);
                        sprintf(msgStatus, "FUNDO DO PS4 APLICADO! (CONTA %s)", caminhoPerfilAlvo[pIdx]);
                        free(img1080p);
                    }
                    else {
                        sprintf(msgStatus, "ERRO DE MEMORIA AO REDIMENSIONAR!");
                    }
                    stbi_image_free(tempImg);
                }
                else {
                    sprintf(msgStatus, "ERRO AO LER IMAGEM ORIGEM!");
                }
            }
            else {
                sprintf(msgStatus, "ERRO: CONTA INACESSIVEL!");
            }
            msgTimer = 240;
            visualizandoMidiaImagem = false;
            if (imgMidia) { stbi_image_free(imgMidia); imgMidia = NULL; }
            break;
        }

        else if (op >= 400 && op < 550) {
            int pIdx = op - 400;
            char cusaAlvo[64]; strcpy(cusaAlvo, caminhoPerfilAlvo[pIdx]);
            char destPath[1024];

            if (acaoJogoEscolhida == 31) sprintf(destPath, "/user/appmeta/%s/icon0.png", cusaAlvo);
            else if (acaoJogoEscolhida == 32) sprintf(destPath, "/user/appmeta/%s/pic1.png", cusaAlvo);
            else if (acaoJogoEscolhida == 33) sprintf(destPath, "/user/appmeta/%s/pic0.png", cusaAlvo);
            else if (acaoJogoEscolhida == 34) sprintf(destPath, "/user/appmeta/%s/splash.png", cusaAlvo);
            else if (acaoJogoEscolhida == 35) {
                DIR* dh = opendir("/user/home");
                bool foundSave = false;
                if (dh) {
                    struct dirent* dh_ent;
                    while ((dh_ent = readdir(dh)) != NULL) {
                        if (dh_ent->d_name[0] != '.') {
                            char checkPath[1024];
                            sprintf(checkPath, "/user/home/%s/savedata/%s/sce_sys", dh_ent->d_name, cusaAlvo);
                            DIR* dchk = opendir(checkPath);
                            if (dchk) {
                                closedir(dchk);
                                sprintf(destPath, "%s/icon0.png", checkPath);
                                copiarArquivoReal(caminhoImagemAberta, destPath);
                                foundSave = true;
                            }
                        }
                    } closedir(dh);
                }
                if (!foundSave) { sprintf(msgStatus, "SAVE DO JOGO NAO ENCONTRADO!"); msgTimer = 180; }
                else { sprintf(msgStatus, "ICONE DE SAVE APLICADO!"); msgTimer = 180; }
                visualizandoMidiaImagem = false; if (imgMidia) { stbi_image_free(imgMidia); imgMidia = NULL; } break;
            }

            if (acaoJogoEscolhida != 35) {
                copiarArquivoReal(caminhoImagemAberta, destPath);
                sprintf(msgStatus, "ASSET DO JOGO SUBSTITUIDO COM SUCESSO!"); msgTimer = 180;
            }
            visualizandoMidiaImagem = false; if (imgMidia) { stbi_image_free(imgMidia); imgMidia = NULL; } break;
        }
        break;
    }
    }

    if (!esperandoNomePasta && !esperandoRenomear && menuAtual != MENU_NOTEPAD && menuAtualEsq != MENU_NOTEPAD) {
        showOpcoes = false; msgTimer = 120;
    }
}

void atualizarImePasta_explorar() {
    if (!esperandoNomePasta && !esperandoRenomear) return;

    int status = (int)sceImeDialogGetStatus();
    if (status != IME_STATUS_RUNNING && status != 0) {
        OrbisDialogResult res; memset(&res, 0, sizeof(res)); sceImeDialogGetResult(&res);
        int32_t buttonId = *(int32_t*)&res;

        if (buttonId == 0) {
            char nomeFinal[256]; memset(nomeFinal, 0, sizeof(nomeFinal));
            uint16_t* bufRead = (uint16_t*)textoTeclado; int len = 0;
            for (int i = 0; i < 255; i++) { if (bufRead[i] == 0x0000) break; nomeFinal[len] = (char)bufRead[i]; len++; }
            nomeFinal[len] = '\0';
            bool ehEsq = (painelDuplo && painelAtivo == 0); char* pExplorar = ehEsq ? pathExplorarEsq : pathExplorar;

            if (strlen(nomeFinal) > 0) {
                char nPath[512];
                if (esperandoNomePasta) {
                    sprintf(nPath, "%s/%s", pExplorar, nomeFinal); sceKernelMkdir(nPath, 0777); sprintf(msgStatus, "PASTA CRIADA!");
                }
                else if (esperandoRenomear) {
                    if (!ehPastaParaRenomear && strlen(oldExtParaRenomear) > 0) { if (strrchr(nomeFinal, '.') == NULL) strcat(nomeFinal, oldExtParaRenomear); }
                    sprintf(nPath, "%s/%s", pExplorar, nomeFinal); rename(oldPathParaRenomear, nPath); sprintf(msgStatus, "RENOMEADO COM SUCESSO!");
                }
                if (ehEsq) listarDiretorioEsq(pExplorar); else listarDiretorio(pExplorar);
            }
        }
        sceImeDialogTerm(); esperandoNomePasta = false; esperandoRenomear = false; msgTimer = 120;
    }
}

// ==========================================================
// FUNÇÃO DE TROCA DE VÍDEO (L1 / R1) - ADICIONADA
// ==========================================================
void verificarTrocaDeVideo() {
    if (comando_trocar_video == 0) return;

    bool ehEsq = (painelDuplo && painelAtivo == 0);
    int tItens = ehEsq ? totalItensEsq : totalItens;
    char (*nItems)[256] = ehEsq ? nomesEsq : nomes;
    // Vídeos abertos por Midia estão na pasta de Midia, não na do Explorador.
    extern char caminhoMidiaAtual[512]; extern bool ehArquivoVideo(const char* nome);
    char* pExplorar = (menuAtual == MENU_MIDIA) ? caminhoMidiaAtual : (ehEsq ? pathExplorarEsq : pathExplorar);
    int* pSel = ehEsq ? &selEsq : &sel;

    int direcao = comando_trocar_video;
    comando_trocar_video = 0; // Consome o comando

    int i = *pSel + direcao;
    bool achou = false;

    // Busca circular na pasta atual
    while (i >= 0 && i < tItens) {
        if (nItems[i][0] != '[' && ehArquivoVideo(nItems[i])) { achou = true; break; }
        i += direcao;
    }

    if (!achou) {
        extern void avisarPlayer(const char* texto);
        avisarPlayer(direcao > 0 ? "Nao ha proximo video" : "Nao ha video anterior");
        return;
    }

    if (achou) {
        *pSel = i; // Sincroniza a barra do menu
        char nPath[512]; sprintf(nPath, "%s/%s", pExplorar, nItems[i]);
        iniciarVideoMP4(nPath);
    }
}