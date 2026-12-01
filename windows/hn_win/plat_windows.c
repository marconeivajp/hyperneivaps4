// hn_win: o que no Android vem do Java (plat_android.c) e no Windows vem da API do sistema:
// pastas do app, teclado de digitação (janela própria), links, área de transferência, memória e nome do PC.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <SDL.h>
#include "hn_plat.h"

// ---------------------------------------------------------------- pastas
// dados: <exe>/dados (o app grava em /data/HyperNeiva -> <exe>/dados/HyperNeiva, como uma versão portátil)
// app0: <exe>/app0 (assets); interno: pasta do usuário; removíveis: as outras unidades (D:, E:...)
static void hnBarras(char* s) { for (; *s; s++) if (*s == '\\') *s = '/'; }
void hnWinPastas(char* dados, char* interno, char* app0, char* removiveis) {
    wchar_t w[MAX_PATH]; char exe[MAX_PATH * 3];
    GetModuleFileNameW(NULL, w, MAX_PATH);
    WideCharToMultiByte(CP_UTF8, 0, w, -1, exe, sizeof(exe), NULL, NULL);
    hnBarras(exe);
    char* barra = strrchr(exe, '/'); if (barra) *barra = 0;
    snprintf(dados, 512, "%s/dados", exe);
    snprintf(app0, 512, "%s/app0", exe);
    CreateDirectoryA(dados, NULL);
    wchar_t* perfil = NULL;
    if (SHGetKnownFolderPath(&FOLDERID_Profile, 0, NULL, &perfil) == S_OK) {
        WideCharToMultiByte(CP_UTF8, 0, perfil, -1, interno, 512, NULL, NULL); CoTaskMemFree(perfil); hnBarras(interno);
    }
    else snprintf(interno, 512, "C:/Users");
    // outras unidades: a C: (sistema) fica de fora, ela é a "memória interna"
    removiveis[0] = 0;
    char sistema = 'C'; { char wd[MAX_PATH]; if (GetWindowsDirectoryA(wd, sizeof(wd))) sistema = wd[0]; }
    DWORD m = GetLogicalDrives();
    for (int i = 0; i < 26; i++) {
        if (!(m & (1u << i)) || 'A' + i == sistema) continue;
        char raiz[8]; snprintf(raiz, sizeof(raiz), "%c:/", 'A' + i);
        UINT t = GetDriveTypeA(raiz);
        if (t != DRIVE_FIXED && t != DRIVE_REMOVABLE) continue;
        size_t n = strlen(removiveis);
        if (n + 8 < 1024) snprintf(removiveis + n, 1024 - n, "%s%c:", n ? ";" : "", 'A' + i);
    }
}

// ---------------------------------------------------------------- teclado (janela de digitação)
// Como no Android, a resposta chega depois (hnPlatImeResposta): a janela roda numa thread própria.
static wchar_t hnImeTitulo[256], hnImeInicial[2048];
static int hnImeLimite = 0;
static HWND hnImeEdit;
#define HN_ID_OK 1
#define HN_ID_CANCELAR 2
static int hnImeRespondeu = 0;
static void hnImeResponder(HWND j, int botao) {
    if (hnImeRespondeu) return;
    hnImeRespondeu = 1;
    if (botao == 0) {
        int n = GetWindowTextLengthW(hnImeEdit);
        wchar_t* t = (wchar_t*)calloc(n + 1, sizeof(wchar_t));
        GetWindowTextW(hnImeEdit, t, n + 1);
        hnPlatImeResposta((const uint16_t*)t, n, 0);
        free(t);
    }
    else hnPlatImeResposta(NULL, 0, 1);
    DestroyWindow(j);
}
static WNDPROC hnEditOriginal;
static LRESULT CALLBACK hnEditProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_KEYDOWN && wp == VK_RETURN) { hnImeResponder(GetParent(h), 0); return 0; }
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) { hnImeResponder(GetParent(h), 1); return 0; }
    if (msg == WM_CHAR && (wp == '\r' || wp == 27)) return 0;
    return CallWindowProcW(hnEditOriginal, h, msg, wp, lp);
}
static LRESULT CALLBACK hnImeProc(HWND j, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_COMMAND:
        if (LOWORD(wp) == HN_ID_OK) hnImeResponder(j, 0);
        else if (LOWORD(wp) == HN_ID_CANCELAR) hnImeResponder(j, 1);
        return 0;
    case WM_CLOSE: hnImeResponder(j, 1); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(j, msg, wp, lp);
}
static void* hnImeThread(void* u) {
    (void)u;
    HINSTANCE inst = GetModuleHandleW(NULL);
    WNDCLASSW c; memset(&c, 0, sizeof(c));
    c.lpfnWndProc = hnImeProc; c.hInstance = inst; c.lpszClassName = L"HyperNeivaTeclado";
    c.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); c.hCursor = LoadCursor(NULL, IDC_ARROW);
    RegisterClassW(&c);
    int w = 640, h = 170;
    int x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2, y = (GetSystemMetrics(SM_CYSCREEN) - h) / 3;
    HWND j = CreateWindowExW(WS_EX_TOPMOST | WS_EX_DLGMODALFRAME, c.lpszClassName, hnImeTitulo, WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                             x, y, w, h, NULL, NULL, inst, NULL);
    HFONT fonte = CreateFontW(-18, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    hnImeEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", hnImeInicial, WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                16, 16, w - 48, 32, j, NULL, inst, NULL);
    if (hnImeLimite > 0) SendMessageW(hnImeEdit, EM_LIMITTEXT, hnImeLimite, 0);
    HWND ok = CreateWindowW(L"BUTTON", L"OK", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, w - 232, 64, 96, 34, j, (HMENU)HN_ID_OK, inst, NULL);
    HWND ca = CreateWindowW(L"BUTTON", L"Cancelar", WS_CHILD | WS_VISIBLE | WS_TABSTOP, w - 128, 64, 96, 34, j, (HMENU)HN_ID_CANCELAR, inst, NULL);
    SendMessageW(hnImeEdit, WM_SETFONT, (WPARAM)fonte, TRUE); SendMessageW(ok, WM_SETFONT, (WPARAM)fonte, TRUE); SendMessageW(ca, WM_SETFONT, (WPARAM)fonte, TRUE);
    hnEditOriginal = (WNDPROC)SetWindowLongPtrW(hnImeEdit, GWLP_WNDPROC, (LONG_PTR)hnEditProc);
    SendMessageW(hnImeEdit, EM_SETSEL, 0, -1);
    SetForegroundWindow(j); SetFocus(hnImeEdit);
    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) { if (!IsDialogMessageW(j, &m)) { TranslateMessage(&m); DispatchMessageW(&m); } }
    DeleteObject(fonte);
    return NULL;
}
bool hnPlatMostrarTeclado(const char* titulo, const char* inicial, int limite, int tipo) {
    (void)tipo;
    MultiByteToWideChar(CP_UTF8, 0, titulo ? titulo : "", -1, hnImeTitulo, 256);
    MultiByteToWideChar(CP_UTF8, 0, inicial ? inicial : "", -1, hnImeInicial, 2048);
    hnImeLimite = limite;
    hnImeRespondeu = 0;
    pthread_t t;
    if (pthread_create(&t, NULL, hnImeThread, NULL) != 0) return false;
    pthread_detach(t);
    return true;
}

// ---------------------------------------------------------------- sistema
void hnPlatAbrirLink(const char* url) {
    wchar_t w[2048]; MultiByteToWideChar(CP_UTF8, 0, url ? url : "", -1, w, 2048);
    ShellExecuteW(NULL, L"open", w, NULL, NULL, SW_SHOWNORMAL);
}
void hnPlatInstalarApk(const char* caminho) { hnPlatLog("APK no Windows: %s", caminho); }
uint64_t hnPlatMemoriaLivre(void) { MEMORYSTATUSEX m; m.dwLength = sizeof(m); GlobalMemoryStatusEx(&m); return m.ullAvailPhys; }
bool hnPlatEhTv(void) { return true; }   // tela deitada e controle/teclado, como na TV
const char* hnPlatNomeAparelho(void) {
    static char n[128] = "";
    if (!n[0]) { wchar_t w[64]; DWORD t = 64; if (GetComputerNameW(w, &t)) WideCharToMultiByte(CP_UTF8, 0, w, -1, n, sizeof(n), NULL, NULL); else strcpy(n, "PC"); }
    return n;
}
void* hnPlatVideoSuperficie(void) { return NULL; }
void hnPlatVideoPosicionar(int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; }
void hnPlatIrParaInicio(void) { }
bool hnPlatAcessoArquivos(void) { return true; }
void hnPlatPedirAcessoArquivos(void) { }
void hnPlatAtualizarPastas(void) { }
bool hnPlatTemCamera(void) { return false; }
void hnPlatCapturaPrevia(int x, int y, int w, int h, bool frente) { (void)x; (void)y; (void)w; (void)h; (void)frente; }
bool hnPlatCaptura(const char* acao, const char* caminho, int extra) { (void)acao; (void)caminho; (void)extra; return false; }
int hnPlatCapturaEstado(char* msg, int tam) { if (msg && tam > 0) snprintf(msg, tam, "Camera e captura de tela ainda nao existem no Windows."); return 0; }
void hnPlatFecharApp(void) { hnPlatPedirSaida(); }
void hnPlatVolume(int acao) { (void)acao; }
int hnPlatVolumeAtual(void) { return 50; }
void hnPlatTeclaMidia(int codigoAndroid) { (void)codigoAndroid; }
int hnPlatEntradas(char* saida, int tam) { if (tam > 0) saida[0] = 0; return 0; }
bool hnPlatTrocarEntrada(const char* id) { (void)id; return false; }
bool hnPlatAbrirConfiguracoes(const char* acao) { (void)acao; ShellExecuteW(NULL, L"open", L"ms-settings:", NULL, NULL, SW_SHOWNORMAL); return true; }
int hnPlatApps(char* saida, int tam) { if (tam > 0) saida[0] = 0; return 0; }
bool hnPlatAbrirApp(const char* pacote) { (void)pacote; return false; }
bool hnPlatDesinstalarApp(const char* pacote) { (void)pacote; return false; }
bool hnPlatInfoApp(const char* pacote) { (void)pacote; return false; }
bool hnPlatIconeApp(const char* pacote, uint32_t* px, int lado) { (void)pacote; (void)px; (void)lado; return false; }
// Navegador ao lado: no Windows abre no navegador do sistema
void hnPlatNavegadorAbrir(const char* url, int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; hnPlatAbrirLink(url); }
void hnPlatNavegadorFechar(void) { }
void hnPlatNavegadorFoco(bool pagina) { (void)pagina; }
bool hnPlatNavegadorFocado(void) { return false; }
void hnPlatNavegadorAcao(int acao) { (void)acao; }
int hnPlatNavegadorJs(const char* js) { (void)js; return 0; }
int hnPlatNavegadorResultado(int pedido, char* saida, int tam) { (void)pedido; if (tam > 0) saida[0] = 0; return 0; }
int hnPlatAreaTransferencia(char* saida, int tam) {
    char* t = SDL_GetClipboardText();
    int n = 0;
    if (t && tam > 0) { snprintf(saida, tam, "%s", t); n = (int)strlen(saida); }
    else if (tam > 0) saida[0] = 0;
    SDL_free(t);
    return n;
}
void hnPlatCopiarTexto(const char* texto) { SDL_SetClipboardText(texto ? texto : ""); }
