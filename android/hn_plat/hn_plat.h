// Hyper Neiva - plataforma (hn_plat)
// Implementa no Android (e em Linux) as funções do sistema do PS4 que o app usa (sceKernel*, sceHttp*,
// sceImeDialog*, sceVideoOut*, sceAudioOut*, scePad*...). O código do app não muda: ele continua
// incluindo os cabeçalhos <orbis/...> do OpenOrbis (copiados em hn_plat/include) e chamando as mesmas
// funções. Ver android/PLANO_ANDROID.md.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>

#ifdef __cplusplus
extern "C" {
#endif

// ---- registro (logcat no Android + /HyperNeiva/plataforma_log.txt)
void hnPlatLog(const char* formato, ...);
extern bool hnPlatDiag;   // medições no log (existe <dados>/HyperNeiva/diagnostico_android.txt)

// ---- tempo
uint64_t hnPlatMicros(void);          // relógio monotônico em microssegundos

// ---- caminhos: "/data/HyperNeiva/x" -> pasta real do Android
// Devolve 'saida' (ou o próprio caminho, se não precisa traduzir).
const char* hnPlatTraduzir(const char* caminho, char* saida, size_t tam);
void hnPlatDefinirPastas(const char* dados, const char* interno, const char* app0, const char* removiveis);
const char* hnPlatPastaDados(void);   // ex.: /storage/emulated/0
int hnPlatArmazenamentos(char nomes[][64], char caminhos[][256], int max);   // Explorar: raízes do aparelho
int hnPlatTotalRemoviveis(void);
bool hnPlatAcessoArquivos(void);          // o app pode ler a memória interna inteira?
void hnPlatPedirAcessoArquivos(void);     // abre o pedido do sistema (Android 11+: tela "Acesso a todos os arquivos")
void hnPlatAtualizarPastas(void);         // relê memória interna e pendrives (depois de liberar o acesso)
// Celular em pé: tamanho do quadro vertical (false se a janela está deitada) e aviso do próximo flip.
bool hnPlatRetratoDims(int* w, int* h);
void hnPlatQuadroRetrato(int w, int h);      // 0,0 = quadro deitado 1920x1080
// Toque direto (celular): toques no quadro do app e passos de arrasto; o app transforma em botões.
bool hnPlatToqueTap(int* x, int* y);          // toque curto e parado (coordenadas do quadro 1920x1080)
int hnPlatToqueRolar(int* horizontal);        // um passo de arrasto: >0 baixo/direita, <0 cima/esquerda
void hnPlatPadInjetar(uint32_t botoes);       // aperta um botão como se viesse do controle
bool hnPlatToqueAtivo(void);                  // o último uso foi por toque (não controle/remoto)
// Gravador: câmera (prévia, foto, vídeo), gravação da tela e print (Java: Captura).
bool hnPlatTemCamera(void);
void hnPlatCapturaPrevia(int x, int y, int w, int h, bool frente);   // retângulo no quadro 1920x1080
bool hnPlatCaptura(const char* acao, const char* caminho, int extra);
int hnPlatCapturaEstado(char* msg, int tam);   // 0 parado, 1 gravando, 2 pausado, 3 esperando permissão

// ---- tela (plat_video.c)
bool hnPlatVideoIniciar(void);         // janela e textura (thread principal do SDL)
void hnPlatVideoApresentar(void);      // envia o último quadro pronto para a tela (thread principal)
void hnPlatVideoFim(void);

// ---- eventos e controle (plat_pad.c), chamados na thread principal
void hnPlatEventos(void);              // SDL_PollEvent: controles, toque, teclado, janela
bool hnPlatSair(void);
void hnPlatPedirSaida(void);                     // termina o laço principal (fecha o app)
void hnPlatIrParaInicio(void);                   // tela inicial do Android, app continua aberto
void hnPlatFecharApp(void);                      // fecha a Activity e o app
// Controles (Extra > Controles): este aparelho.
void hnPlatVolume(int acao);                     // 1 sobe, -1 desce, 0 liga/desliga o mudo
int hnPlatVolumeAtual(void);                     // 0 a 100; negativo = mudo
void hnPlatTeclaMidia(int codigoAndroid);        // KEYCODE_MEDIA_* para o app que está tocando
int hnPlatEntradas(char* saida, int tam);        // entradas da TV: "id\tnome\ttipo\n"
bool hnPlatTrocarEntrada(const char* id);
bool hnPlatAbrirConfiguracoes(const char* acao); // "" = configurações; ou uma ação Settings.ACTION_*
// Apps instalados (Extra > Apps instalados).
int hnPlatApps(char* saida, int tam);            // "pacote\tnome\n"
bool hnPlatAbrirApp(const char* pacote);
bool hnPlatDesinstalarApp(const char* pacote);
bool hnPlatInfoApp(const char* pacote);
bool hnPlatIconeApp(const char* pacote, uint32_t* px, int lado);   // ARGB
// Navegador ao lado (WebView por cima do quadro; retângulo em coordenadas do quadro 1920x1080).
void hnPlatNavegadorAbrir(const char* url, int x, int y, int w, int h);
void hnPlatNavegadorFechar(void);
void hnPlatNavegadorFoco(bool pagina);           // true: o remoto/teclado vai para a página
bool hnPlatNavegadorFocado(void);
void hnPlatNavegadorAcao(int acao);              // 0 voltar página, 1 recarregar, 2 avançar
int hnPlatNavegadorJs(const char* js);           // devolve o número do pedido
int hnPlatNavegadorResultado(int pedido, char* saida, int tam);   // -1 = ainda sem resposta
int hnPlatAreaTransferencia(char* saida, int tam);
void hnPlatCopiarTexto(const char* texto);
// Teclado de PC em jogos (Escritório 3D): WASD = analógico esquerdo, espaço = R1 (pular), J = X, Shift = L2.
void hnPlatModoJogoTeclado(bool ligar);
// Piano: com o modo ligado, cada tecla do teclado físico vira uma nota fixa (88, do Lá0 ao Dó8).
void hnPlatPianoTeclado(bool ligar);
int hnPlatPianoNotas(uint8_t notas[88]);         // 1 = tecla apertada; devolve quantas
bool hnPlatPianoTemTeclado(void);                // já veio nota do teclado físico
const char* hnPlatPianoRotulo(int nota);         // nome curto da tecla (0 = Lá0)
void* hnPlatVideoSuperficie(void);              // jobject Surface (global) ou NULL
void hnPlatVideoPosicionar(int x, int y, int w, int h);   // retângulo da SurfaceView em pixels da tela
bool hnPlatPadToqueVisivel(void);               // controle virtual aparecendo (celular)
void hnPlatPadDesenharToque(uint32_t* quadro);   // controle virtual por cima do quadro (celular)

// ---- som (plat_audio.c)
bool hnPlatAudioIniciar(void);

// ---- teclado do sistema (plat_ime.c)
void hnPlatImeResposta(const uint16_t* texto, int tamanho, int botao);   // chamado pelo Java

// ---- Android (plat_android.c / Java)
void hnPlatAbrirLink(const char* url);
void hnPlatInstalarApk(const char* caminho);
bool hnPlatMostrarTeclado(const char* titulo, const char* inicial, int limite, int tipo);
uint64_t hnPlatMemoriaLivre(void);     // bytes disponíveis para o app
bool hnPlatEhTv(void);
const char* hnPlatNomeAparelho(void);

#ifdef __cplusplus
}
#endif
