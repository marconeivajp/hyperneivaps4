// hn_plat: UserService, SystemService, Bgft (downloads/instalação do PS4) e AppInstUtil.
#include "hn_plat.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>

// ---------------------------------------------------------------- usuário
int sceUserServiceInitialize(void* p) { (void)p; return 0; }
int sceUserServiceGetInitialUser(int* u) { if (u) *u = 1; return 0; }
int sceUserServiceGetForegroundUser(int* u) { if (u) *u = 1; return 0; }
int sceUserServiceGetUserName(int u, char* nome, size_t tam) { (void)u; snprintf(nome, tam, "%s", hnPlatNomeAparelho()); return 0; }
int sceUserServiceGetLoginUserIdList(int* lista) { if (lista) { lista[0] = 1; for (int i = 1; i < 4; i++) lista[i] = -1; } return 0; }

// ---------------------------------------------------------------- sistema
// Parâmetros do PS4 que o app lê: 1 idioma (portugues do Brasil = 17), 2 formato de data, 3 formato de hora,
// 4 fuso em minutos e 5 horário de verão. O fuso vem do aparelho (tm_gmtoff já inclui o horário de verão,
// por isso o 5 fica 0): o app soma o fuso ao UTC e usa gmtime, como no PS4.
int32_t sceSystemServiceParamGetInt(int32_t id, int32_t* valor) {
    if (!valor) return -1;
    switch (id) { case 1: *valor = 17; break; case 2: *valor = 1; break; case 3: *valor = 1; break;
#ifdef _WIN32   // o tm do Windows não tem tm_gmtoff: diferença entre a hora local e a UTC
    case 4: { time_t agora = time(NULL); struct tm l, u; localtime_r(&agora, &l); gmtime_r(&agora, &u); l.tm_isdst = 0;
              *valor = (int32_t)(difftime(mktime(&l), mktime(&u)) / 60); break; }
#else
    case 4: { time_t agora = time(NULL); struct tm t; *valor = localtime_r(&agora, &t) ? (int32_t)(t.tm_gmtoff / 60) : 0; break; }
#endif
    default: *valor = 0; break; }
    return 0;
}
int32_t sceSystemServiceParamGetString(int32_t id, char* buf, size_t tam) { (void)id; if (buf && tam) buf[0] = 0; return 0; }
int sceSystemServiceHideSplashScreen(void) { return 0; }
int sceSystemServiceLaunchWebBrowser(const char* url, void* param) { (void)param; if (!url) return -1; hnPlatAbrirLink(url); return 0; }
int sceSystemServiceLaunchApp(const char* titulo, const char** argv, void* param) { (void)titulo; (void)argv; (void)param; return -1; }
int sceSystemServiceLoadExec(const char* caminho, const char* args[]) { (void)caminho; (void)args; return -1; }
int sceSystemServiceGetStatus(void* status) { if (status) memset(status, 0, 16); return 0; }

// ---------------------------------------------------------------- instalação de pacotes
// O PS4 instala .pkg pelo gerenciador de downloads (Bgft). No Android: .apk abre o instalador do
// sistema; .pkg não instala (fica salvo para levar ao PS4) e o app mostra o aviso pelo código de erro.
#define HN_SO_NO_PS4 ((int)0x80990088u)
int sceAppInstUtilInitialize(void) { return 0; }
int sceAppInstUtilAppInstallPkg(const char* caminho, void* reservado) {
    (void)reservado;
    if (caminho && strlen(caminho) > 4 && !strcasecmp(caminho + strlen(caminho) - 4, ".apk")) { hnPlatInstalarApk(caminho); return 0; }
    return HN_SO_NO_PS4;
}
int sceBgftServiceInit(void* p) { (void)p; return 0; }
int sceBgftServiceIntInit(void* p) { (void)p; return 0; }
int sceBgftServiceTerm(void) { return 0; }
int sceBgftServiceIntTerm(void) { return 0; }
// Registro de pacote: o primeiro campo da estrutura de parâmetros do PS4 é o usuário; o caminho/URL
// vem logo depois. Como a estrutura muda entre versões, o .apk é tratado pelo próprio app.
int sceBgftServiceIntDebugDownloadRegisterPkg(const void* params, int* tarefa) { (void)params; if (tarefa) *tarefa = -1; return HN_SO_NO_PS4; }
int sceBgftServiceIntDownloadRegisterTaskByStorageEx(const void* params, int* tarefa) { (void)params; if (tarefa) *tarefa = -1; return HN_SO_NO_PS4; }
int sceBgftServiceDownloadStartTask(int tarefa) { (void)tarefa; return HN_SO_NO_PS4; }
int sceBgftServiceDownloadGetProgress(int tarefa, void* progresso) { (void)tarefa; if (progresso) memset(progresso, 0, 64); return HN_SO_NO_PS4; }
int sceBgftServiceIntDownloadFindActiveTask(const char* id, int subtipo, int* tarefa) { (void)id; (void)subtipo; if (tarefa) *tarefa = -1; return HN_SO_NO_PS4; }
int sceBgftServiceIntDownloadUnregisterTask(int tarefa) { (void)tarefa; return 0; }
int sceBgftServiceDownloadStopTask(int tarefa) { (void)tarefa; return 0; }
