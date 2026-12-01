// hn_win: bibliotecas que ainda não foram compiladas para Windows (libssh2, TDLib e o torrent do
// libtorrent). As funções respondem "falhou" sem travar; o app mostra o erro da própria tela
// (SSH, Telegram e Stremio/torrent ficam indisponíveis até as bibliotecas existirem aqui).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

// ---- sinais (o registrador de crash do PS4 usa o sigaction do FreeBSD)
int sigaction(int sinal, const void* acao, void* antiga) { (void)sinal; (void)acao; (void)antiga; return -1; }

// ---- TDLib (Telegram)
int td_create_client_id(void) { return 1; }
void td_send(int cliente, const char* pedido) { (void)cliente; (void)pedido; }
const char* td_receive(double espera) { Sleep(espera > 0 ? (DWORD)(espera * 1000) : 0); return NULL; }
const char* td_execute(const char* pedido) { (void)pedido; return NULL; }

// ---- torrent
static void hnSemTorrent(char* erro, int tam) { if (erro && tam > 0) snprintf(erro, (size_t)tam, "torrent indisponivel no Windows"); }
int hn_torrent_iniciar(const char* dados, const char* destino) { (void)dados; (void)destino; return -1; }
int hn_torrent_adicionar(const char* origem, char* erro, int tam) { (void)origem; hnSemTorrent(erro, tam); return -1; }
void hn_torrent_atualizar(void) {}
int hn_torrent_total(void) { return 0; }
int hn_torrent_info(int indice, void* saida) { (void)indice; (void)saida; return -1; }
void hn_torrent_alternar_pausa(int indice) { (void)indice; }
void hn_torrent_remover(int indice, int apagar) { (void)indice; (void)apagar; }
void hn_torrent_encerrar(void) {}
int hn_torrent_fluxo_abrir(const char* origem, int arquivo, const char* pasta, char* erro, int tam) { (void)origem; (void)arquivo; (void)pasta; hnSemTorrent(erro, tam); return -1; }
int hn_torrent_fluxo_info(void* saida) { (void)saida; return -1; }
int hn_torrent_fluxo_ler(long long pos, void* destino, int tam, int esperaMs) { (void)pos; (void)destino; (void)tam; (void)esperaMs; return -1; }
void hn_torrent_fluxo_fechar(int apagar) { (void)apagar; }

// ---- libssh2: a sessão nunca nasce, então o resto não chega a ser chamado com dados reais
int libssh2_init(int flags) { (void)flags; return -1; }
void* libssh2_session_init_ex(void* a, void* b, void* c, void* d) { (void)a; (void)b; (void)c; (void)d; return NULL; }
int libssh2_session_last_error(void* s, char** msg, int* tam, int quer) {
    (void)s; (void)quer;
    static char texto[] = "SSH indisponivel no Windows";
    if (msg) *msg = texto;
    if (tam) *tam = (int)strlen(texto);
    return -1;
}
#define HN_SSH_INT(nome) int nome() { return -1; }
#define HN_SSH_PTR(nome) void* nome() { return NULL; }
HN_SSH_INT(libssh2_channel_close) HN_SSH_INT(libssh2_channel_eof) HN_SSH_INT(libssh2_channel_free)
HN_SSH_INT(libssh2_channel_process_startup) HN_SSH_INT(libssh2_channel_read_ex) HN_SSH_INT(libssh2_channel_request_pty_ex)
HN_SSH_INT(libssh2_channel_write_ex) HN_SSH_INT(libssh2_session_block_directions) HN_SSH_INT(libssh2_session_disconnect_ex)
HN_SSH_INT(libssh2_session_free) HN_SSH_INT(libssh2_session_handshake) HN_SSH_INT(libssh2_sftp_close_handle)
HN_SSH_INT(libssh2_sftp_fstat_ex) HN_SSH_INT(libssh2_sftp_mkdir_ex) HN_SSH_INT(libssh2_sftp_read) HN_SSH_INT(libssh2_sftp_readdir_ex)
HN_SSH_INT(libssh2_sftp_rename_ex) HN_SSH_INT(libssh2_sftp_rmdir_ex) HN_SSH_INT(libssh2_sftp_shutdown) HN_SSH_INT(libssh2_sftp_stat_ex)
HN_SSH_INT(libssh2_sftp_symlink_ex) HN_SSH_INT(libssh2_sftp_unlink_ex) HN_SSH_INT(libssh2_sftp_write)
HN_SSH_INT(libssh2_userauth_authenticated) HN_SSH_INT(libssh2_userauth_keyboard_interactive_ex) HN_SSH_INT(libssh2_userauth_password_ex)
HN_SSH_INT(libssh2_userauth_publickey_fromfile_ex)
void libssh2_session_set_blocking(void* s, int b) { (void)s; (void)b; }
void libssh2_session_set_timeout(void* s, long t) { (void)s; (void)t; }
HN_SSH_PTR(libssh2_channel_open_ex) HN_SSH_PTR(libssh2_hostkey_hash) HN_SSH_PTR(libssh2_sftp_init) HN_SSH_PTR(libssh2_sftp_open_ex)
HN_SSH_PTR(libssh2_userauth_list)
