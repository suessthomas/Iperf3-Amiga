/*
 * AmigaOS 68k layer for iperf3: force-included (-include) into every iperf3
 * source file. Socket calls go straight to bsdsocket.library (Roadshow,
 * AmiTCP, Miami, UAE emulation), see amiga_net.c.
 */
#ifndef AMIGA_COMPAT_H
#define AMIGA_COMPAT_H

#define __NO_NET_API 1	/* no libc style socket prototypes from the NDK */

#include <stdint.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <getopt.h>
#include <sys/types.h>
#include <sys/time.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/param.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <netdb.h>

#ifndef INET6_ADDRSTRLEN
#define INET6_ADDRSTRLEN 46
#endif
#ifndef IN6_IS_ADDR_LINKLOCAL
#define IN6_IS_ADDR_LINKLOCAL(a) ((a)->s6_addr[0] == 0xfe && ((a)->s6_addr[1] & 0xc0) == 0x80)
#endif

/* big endian; portable_endian.h does not know the Amiga */
#define PORTABLE_ENDIAN_H__
#define htobe64(x) (x)
#define be64toh(x) (x)

#ifndef IPPROTO_IPV6
#define IPPROTO_IPV6 41
#endif

struct ami_storage {		/* large enough for sockaddr_in and _in6 */
    union { struct sockaddr sa; struct sockaddr_in in4; struct sockaddr_in6 in6; char pad[128]; } u;
};

struct ami_pollfd { int fd; short events, revents; };
struct ami_rusage { struct timeval ru_utime, ru_stime; };
struct ami_utsname { char sysname[32], nodename[128], release[32], version[32], machine[32]; };

extern const struct in6_addr ami_in6addr_any;

int  ami_socket(int, int, int);
int  ami_bind(int, const struct sockaddr *, socklen_t);
int  ami_listen(int, int);
int  ami_accept(int, struct sockaddr *, socklen_t *);
int  ami_connect(int, const struct sockaddr *, socklen_t);
int  ami_getsockname(int, struct sockaddr *, socklen_t *);
int  ami_getpeername(int, struct sockaddr *, socklen_t *);
int  ami_getsockopt(int, int, int, void *, socklen_t *);
int  ami_setsockopt(int, int, int, const void *, socklen_t);
ssize_t ami_recv(int, void *, size_t, int);
ssize_t ami_recvfrom(int, void *, size_t, int, struct sockaddr *, socklen_t *);
int  ami_select(int, fd_set *, fd_set *, fd_set *, struct timeval *);
int  ami_poll(struct ami_pollfd *, unsigned, int);
int  ami_fcntl(int, int, ...);
int  ami_is_nonblocking(int);

/* sockets are bsdsocket descriptors, files are libc descriptors + AMI_FILE */
#define AMI_FILE 1000
ssize_t ami_read(int, void *, size_t);
ssize_t ami_write(int, const void *, size_t);
int  ami_open(const char *, int, ...);
int  ami_close(int);

int  ami_getaddrinfo(const char *, const char *, const struct addrinfo *, struct addrinfo **);
void ami_freeaddrinfo(struct addrinfo *);
const char *ami_gai_strerror(int);
const char *ami_inet_ntop(int, const void *, char *, socklen_t);
int  ami_inet_pton(int, const char *, void *);

int  ami_time(struct timeval *);
int  ami_getrusage(int, struct ami_rusage *);
clock_t ami_clock(void);
int  ami_uname(struct ami_utsname *);
int  ami_daemon(int, int);
int  ami_kill(int, int);
void ami_random(void *, size_t);
void ami_exit(int) __attribute__((noreturn));

#ifndef AMIGA_IMPL

/* these headers do not exist or do not fit; keep the sources from using them */
#define _SYS_RESOURCE_H_
#define _SYS_UTSNAME_H
#define _SYS_UTSNAME_H_

/*
 * Object-like macros on purpose: struct members with the same names
 * (sp->socket, protocol->accept) are renamed consistently.
 */
#define sockaddr_storage ami_storage
#define pollfd		ami_pollfd
#define rusage		ami_rusage
#define utsname		ami_utsname
#define in6addr_any	ami_in6addr_any
#define socket		ami_socket
#define bind		ami_bind
#define listen		ami_listen
#define accept		ami_accept
#define connect		ami_connect
#define getsockname	ami_getsockname
#define getpeername	ami_getpeername
#define getsockopt	ami_getsockopt
#define setsockopt	ami_setsockopt
#define recv		ami_recv
#define recvfrom	ami_recvfrom
#define select		ami_select
#define poll		ami_poll
#define fcntl		ami_fcntl
#define read		ami_read
#define write		ami_write
#define open		ami_open
#define close		ami_close
#define getaddrinfo	ami_getaddrinfo
#define freeaddrinfo	ami_freeaddrinfo
#define gai_strerror	ami_gai_strerror
#define inet_ntop	ami_inet_ntop
#define inet_pton	ami_inet_pton
#define getrusage	ami_getrusage
#define clock		ami_clock
#define uname		ami_uname
#define daemon		ami_daemon
#define kill		ami_kill
#define exit		ami_exit

#ifndef POLLOUT
#define POLLOUT 4
#endif
#ifndef RUSAGE_SELF
#define RUSAGE_SELF 0
#endif

#endif /* AMIGA_IMPL */
/* shortest interval of the send pacing in us, see iperf_create_send_timers() */
#define AMIGA_MIN_PACING 10000
/* most datagrams per stream and round of the main loop, see iperf_recv() */
#define AMIGA_UDP_BATCH 16

#endif
