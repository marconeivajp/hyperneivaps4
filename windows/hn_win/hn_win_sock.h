// Rede POSIX sobre o Winsock. Os cabeçalhos de windows/include (sys/socket.h, netinet/in.h, arpa/inet.h,
// netdb.h, poll.h...) incluem este. O app guarda o socket num int, fecha com close() e usa errno:
// as funções hn_win_* registram os sockets, traduzem o erro do Winsock para errno e o tempo limite
// (struct timeval) para milissegundos. close/read/write de socket passam por --wrap (plat_win_rede.c).
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <errno.h>
#include <stdint.h>
// macros do windows.h que colidem com nomes do app
#undef ERROR
#undef DELETE
#undef IN
#undef OUT
#undef OPTIONAL
#undef interface
#undef small
#undef near
#undef far
#undef ABSOLUTE
#undef RELATIVE
#undef TRANSPARENT
#undef OPAQUE
#undef CreateDirectory
#undef DeleteFile
#undef CopyFile
#undef MoveFile
#undef GetObject
#undef LoadImage
#undef DrawText
#undef PlaySound
#undef Yield

#ifdef __cplusplus
extern "C" {
#endif

typedef uint32_t in_addr_t;
typedef uint16_t in_port_t;
typedef unsigned short sa_family_t_hn;
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
#ifndef MSG_DONTWAIT
#define MSG_DONTWAIT 0
#endif
#ifndef SO_NOSIGPIPE
#define SO_NOSIGPIPE 0
#endif
#ifndef SHUT_RD
#define SHUT_RD SD_RECEIVE
#define SHUT_WR SD_SEND
#define SHUT_RDWR SD_BOTH
#endif
#ifndef SO_REUSEPORT
#define SO_REUSEPORT SO_REUSEADDR
#endif
#ifndef TCP_KEEPIDLE
#define TCP_KEEPIDLE 3
#endif
#ifndef TCP_KEEPINTVL
#define TCP_KEEPINTVL 17
#endif
#ifndef TCP_KEEPCNT
#define TCP_KEEPCNT 16
#endif

int hn_win_socket(int dominio, int tipo, int protocolo);
int hn_win_accept(int s, struct sockaddr* a, socklen_t* n);
int hn_win_connect(int s, const struct sockaddr* a, socklen_t n);
int hn_win_bind(int s, const struct sockaddr* a, socklen_t n);
int hn_win_listen(int s, int n);
ssize_t hn_win_send(int s, const void* b, size_t n, int f);
ssize_t hn_win_recv(int s, void* b, size_t n, int f);
ssize_t hn_win_sendto(int s, const void* b, size_t n, int f, const struct sockaddr* a, socklen_t an);
ssize_t hn_win_recvfrom(int s, void* b, size_t n, int f, struct sockaddr* a, socklen_t* an);
int hn_win_setsockopt(int s, int nivel, int nome, const void* v, socklen_t n);
int hn_win_getsockopt(int s, int nivel, int nome, void* v, socklen_t* n);
int hn_win_select(int n, fd_set* r, fd_set* w, fd_set* e, struct timeval* t);
int hn_win_poll(struct pollfd* f, unsigned long n, int ms);
int hn_win_shutdown(int s, int como);
int hn_win_getsockname(int s, struct sockaddr* a, socklen_t* n);
int hn_win_getpeername(int s, struct sockaddr* a, socklen_t* n);
int ioctl(int fd, unsigned long pedido, ...);
int hn_win_eh_socket(int fd);
#define socket hn_win_socket
#define accept hn_win_accept
#define connect hn_win_connect
#define bind hn_win_bind
#define listen hn_win_listen
#define send hn_win_send
#define recv hn_win_recv
#define sendto hn_win_sendto
#define recvfrom hn_win_recvfrom
#define setsockopt hn_win_setsockopt
#define getsockopt hn_win_getsockopt
#define select hn_win_select
#define poll hn_win_poll
#define shutdown hn_win_shutdown
#define getsockname hn_win_getsockname
#define getpeername hn_win_getpeername

#ifdef __cplusplus
}
#endif
