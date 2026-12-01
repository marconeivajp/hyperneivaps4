// hn_plat: ponte com o Android (JNI) e ponto de entrada.
// A thread principal do SDL trata eventos (controle, toque, teclado) e apresenta os quadros; o laço do
// app (main() do main.cpp, renomeado para hn_app_main na compilação) roda numa thread própria, como
// no PS4. As funções Java ficam em br.hyperneiva.app.HyperNeivaActivity.
#include "hn_plat.h"
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <sys/stat.h>
#ifdef __ANDROID__
#include <jni.h>
#endif

int hn_app_main(void);
bool hnPlatDiag = false;
__attribute__((weak)) int av_jni_set_java_vm(void* vm, void* log_ctx);   // libavcodec/jni.h: o MediaCodec do FFmpeg precisa da JVM

#ifdef __ANDROID__
// ---------------------------------------------------------------- chamadas para o Java
static jmethodID hnMetodo(JNIEnv* env, jclass* classe, const char* nome, const char* assinatura) {
    jobject atividade = (jobject)SDL_AndroidGetActivity();
    *classe = (*env)->GetObjectClass(env, atividade);
    (*env)->DeleteLocalRef(env, atividade);
    return (*env)->GetStaticMethodID(env, *classe, nome, assinatura);
}
static void hnTexto(const char* nome, char* saida, size_t tam) {
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv(); jclass c; saida[0] = 0;
    jmethodID m = hnMetodo(env, &c, nome, "()Ljava/lang/String;");
    if (m) {
        jstring s = (jstring)(*env)->CallStaticObjectMethod(env, c, m);
        if (s) { const char* u = (*env)->GetStringUTFChars(env, s, NULL); snprintf(saida, tam, "%s", u ? u : ""); (*env)->ReleaseStringUTFChars(env, s, u); (*env)->DeleteLocalRef(env, s); }
    }
    (*env)->DeleteLocalRef(env, c);
}
static void hnChamarTexto(const char* nome, const char* arg) {
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv(); jclass c;
    jmethodID m = hnMetodo(env, &c, nome, "(Ljava/lang/String;)V");
    if (m) { jstring s = (*env)->NewStringUTF(env, arg); (*env)->CallStaticVoidMethod(env, c, m, s); (*env)->DeleteLocalRef(env, s); }
    (*env)->DeleteLocalRef(env, c);
}
void hnPlatAbrirLink(const char* url) { hnChamarTexto("abrirLink", url); }
void hnPlatInstalarApk(const char* caminho) { char t[1024]; hnChamarTexto("instalarApk", hnPlatTraduzir(caminho, t, sizeof(t))); }
bool hnPlatMostrarTeclado(const char* titulo, const char* inicial, int limite, int tipo) {
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv(); jclass c;
    jmethodID m = hnMetodo(env, &c, "mostrarTeclado", "(Ljava/lang/String;Ljava/lang/String;II)Z");
    jboolean ok = JNI_FALSE;
    if (m) {
        jstring t = (*env)->NewStringUTF(env, titulo), i = (*env)->NewStringUTF(env, inicial);
        ok = (*env)->CallStaticBooleanMethod(env, c, m, t, i, (jint)limite, (jint)tipo);
        (*env)->DeleteLocalRef(env, t); (*env)->DeleteLocalRef(env, i);
    }
    (*env)->DeleteLocalRef(env, c);
    return ok == JNI_TRUE;
}
uint64_t hnPlatMemoriaLivre(void) {
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv(); jclass c;
    jmethodID m = hnMetodo(env, &c, "memoriaLivre", "()J");
    jlong v = m ? (*env)->CallStaticLongMethod(env, c, m) : (jlong)(512ll << 20);
    (*env)->DeleteLocalRef(env, c);
    return (uint64_t)v;
}
bool hnPlatEhTv(void) {
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv(); jclass c;
    jmethodID m = hnMetodo(env, &c, "ehTv", "()Z");
    jboolean v = m ? (*env)->CallStaticBooleanMethod(env, c, m) : JNI_FALSE;
    (*env)->DeleteLocalRef(env, c);
    return v == JNI_TRUE;
}
static void hnChamarVoid(const char* nome) {
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv(); jclass c;
    jmethodID m = hnMetodo(env, &c, nome, "()V");
    if (m) (*env)->CallStaticVoidMethod(env, c, m);
    (*env)->DeleteLocalRef(env, c);
}
void hnPlatIrParaInicio(void) { hnChamarVoid("irParaInicio"); }
// Acesso a todos os arquivos (Explorar): consulta, pede ao sistema e relê as pastas depois de liberado.
bool hnPlatAcessoArquivos(void) {
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv(); jclass c;
    jmethodID m = hnMetodo(env, &c, "todosOsArquivos", "()Z");
    jboolean v = m ? (*env)->CallStaticBooleanMethod(env, c, m) : JNI_FALSE;
    (*env)->DeleteLocalRef(env, c);
    return v == JNI_TRUE;
}
void hnPlatPedirAcessoArquivos(void) { hnChamarVoid("pedirTodosArquivos"); }
void hnPlatAtualizarPastas(void) {
    char interno[512], removiveis[1024];
    hnTexto("pastaInterna", interno, sizeof(interno));
    hnTexto("pastasRemoviveis", removiveis, sizeof(removiveis));
    hnPlatDefinirPastas(NULL, interno, NULL, removiveis);
}

// ---- Controles, apps, navegador e área de transferência (Java: HyperNeivaActivity)
static void hnChamarInt(const char* nome, int v) {
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv(); jclass c;
    jmethodID m = hnMetodo(env, &c, nome, "(I)V");
    if (m) (*env)->CallStaticVoidMethod(env, c, m, (jint)v);
    (*env)->DeleteLocalRef(env, c);
}
static bool hnChamarTextoBool(const char* nome, const char* arg) {
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv(); jclass c; jboolean r = JNI_FALSE;
    jmethodID m = hnMetodo(env, &c, nome, "(Ljava/lang/String;)Z");
    if (m) { jstring s = (*env)->NewStringUTF(env, arg ? arg : ""); r = (*env)->CallStaticBooleanMethod(env, c, m, s); (*env)->DeleteLocalRef(env, s); }
    (*env)->DeleteLocalRef(env, c);
    return r == JNI_TRUE;
}
static int hnCopiarJString(JNIEnv* env, jstring s, char* saida, int tam) {
    if (tam > 0) saida[0] = 0;
    if (!s) return -1;
    const char* u = (*env)->GetStringUTFChars(env, s, NULL);
    int n = snprintf(saida, tam, "%s", u ? u : "");
    (*env)->ReleaseStringUTFChars(env, s, u);
    return n < tam ? n : tam - 1;
}
static int hnTextoGrande(const char* nome, char* saida, int tam) {
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv(); jclass c; int n = 0; saida[0] = 0;
    jmethodID m = hnMetodo(env, &c, nome, "()Ljava/lang/String;");
    if (m) { jstring s = (jstring)(*env)->CallStaticObjectMethod(env, c, m); n = hnCopiarJString(env, s, saida, tam); if (s) (*env)->DeleteLocalRef(env, s); }
    (*env)->DeleteLocalRef(env, c);
    return n < 0 ? 0 : n;
}
void hnPlatVolume(int acao) { hnChamarInt("volume", acao); }
int hnPlatVolumeAtual(void) {
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv(); jclass c;
    jmethodID m = hnMetodo(env, &c, "volumeAtual", "()I");
    int v = m ? (int)(*env)->CallStaticIntMethod(env, c, m) : 0;
    (*env)->DeleteLocalRef(env, c);
    return v;
}
void hnPlatTeclaMidia(int codigoAndroid) { hnChamarInt("teclaMidia", codigoAndroid); }
int hnPlatEntradas(char* saida, int tam) { return hnTextoGrande("entradas", saida, tam); }
bool hnPlatTrocarEntrada(const char* id) { return hnChamarTextoBool("trocarEntrada", id); }
bool hnPlatAbrirConfiguracoes(const char* acao) { return hnChamarTextoBool("abrirConfiguracoes", acao); }
int hnPlatApps(char* saida, int tam) { return hnTextoGrande("apps", saida, tam); }
bool hnPlatAbrirApp(const char* pacote) { return hnChamarTextoBool("abrirApp", pacote); }
bool hnPlatDesinstalarApp(const char* pacote) { return hnChamarTextoBool("desinstalarApp", pacote); }
bool hnPlatInfoApp(const char* pacote) { return hnChamarTextoBool("infoApp", pacote); }
bool hnPlatIconeApp(const char* pacote, uint32_t* px, int lado) {
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv(); jclass c; bool ok = false;
    jmethodID m = hnMetodo(env, &c, "iconeApp", "(Ljava/lang/String;I)[I");
    if (m) {
        jstring s = (*env)->NewStringUTF(env, pacote);
        jintArray a = (jintArray)(*env)->CallStaticObjectMethod(env, c, m, s, (jint)lado);
        if (a && (*env)->GetArrayLength(env, a) == lado * lado) { (*env)->GetIntArrayRegion(env, a, 0, lado * lado, (jint*)px); ok = true; }
        if (a) (*env)->DeleteLocalRef(env, a);
        (*env)->DeleteLocalRef(env, s);
    }
    (*env)->DeleteLocalRef(env, c);
    return ok;
}
// Retângulo no quadro 1920x1080 -> pixels da janela (mesma conta da apresentação).
extern int hnDestX, hnDestY, hnDestW, hnDestH;
void hnPlatNavegadorAbrir(const char* url, int x, int y, int w, int h) {
    int dw = hnDestW > 0 ? hnDestW : 1920, dh = hnDestH > 0 ? hnDestH : 1080;
    int jx = hnDestX + x * dw / 1920, jy = hnDestY + y * dh / 1080, jw = w * dw / 1920, jh = h * dh / 1080;
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv(); jclass c;
    jmethodID m = hnMetodo(env, &c, "navegadorAbrir", "(Ljava/lang/String;IIII)V");
    if (m) { jstring s = (*env)->NewStringUTF(env, url ? url : ""); (*env)->CallStaticVoidMethod(env, c, m, s, (jint)jx, (jint)jy, (jint)jw, (jint)jh); (*env)->DeleteLocalRef(env, s); }
    (*env)->DeleteLocalRef(env, c);
}
void hnPlatNavegadorFechar(void) { hnChamarVoid("navegadorFechar"); }
void hnPlatNavegadorFoco(bool pagina) {
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv(); jclass c;
    jmethodID m = hnMetodo(env, &c, "navegadorFoco", "(Z)V");
    if (m) (*env)->CallStaticVoidMethod(env, c, m, pagina ? JNI_TRUE : JNI_FALSE);
    (*env)->DeleteLocalRef(env, c);
}
bool hnPlatNavegadorFocado(void) {
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv(); jclass c;
    jmethodID m = hnMetodo(env, &c, "navegadorFocado", "()Z");
    jboolean r = m ? (*env)->CallStaticBooleanMethod(env, c, m) : JNI_FALSE;
    (*env)->DeleteLocalRef(env, c);
    return r == JNI_TRUE;
}
void hnPlatNavegadorAcao(int acao) { hnChamarInt("navegadorAcao", acao); }
int hnPlatNavegadorJs(const char* js) {
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv(); jclass c;
    jmethodID m = hnMetodo(env, &c, "navegadorJs", "(Ljava/lang/String;)I");
    int n = 0;
    if (m) { jstring s = (*env)->NewStringUTF(env, js); n = (int)(*env)->CallStaticIntMethod(env, c, m, s); (*env)->DeleteLocalRef(env, s); }
    (*env)->DeleteLocalRef(env, c);
    return n;
}
// -1 ainda sem resposta; senão o tamanho do texto (resposta do evaluateJavascript, em JSON).
int hnPlatNavegadorResultado(int pedido, char* saida, int tam) {
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv(); jclass c;
    jmethodID m = hnMetodo(env, &c, "navegadorResultado", "(I)Ljava/lang/String;");
    int n = -1;
    if (m) { jstring s = (jstring)(*env)->CallStaticObjectMethod(env, c, m, (jint)pedido); if (s) { n = hnCopiarJString(env, s, saida, tam); (*env)->DeleteLocalRef(env, s); } }
    (*env)->DeleteLocalRef(env, c);
    return n;
}
// ---- Gravador: câmera, gravação da tela e print (Java: Captura)
bool hnPlatTemCamera(void) {
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv(); jclass c;
    jmethodID m = hnMetodo(env, &c, "temCamera", "()Z");
    jboolean r = m ? (*env)->CallStaticBooleanMethod(env, c, m) : JNI_FALSE;
    (*env)->DeleteLocalRef(env, c);
    return r == JNI_TRUE;
}
// Prévia da câmera num retângulo do quadro 1920x1080 (convertido para a janela como o navegador).
void hnPlatCapturaPrevia(int x, int y, int w, int h, bool frente) {
    extern int hnQuadroAtualW, hnQuadroAtualH;   // quadro apresentado: deitado ou em pé
    int qw = hnQuadroAtualW > 0 ? hnQuadroAtualW : 1920, qh = hnQuadroAtualH > 0 ? hnQuadroAtualH : 1080;
    int dw = hnDestW > 0 ? hnDestW : qw, dh = hnDestH > 0 ? hnDestH : qh;
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "previa\t%d\t%d\t%d\t%d\t%d", hnDestX + x * dw / qw, hnDestY + y * dh / qh, w * dw / qw, h * dh / qh, frente ? 1 : 0);
    hnChamarTextoBool("captura", cmd);
}
// acao: foto, video, tela, print, pausar, continuar, parar, fechar_previa. O caminho (do PS4) vira o real.
bool hnPlatCaptura(const char* acao, const char* caminho, int extra) {
    char real[1024] = "", cmd[1200];
    if (caminho && caminho[0]) { const char* r = hnPlatTraduzir(caminho, real, sizeof(real)); if (r != real) snprintf(real, sizeof(real), "%s", r); }
    if (real[0]) snprintf(cmd, sizeof(cmd), "%s\t%s\t%d", acao, real, extra);
    else snprintf(cmd, sizeof(cmd), "%s", acao);
    return hnChamarTextoBool("captura", cmd);
}
// Estado: 0 parado, 1 gravando, 2 pausado, 3 esperando a permissão do sistema; msg recebe o aviso.
int hnPlatCapturaEstado(char* msg, int tam) {
    char t[512]; hnTextoGrande("capturaEstado", t, sizeof(t));
    char* b = strchr(t, '|');
    if (msg && tam > 0) snprintf(msg, tam, "%s", b ? b + 1 : "");
    return atoi(t);
}
int hnPlatAreaTransferencia(char* saida, int tam) { return hnTextoGrande("areaTransferencia", saida, tam); }
void hnPlatCopiarTexto(const char* texto) { hnChamarTexto("copiarTexto", texto ? texto : ""); }
// Fecha a Activity (sai da lista de recentes); o onDestroy manda SDL_QUIT e o laço principal termina.
// hnPlatPedirSaida garante o fim mesmo se o Java não responder.
void hnPlatFecharApp(void) { hnPlatLog("fechar app pedido pelo menu"); hnChamarVoid("fecharApp"); hnPlatPedirSaida(); }
const char* hnPlatNomeAparelho(void) { static char n[128] = ""; if (!n[0]) hnTexto("nomeAparelho", n, sizeof(n)); return n[0] ? n : "Android"; }
// Superfície de vídeo (SurfaceView atrás da tela do SDL) para o MediaCodec desenhar direto.
void* hnPlatVideoSuperficie(void) {
    static jobject atual = NULL;
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv(); jclass c;
    jmethodID m = hnMetodo(env, &c, "superficieVideo", "()Landroid/view/Surface;");
    jobject s = m ? (*env)->CallStaticObjectMethod(env, c, m) : NULL;
    (*env)->DeleteLocalRef(env, c);
    if (!s) return NULL;
    if (!atual || !(*env)->IsSameObject(env, atual, s)) {
        if (atual) (*env)->DeleteGlobalRef(env, atual);
        atual = (*env)->NewGlobalRef(env, s);
    }
    (*env)->DeleteLocalRef(env, s);
    return atual;
}
void hnPlatVideoPosicionar(int x, int y, int w, int h) {
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv(); jclass c;
    jmethodID m = hnMetodo(env, &c, "posicionarVideo", "(IIII)V");
    if (m) (*env)->CallStaticVoidMethod(env, c, m, (jint)x, (jint)y, (jint)w, (jint)h);
    (*env)->DeleteLocalRef(env, c);
}

// Resposta do teclado (chamada pelo Java na thread da interface).
JNIEXPORT void JNICALL Java_br_hyperneiva_app_HyperNeivaActivity_nativeTecladoResposta(JNIEnv* env, jclass c, jstring texto, jint botao) {
    (void)c;
    const jchar* s = texto ? (*env)->GetStringChars(env, texto, NULL) : NULL;
    int n = texto ? (*env)->GetStringLength(env, texto) : 0;
    hnPlatImeResposta((const uint16_t*)s, n, (int)botao);
    if (s) (*env)->ReleaseStringChars(env, texto, s);
}
#elif !defined(_WIN32)
// ---------------------------------------------------------------- fora do Android (teste no PC; o Windows fica em windows/hn_win/plat_windows.c)
void hnPlatAbrirLink(const char* url) { hnPlatLog("abrir link: %s", url); }
void hnPlatInstalarApk(const char* caminho) { hnPlatLog("instalar apk: %s", caminho); }
bool hnPlatMostrarTeclado(const char* titulo, const char* inicial, int limite, int tipo) { (void)limite; (void)tipo; hnPlatLog("teclado: %s [%s]", titulo, inicial); hnPlatImeResposta(NULL, 0, 1); return true; }
uint64_t hnPlatMemoriaLivre(void) { return 512ull << 20; }
bool hnPlatEhTv(void) { return false; }
const char* hnPlatNomeAparelho(void) { return "PC"; }
void* hnPlatVideoSuperficie(void) { return NULL; }
void hnPlatVideoPosicionar(int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; }
void hnPlatIrParaInicio(void) { hnPlatLog("ir para a tela inicial"); }
bool hnPlatAcessoArquivos(void) { return true; }
bool hnPlatTemCamera(void) { return false; }
void hnPlatCapturaPrevia(int x, int y, int w, int h, bool frente) { (void)x; (void)y; (void)w; (void)h; (void)frente; }
bool hnPlatCaptura(const char* acao, const char* caminho, int extra) { hnPlatLog("captura %s %s %d", acao, caminho ? caminho : "", extra); return false; }
int hnPlatCapturaEstado(char* msg, int tam) { if (msg && tam > 0) snprintf(msg, tam, "Captura so no Android."); return 0; }
void hnPlatPedirAcessoArquivos(void) { hnPlatLog("pedir acesso a todos os arquivos"); }
void hnPlatAtualizarPastas(void) { }
void hnPlatFecharApp(void) { hnPlatPedirSaida(); }
void hnPlatVolume(int acao) { hnPlatLog("volume %d", acao); }
int hnPlatVolumeAtual(void) { return 50; }
void hnPlatTeclaMidia(int codigoAndroid) { hnPlatLog("tecla de midia %d", codigoAndroid); }
int hnPlatEntradas(char* saida, int tam) { if (tam > 0) saida[0] = 0; return 0; }
bool hnPlatTrocarEntrada(const char* id) { (void)id; return false; }
bool hnPlatAbrirConfiguracoes(const char* acao) { (void)acao; return false; }
int hnPlatApps(char* saida, int tam) { if (tam > 0) saida[0] = 0; return 0; }
bool hnPlatAbrirApp(const char* pacote) { (void)pacote; return false; }
bool hnPlatDesinstalarApp(const char* pacote) { (void)pacote; return false; }
bool hnPlatInfoApp(const char* pacote) { (void)pacote; return false; }
bool hnPlatIconeApp(const char* pacote, uint32_t* px, int lado) { (void)pacote; (void)px; (void)lado; return false; }
void hnPlatNavegadorAbrir(const char* url, int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; hnPlatLog("navegador: %s", url); }
void hnPlatNavegadorFechar(void) { }
void hnPlatNavegadorFoco(bool pagina) { (void)pagina; }
bool hnPlatNavegadorFocado(void) { return false; }
void hnPlatNavegadorAcao(int acao) { (void)acao; }
int hnPlatNavegadorJs(const char* js) { (void)js; return 0; }
int hnPlatNavegadorResultado(int pedido, char* saida, int tam) { (void)pedido; if (tam > 0) saida[0] = 0; return 0; }
int hnPlatAreaTransferencia(char* saida, int tam) { if (tam > 0) saida[0] = 0; return 0; }
void hnPlatCopiarTexto(const char* texto) { (void)texto; }
#endif

// ---------------------------------------------------------------- entrada
static volatile bool hnAppTerminou = false;
static void* hnAppThread(void* u) { (void)u; pthread_setname_np(pthread_self(), "hn_app"); int r = hn_app_main(); hnPlatLog("app terminou (%d)", r); hnAppTerminou = true; return NULL; }

int SDL_main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) return 1;
    char dados[512] = ".", interno[512] = ".", app0[512] = "./app0", removiveis[1024] = "";
#ifdef __ANDROID__
    hnTexto("pastaDados", dados, sizeof(dados));
    hnTexto("pastaInterna", interno, sizeof(interno));
    hnTexto("pastaApp0", app0, sizeof(app0));
    hnTexto("pastasRemoviveis", removiveis, sizeof(removiveis));
#endif
#ifdef _WIN32
    { extern void hnWinPastas(char*, char*, char*, char*); extern void hnWinRedeIniciar(void); hnWinPastas(dados, interno, app0, removiveis); hnWinRedeIniciar(); }
#endif
#ifdef __ANDROID__
    { JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv(); JavaVM* vm = NULL;
      if (env && (*env)->GetJavaVM(env, &vm) == 0 && vm && av_jni_set_java_vm) av_jni_set_java_vm(vm, NULL); }
#endif
    hnPlatDefinirPastas(dados, interno, app0, removiveis);
    char hn[600]; snprintf(hn, sizeof(hn), "%s/HyperNeiva", dados); mkdir(hn, 0777);
    { char d[700]; struct stat st; snprintf(d, sizeof(d), "%s/diagnostico_android.txt", hn); hnPlatDiag = stat(d, &st) == 0; }
    hnPlatLog("inicio: dados=%s interno=%s app0=%s removiveis=%s tv=%d", dados, interno, app0, removiveis, hnPlatEhTv());
    { /* confere a cópia dos arquivos do app (assets do APK -> app0): sem eles, fontes e imagens faltam */
        char p[600]; struct stat st; const char* itens[] = { "assets/fonts", "assets/images", "assets/audio" };
        for (int i = 0; i < 3; i++) { snprintf(p, sizeof(p), "%s/%s", app0, itens[i]); hnPlatLog("app0: %s %s", itens[i], stat(p, &st) == 0 ? "ok" : "FALTA"); }
    }
    if (!hnPlatVideoIniciar()) return 2;
    hnPlatAudioIniciar();
    pthread_t t; pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 8u << 20);
    if (pthread_create(&t, &a, hnAppThread, NULL) != 0) { hnPlatLog("thread do app falhou"); return 3; }
    pthread_attr_destroy(&a);
    while (!hnPlatSair() && !hnAppTerminou) {
        hnPlatEventos();
        hnPlatVideoApresentar();   // vsync: ~60 vezes por segundo
    }
    hnPlatVideoFim();
    SDL_Quit();
    exit(0);
}
