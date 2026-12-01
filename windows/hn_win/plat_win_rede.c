// hn_win: sockets POSIX sobre o Winsock.
// O app guarda o socket num int, fecha com close(), lê com read() e confere errno (EAGAIN, EINPROGRESS).
// Cada socket criado aqui fica num registro: close/read/write (--wrap, ver windows/hn_win/wraps.txt)
// mandam os sockets para closesocket/recv/send e o resto para o CRT.
#include "hn_win_sock.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <io.h>
#include <pthread.h>
#undef socket
#undef accept
#undef connect
#undef bind
#undef listen
#undef send
#undef recv
#undef sendto
#undef recvfrom
#undef setsockopt
#undef getsockopt
#undef select
#undef poll
#undef shutdown
#undef getsockname
#undef getpeername

// ---- registro dos sockets
#define HN_MAX_SOCK 4096
static SOCKET hnSocks[HN_MAX_SOCK];
static int hnTotalSocks = 0;
static pthread_mutex_t hnSockTrava = PTHREAD_MUTEX_INITIALIZER;
static void hnRegistrar(SOCKET s) {
    pthread_mutex_lock(&hnSockTrava);
    for (int i = 0; i < hnTotalSocks; i++) if (hnSocks[i] == s) { pthread_mutex_unlock(&hnSockTrava); return; }
    if (hnTotalSocks < HN_MAX_SOCK) hnSocks[hnTotalSocks++] = s;
    pthread_mutex_unlock(&hnSockTrava);
}
static int hnRemover(SOCKET s) {
    int achou = 0;
    pthread_mutex_lock(&hnSockTrava);
    for (int i = 0; i < hnTotalSocks; i++) if (hnSocks[i] == s) { hnSocks[i] = hnSocks[--hnTotalSocks]; achou = 1; break; }
    pthread_mutex_unlock(&hnSockTrava);
    return achou;
}
int hn_win_eh_socket(int fd) {
    if (fd < 0) return 0;
    int achou = 0;
    pthread_mutex_lock(&hnSockTrava);
    for (int i = 0; i < hnTotalSocks; i++) if (hnSocks[i] == (SOCKET)fd) { achou = 1; break; }
    pthread_mutex_unlock(&hnSockTrava);
    return achou;
}

// ---- Winsock: inicia uma vez
static pthread_once_t hnWsaUma = PTHREAD_ONCE_INIT;
static void hnWsaIniciar(void) { WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); }
void hnWinRedeIniciar(void) { pthread_once(&hnWsaUma, hnWsaIniciar); }

// erro do Winsock -> errno (os valores POSIX do errno.h do MinGW)
static int hnErro(void) {
    int e = WSAGetLastError();
    switch (e) {
    case WSAEWOULDBLOCK: errno = EWOULDBLOCK; break;
    case WSAEINPROGRESS: errno = EINPROGRESS; break;
    case WSAEALREADY: errno = EALREADY; break;
    case WSAECONNREFUSED: errno = ECONNREFUSED; break;
    case WSAECONNRESET: errno = ECONNRESET; break;
    case WSAECONNABORTED: errno = ECONNABORTED; break;
    case WSAETIMEDOUT: errno = ETIMEDOUT; break;
    case WSAENOTCONN: errno = ENOTCONN; break;
    case WSAEISCONN: errno = EISCONN; break;
    case WSAEADDRINUSE: errno = EADDRINUSE; break;
    case WSAEADDRNOTAVAIL: errno = EADDRNOTAVAIL; break;
    case WSAENETUNREACH: errno = ENETUNREACH; break;
    case WSAEHOSTUNREACH: errno = EHOSTUNREACH; break;
    case WSAEINTR: errno = EINTR; break;
    case WSAEINVAL: errno = EINVAL; break;
    case WSAENOTSOCK: errno = ENOTSOCK; break;
    case WSAEMSGSIZE: errno = EMSGSIZE; break;
    case WSAESHUTDOWN: errno = EPIPE; break;
    default: errno = EIO; break;
    }
    return -1;
}

int hn_win_socket(int d, int t, int p) {
    hnWinRedeIniciar();
    SOCKET s = socket(d, t, p);
    if (s == INVALID_SOCKET) return hnErro();
    hnRegistrar(s);
    return (int)s;
}
int hn_win_accept(int s, struct sockaddr* a, socklen_t* n) {
    SOCKET c = accept((SOCKET)s, a, n);
    if (c == INVALID_SOCKET) return hnErro();
    hnRegistrar(c);
    return (int)c;
}
int hn_win_connect(int s, const struct sockaddr* a, socklen_t n) {
    if (connect((SOCKET)s, a, n) == 0) return 0;
    int r = hnErro();
    if (errno == EWOULDBLOCK) errno = EINPROGRESS;   // connect sem bloquear: no POSIX é EINPROGRESS
    return r;
}
int hn_win_bind(int s, const struct sockaddr* a, socklen_t n) { return bind((SOCKET)s, a, n) == 0 ? 0 : hnErro(); }
int hn_win_listen(int s, int n) { return listen((SOCKET)s, n) == 0 ? 0 : hnErro(); }
ssize_t hn_win_send(int s, const void* b, size_t n, int f) { int r = send((SOCKET)s, (const char*)b, (int)n, f); return r == SOCKET_ERROR ? hnErro() : r; }
ssize_t hn_win_recv(int s, void* b, size_t n, int f) { int r = recv((SOCKET)s, (char*)b, (int)n, f); return r == SOCKET_ERROR ? hnErro() : r; }
ssize_t hn_win_sendto(int s, const void* b, size_t n, int f, const struct sockaddr* a, socklen_t an) {
    int r = sendto((SOCKET)s, (const char*)b, (int)n, f, a, an); return r == SOCKET_ERROR ? hnErro() : r;
}
ssize_t hn_win_recvfrom(int s, void* b, size_t n, int f, struct sockaddr* a, socklen_t* an) {
    int r = recvfrom((SOCKET)s, (char*)b, (int)n, f, a, an); return r == SOCKET_ERROR ? hnErro() : r;
}
int hn_win_setsockopt(int s, int nivel, int nome, const void* v, socklen_t n) {
    // SO_RCVTIMEO/SO_SNDTIMEO: POSIX usa struct timeval; o Winsock, DWORD em milissegundos
    if (nivel == SOL_SOCKET && (nome == SO_RCVTIMEO || nome == SO_SNDTIMEO) && n == sizeof(struct timeval)) {
        const struct timeval* tv = (const struct timeval*)v;
        DWORD ms = (DWORD)(tv->tv_sec * 1000 + tv->tv_usec / 1000);
        return setsockopt((SOCKET)s, nivel, nome, (const char*)&ms, sizeof(ms)) == 0 ? 0 : hnErro();
    }
    if (nivel == SOL_SOCKET && nome == 0) return 0;   // SO_NOSIGPIPE (não existe no Windows)
    return setsockopt((SOCKET)s, nivel, nome, (const char*)v, n) == 0 ? 0 : hnErro();
}
int hn_win_getsockopt(int s, int nivel, int nome, void* v, socklen_t* n) {
    return getsockopt((SOCKET)s, nivel, nome, (char*)v, n) == 0 ? 0 : hnErro();
}
int hn_win_select(int n, fd_set* r, fd_set* w, fd_set* e, struct timeval* t) {
    (void)n;
    if ((!r || !r->fd_count) && (!w || !w->fd_count) && (!e || !e->fd_count)) {   // select só para esperar
        if (t) Sleep((DWORD)(t->tv_sec * 1000 + t->tv_usec / 1000));
        return 0;
    }
    int x = select(0, r, w, e, t);
    return x == SOCKET_ERROR ? hnErro() : x;
}
int hn_win_poll(struct pollfd* f, unsigned long n, int ms) { int r = WSAPoll(f, n, ms); return r == SOCKET_ERROR ? hnErro() : r; }
int hn_win_shutdown(int s, int como) { return shutdown((SOCKET)s, como) == 0 ? 0 : hnErro(); }
int hn_win_getsockname(int s, struct sockaddr* a, socklen_t* n) { return getsockname((SOCKET)s, a, n) == 0 ? 0 : hnErro(); }
int hn_win_getpeername(int s, struct sockaddr* a, socklen_t* n) { return getpeername((SOCKET)s, a, n) == 0 ? 0 : hnErro(); }
int hn_win_nao_bloquear(int s, int sim) { u_long v = sim ? 1 : 0; return ioctlsocket((SOCKET)s, FIONBIO, &v) == 0 ? 0 : hnErro(); }
int ioctl(int fd, unsigned long pedido, ...) {
    va_list a; va_start(a, pedido); void* arg = va_arg(a, void*); va_end(a);
    if (!hn_win_eh_socket(fd)) { errno = ENOTTY; return -1; }
    u_long v = arg ? (u_long)*(int*)arg : 0;
    if (ioctlsocket((SOCKET)fd, (long)pedido, &v) != 0) return hnErro();
    if (arg && pedido == (unsigned long)FIONREAD) *(int*)arg = (int)v;
    return 0;
}

// ---- close/read/write: socket ou arquivo (--wrap)
int __real_close(int fd);
int __wrap_close(int fd) {
    if (hnRemover((SOCKET)fd)) return closesocket((SOCKET)fd) == 0 ? 0 : hnErro();
    return __real_close(fd);
}
int __real_read(int fd, void* b, unsigned int n);
int __wrap_read(int fd, void* b, unsigned int n) {
    if (hn_win_eh_socket(fd)) return (int)hn_win_recv(fd, b, n, 0);
    return __real_read(fd, b, n);
}
int __real_write(int fd, const void* b, unsigned int n);
int __wrap_write(int fd, const void* b, unsigned int n) {
    if (hn_win_eh_socket(fd)) return (int)hn_win_send(fd, b, n, 0);
    return __real_write(fd, b, n);
}
