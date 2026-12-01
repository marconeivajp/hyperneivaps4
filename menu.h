#ifndef MENU_H
#define MENU_H

#include <stdint.h>

enum MenuLevel {
    ROOT,
    MENU_TIPO_JOGO,
    MENU_JOGAR_PS4,
    SCRAPER_LIST,
    JOGAR_XML,
    MENU_MUSICAS,
    MENU_EXPLORAR_HOME,
    MENU_EXPLORAR,
    MENU_BAIXAR,
    MENU_EDITAR,
    MENU_EDIT_TARGET,
    MENU_AUDIO_OPCOES,
    MENU_NOTEPAD,
    MENU_LOJAS,
    MENU_CAPAS, // <--- AQUI ESTÁ ELE DE VOLTA!
    MENU_CONSOLES,
    MENU_BAIXAR_DROPBOX_LISTA,
    MENU_BAIXAR_DROPBOX_UPLOAD,
    MENU_BAIXAR_DROPBOX_BACKUP,
    MENU_BAIXAR_FTP_SERVIDORES,
    MENU_BAIXAR_FTP_EDITAR_SERVIDOR,
    MENU_BAIXAR_FTP_LISTA,
    MENU_BAIXAR_FTP_UPLOAD_RAIZES,
    MENU_BAIXAR_FTP_UPLOAD,
    MENU_BAIXAR_REPOS,
    MENU_BAIXAR_GAMES_XMLS,
    MENU_BAIXAR_GAMES_LIST,
    MENU_BAIXAR_LINKS,
    MENU_BAIXAR_LINK_DIRETO,
    MENU_MIDIA,
    MENU_MIDIA_VIDEOS,
    MENU_MIDIA_LEITURA,
    MENU_EXTRA,
    MENU_INFORMACAO,
    MENU_CONTROLE_TESTE,
    MENU_INSTRUMENTOS,
    MENU_EMULADOR,
    MENU_LISTA_CORES,
    MENU_EMULADOR_EXECUCAO,
    MENU_EMU_CONTROLES, // NOVO: Tela de ajuda de controles do emulador
    MENU_RADIO_CATEGORIA,
    MENU_RADIO_LISTA,
    MENU_RADIO_FAVORITOS,
    MENU_ERRO_CRITICO,
    MENU_BAIXAR_DROPBOX_UPLOAD_RAIZES,
    MENU_BAIXAR_GITHUB,
    MENU_BAIXAR_GITHUB_REPOS,
    MENU_BAIXAR_GITHUB_RELEASES,
    MENU_BAIXAR_GITHUB_ARQUIVOS,
    MENU_TELEGRAM,
    MENU_BAIXAR_TORRENT,
    MENU_CONQUISTAS,
    MENU_VENTOINHA,
    MENU_TABELA_JOGOS,
    MENU_BAIXAR_RETROARCH,
    MENU_SISTEMAS,
    MENU_IA,           // Inteligência Artificial (Gemini), em network.cpp
    MENU_CHAVES,       // Chaves de API, em network.cpp
    MENU_PC_ARQUIVOS,  // FTP > [PC] Arquivos do PC, em network.cpp
    MENU_TEMPO,        // EXTRA > Previsão do tempo (network.cpp)
    MENU_DOWNLOADS,    // BAIXAR > Gerenciador de downloads (network.cpp)
    MENU_GDRIVE,       // BAIXAR > Google Drive (network.cpp)
    MENU_MEET,         // EXTRA > Meet (meet_tela.h)
    MENU_FERRAMENTAS,  // EXTRA > Ferramentas (ferramentas_ps4.h, incluido em extra.cpp)
    MENU_IPTV,         // EXTRA > IPTV (iptv.h, incluido em network.cpp)
    MENU_CONTROLES,    // EXTRA > Controles (controles_tela.h, incluido em network.cpp)
    MENU_APPS          // EXTRA > Apps instalados (controles_tela.h)
};

extern MenuLevel menuAtual;
extern char nomes[3000][256];
extern int totalItens;
extern int sel;
extern int off;
extern int offEsq;
extern char msgStatus[128];
extern int msgTimer;
extern uint32_t msgStatusColor; // NOVO: Cor da mensagem de status
extern char caminhoMidiaAtual[512];

void preencherRoot();
void preencherMenuJogar();
void preencherExplorerHome();
void abrirPastaMidia(const char* caminho);
void preencherMenuMidia();

#endif