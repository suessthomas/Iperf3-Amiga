/*
 * AmigaOS 68k layer for iperf3: bsdsocket.library, timer.device, start-up.
 *
 * bsdsocket.library descriptors belong to the task that opened the library,
 * so everything here runs in the one task of the program. That is why the
 * port is based on iperf 3.15, the last version without threads.
 */
#define AMIGA_IMPL
#include "amiga_compat.h"

#include <setjmp.h>
#include <stdarg.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <devices/timer.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/timer.h>
#include <proto/bsdsocket.h>
#include <sys/filio.h>

#define STACK_SIZE 65536
#define MAX_SOCK 64

const char ver_tag[] __attribute__((used)) =
    "$VER: iperf3 3.15.4 (" AMIGA_DATE ") AmigaOS port, " AMIGA_CPU;

struct Library *SocketBase;
struct Device *TimerBase;
const struct in6_addr ami_in6addr_any;

static struct timerequest timer_req;
static struct MsgPort *timer_port;
static int timer_open;
static unsigned char nonblock[MAX_SOCK];

/* ---- trace ------------------------------------------------------------
 *
 * "SetEnv IPERF3TRACE <file>" writes the first socket calls and one summary
 * line per second to a file, to find out what a TCP/IP stack does differently.
 */
static BPTR trace_fh;
static int trace_lines = 300;
static ULONG n_select, n_ready, n_send, n_recv, trace_sec;
static ULONG n_fail, n_nap, max_send;
static int last_err;

static void
trace(const char *fmt, ...)
{
    char buf[200];
    struct timeval tv;
    va_list ap;
    int n;

    if (!trace_fh || trace_lines <= 0)
	return;
    trace_lines--;
    ami_time(&tv);
    n = snprintf(buf, sizeof(buf), "%3ld.%06ld ", (long) tv.tv_sec % 1000, (long) tv.tv_usec);
    va_start(ap, fmt);
    vsnprintf(buf + n, sizeof(buf) - n, fmt, ap);
    va_end(ap);
    Write(trace_fh, buf, strlen(buf));
}

static void
trace_summary(void)
{
    struct timeval tv;

    if (!trace_fh)
	return;
    ami_time(&tv);
    if ((ULONG) tv.tv_sec == trace_sec)
	return;
    trace_sec = tv.tv_sec;
    if (trace_lines < 60)
	trace_lines = 60;	/* the summaries always get through */
    trace("== select %lu (ready at once %lu) send %lu (failed %lu, errno %d, longest %lu us) recv %lu naps %lu\n",
	  n_select, n_ready, n_send, n_fail, last_err, max_send, n_recv, n_nap);
    n_select = n_ready = n_send = n_recv = n_fail = n_nap = max_send = 0;
    last_err = 0;
}

static void
trace_open(void)
{
    char name[128];

    if (GetVar((APTR) "IPERF3TRACE", (APTR) name, sizeof(name), 0) > 0)
	trace_fh = Open((APTR) name, MODE_NEWFILE);
    trace("%s, task priority %d\n", ver_tag + 6, FindTask(NULL)->tc_Node.ln_Pri);
}

/* ---- Ctrl-C ---------------------------------------------------------- */

/* The signal handler of iperf3 (main.c) longjmps out and ends the test. */
static void
check_break(int interrupted)
{
    ULONG got = SetSignal(0, SIGBREAKF_CTRL_C);
    static int breaking;

    /* only once: raise() resets the handler, a second one would end the
     * program without the cleanup in main() */
    if (!breaking && (interrupted || (got & SIGBREAKF_CTRL_C))) {
	breaking = 1;
	raise(SIGINT);
    }
}

static long
sockret(long r)
{
    if (r < 0 && errno == EINTR)
	check_break(1);
    return r;
}

/* ---- giving the TCP/IP stack its time --------------------------------- */

/*
 * The network driver and the stack are tasks like this one. A UDP sender that
 * never sleeps, because it is faster than the card, takes the whole Amiga off
 * the network, so sleep for real now and then. TCP has its window for that and
 * would only lose speed.
 */
#define BUSY_MAX 20000		/* us without a sleep before a nap */
#define REAL_WAIT 3000		/* a WaitSelect() this long has slept */
#define NAP_BUSY 4000
#define NAP_FULL 5000		/* send buffers full; doubles up to ... */
#define NAP_FULL_MAX 40000

static struct timeval last_sleep;
static ULONG full_nap;		/* us to sleep because send() failed */
static int send_full;
static int udp_sent;		/* since the last ami_select() */
static int udp_sender;		/* a UDP socket that has sent is open */
static unsigned char dgram[MAX_SOCK];

static ULONG
us_since(const struct timeval *t0, const struct timeval *t1)
{
    long s = t1->tv_sec - t0->tv_sec;

    if (s < 0 || s > 1000)
	return 1000000000UL;
    return s * 1000000 + t1->tv_usec - t0->tv_usec;
}

static void
nap(ULONG us)
{
    timer_req.tr_node.io_Command = TR_ADDREQUEST;
    timer_req.tr_time.tv_secs = 0;
    timer_req.tr_time.tv_micro = us;
    DoIO((struct IORequest *) &timer_req);
    n_nap++;
}

/* ---- sockets --------------------------------------------------------- */

static void
note_blocking(int s)
{
    if (s >= 0 && s < MAX_SOCK)
	nonblock[s] = 0;
}

/* a descriptor beyond the fd_set would write over other memory */
static int
fits(int s)
{
    if (s < FD_SETSIZE)
	return s;
    CloseSocket(s);
    errno = EMFILE;
    return -1;
}

int
ami_socket(int domain, int type, int proto)
{
    int s = fits(socket(domain, type, proto));
    note_blocking(s);
    if (s >= 0 && s < MAX_SOCK)
	dgram[s] = type == SOCK_DGRAM;
    return sockret(s);
}

int
ami_bind(int s, const struct sockaddr *a, socklen_t len)
{
    return sockret(bind(s, (struct sockaddr *) a, len));
}

int
ami_listen(int s, int backlog)
{
    return sockret(listen(s, backlog > 5 ? 5 : backlog));
}

int
ami_accept(int s, struct sockaddr *a, socklen_t *len)
{
    int n = fits(accept(s, a, len));
    note_blocking(n);
    if (n >= 0 && n < MAX_SOCK)
	dgram[n] = 0;
    return sockret(n);
}

int
ami_connect(int s, const struct sockaddr *a, socklen_t len)
{
    return sockret(connect(s, (struct sockaddr *) a, len));
}

int
ami_getsockname(int s, struct sockaddr *a, socklen_t *len)
{
    return getsockname(s, a, len);
}

int
ami_getpeername(int s, struct sockaddr *a, socklen_t *len)
{
    return getpeername(s, a, len);
}

int
ami_getsockopt(int s, int level, int name, void *val, socklen_t *len)
{
    return getsockopt(s, level, name, val, len);
}

int
ami_setsockopt(int s, int level, int name, const void *val, socklen_t len)
{
    return setsockopt(s, level, name, (void *) val, len);
}

ssize_t
ami_recv(int s, void *buf, size_t len, int flags)
{
    return sockret(recv(s, buf, len, flags));
}

ssize_t
ami_recvfrom(int s, void *buf, size_t len, int flags, struct sockaddr *a, socklen_t *alen)
{
    return sockret(recvfrom(s, buf, len, flags, a, alen));
}

int
ami_select(int n, fd_set *r, fd_set *w, fd_set *e, struct timeval *tv)
{
    /*
     * No signal mask: Ctrl-C is the break signal of the library already, and
     * the two must not overlap (WaitSelect() autodoc). It returns EINTR.
     */
    ULONG r0 = r ? r->__fds_bits[0] : 0, w0 = w ? w->__fds_bits[0] : 0;
    struct timeval t0, t1;
    int rc, err, timed = udp_sender || send_full || trace_fh;

    if (timed)			/* the CIA is slow, plain TCP needs no times */
	ami_time(&t0);
    if (send_full) {
	full_nap = full_nap ? full_nap * 2 : NAP_FULL;
	if (full_nap > NAP_FULL_MAX)
	    full_nap = NAP_FULL_MAX;
	send_full = 0;
	nap(full_nap);
	ami_time(&t0);
	last_sleep = t0;
    } else if (udp_sent && us_since(&last_sleep, &t0) > BUSY_MAX) {
	nap(NAP_BUSY);
	ami_time(&t0);
	last_sleep = t0;
    }
    udp_sent = 0;
    rc = WaitSelect(n, (APTR) r, (APTR) w, (APTR) e, (APTR) tv, NULL);
    err = errno;
    if (timed) {
	ami_time(&t1);
	if (us_since(&t0, &t1) >= REAL_WAIT)
	    last_sleep = t1;
    }
    if (trace_fh) {
	n_select++;
	if (us_since(&t0, &t1) < 1000)
	    n_ready++;
	trace("select n=%d r=%lx w=%lx t=%ld.%06ld -> %d r=%lx w=%lx errno=%d\n", n, r0, w0,
	      tv ? (long) tv->tv_sec : -1L, tv ? (long) tv->tv_usec : 0L, rc,
	      r ? r->__fds_bits[0] : 0, w ? w->__fds_bits[0] : 0, rc < 0 ? err : 0);
	trace_summary();
    }
    errno = err;
    return sockret(rc);
}

/* only used for "wait until connected" */
int
ami_poll(struct ami_pollfd *p, unsigned n, int ms)
{
    fd_set w, e;
    struct timeval tv;
    int r;

    if (n != 1) {
	errno = EINVAL;
	return -1;
    }
    FD_ZERO(&w);
    FD_ZERO(&e);
    FD_SET(p->fd, &w);
    FD_SET(p->fd, &e);
    tv.tv_sec = ms / 1000;
    tv.tv_usec = (ms % 1000) * 1000;
    r = ami_select(p->fd + 1, NULL, &w, &e, ms < 0 ? NULL : &tv);
    if (r > 0) {
	p->revents = p->events;
	r = 1;
    }
    return r;
}

int
ami_fcntl(int s, int cmd, ...)
{
    if (s < 0 || s >= MAX_SOCK) {
	errno = EBADF;
	return -1;
    }
    if (cmd == F_GETFL)
	return nonblock[s] ? O_NONBLOCK : 0;
    if (cmd == F_SETFL) {
	va_list ap;
	LONG on;

	va_start(ap, cmd);
	on = (va_arg(ap, int) & O_NONBLOCK) ? 1 : 0;
	va_end(ap);
	if (IoctlSocket(s, FIONBIO, (APTR) &on) < 0)
	    return -1;
	trace("nonblocking %d = %ld\n", s, on);
	nonblock[s] = on;
	return 0;
    }
    errno = EINVAL;
    return -1;
}

int
ami_is_nonblocking(int s)
{
    return s >= 0 && s < MAX_SOCK && nonblock[s];
}

ssize_t
ami_read(int fd, void *buf, size_t len)
{
    long r;
    int err;

    if (fd >= AMI_FILE)
	return read(fd - AMI_FILE, buf, len);
    r = recv(fd, buf, len, 0);
    err = errno;
    n_recv++;
    trace("recv %d -> %ld errno=%d\n", fd, r, r < 0 ? err : 0);
    errno = err;
    return sockret(r);
}

ssize_t
ami_write(int fd, const void *buf, size_t len)
{
    struct timeval t0, t1;
    ULONG us;
    long r;
    int err;

    if (fd >= AMI_FILE)
	return write(fd - AMI_FILE, buf, len);
    if (trace_fh)
	ami_time(&t0);
    r = send(fd, (APTR) buf, len, 0);
    err = errno;
    if (fd >= 0 && fd < MAX_SOCK && dgram[fd])
	udp_sent = udp_sender = 1;
    if (r >= 0)
	full_nap = 0;
    else if (err == ENOBUFS)
	send_full = 1;
    if (trace_fh) {
	ami_time(&t1);
	us = us_since(&t0, &t1);
	n_send++;
	if (us > max_send)
	    max_send = us;
	if (r < 0) {
	    n_fail++;
	    last_err = err;
	}
	trace("send %d -> %ld errno=%d %lu us\n", fd, r, r < 0 ? err : 0, us);
    }
    errno = err;
    return sockret(r);
}

int
ami_open(const char *name, int flags, ...)
{
    int fd = open(name, flags, 0666);
    return fd < 0 ? fd : fd + AMI_FILE;
}

int
ami_close(int fd)
{
    if (fd >= AMI_FILE)
	return close(fd - AMI_FILE);
    if (fd < 0) {
	errno = EBADF;
	return -1;
    }
    note_blocking(fd);
    if (fd < MAX_SOCK && dgram[fd])
	udp_sent = udp_sender = 0;
    return CloseSocket(fd);
}

/* ---- names and addresses (IPv4) -------------------------------------- */

static int
parse_ip4(const char *s, uint32_t *out)
{
    uint32_t addr = 0;
    int i;

    for (i = 0; i < 4; i++) {
	unsigned v = 0, digits = 0;
	while (*s >= '0' && *s <= '9') {
	    v = v * 10 + (*s++ - '0');
	    if (++digits > 3 || v > 255)
		return 0;
	}
	if (!digits || *s != (i < 3 ? '.' : '\0'))
	    return 0;
	s++;
	addr = (addr << 8) | v;
    }
    *out = htonl(addr);
    return 1;
}

int
ami_getaddrinfo(const char *node, const char *service, const struct addrinfo *h, struct addrinfo **res)
{
    struct { struct addrinfo ai; struct sockaddr_in sin; } *p;
    uint32_t addr;

    *res = NULL;
    if (h && h->ai_family != AF_UNSPEC && h->ai_family != AF_INET)
	return EAI_FAMILY;
    if (!node)
	addr = htonl(h && (h->ai_flags & AI_PASSIVE) ? 0x00000000UL : 0x7f000001UL);
    else if (!parse_ip4(node, &addr)) {
	struct hostent *he = gethostbyname((APTR) node);
	if (!he || he->h_addrtype != AF_INET || !he->h_addr_list[0]) {
	    check_break(0);
	    return EAI_NONAME;
	}
	memcpy(&addr, he->h_addr_list[0], 4);
    }
    if (!(p = calloc(1, sizeof(*p))))
	return EAI_MEMORY;
    p->sin.sin_len = sizeof(p->sin);
    p->sin.sin_family = AF_INET;
    p->sin.sin_port = htons(service ? atoi(service) : 0);
    p->sin.sin_addr.s_addr = addr;
    p->ai.ai_family = AF_INET;
    p->ai.ai_socktype = h ? h->ai_socktype : 0;
    p->ai.ai_addrlen = sizeof(p->sin);
    p->ai.ai_addr = (struct sockaddr *) &p->sin;
    *res = &p->ai;
    return 0;
}

void
ami_freeaddrinfo(struct addrinfo *ai)
{
    free(ai);
}

const char *
ami_gai_strerror(int e)
{
    switch (e) {
	case EAI_FAMILY: return "address family not supported (this port is IPv4 only)";
	case EAI_NONAME: return "host name unknown";
	case EAI_MEMORY: return "out of memory";
	default:	 return "name lookup failed";
    }
}

const char *
ami_inet_ntop(int af, const void *src, char *dst, socklen_t size)
{
    const unsigned char *b = src;

    if (af != AF_INET) {
	errno = EAFNOSUPPORT;
	return NULL;
    }
    snprintf(dst, size, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
    return dst;
}

int
ami_inet_pton(int af, const char *src, void *dst)
{
    return af == AF_INET ? parse_ip4(src, dst) : 0;
}

/* ---- time and system ------------------------------------------------- */

/*
 * GetSysTime() only advances with the vertical blank (20 ms), so count the
 * E clock (about 1.4 us) from the system time at the first call.
 */
int
ami_time(struct timeval *tv)
{
    static struct EClockVal last;
    static uint32_t freq, frac, ticks, secs;
    struct EClockVal ev;
    uint32_t d, usec;

    d = ReadEClock(&ev);
    if (!freq) {
	struct timeval now;

	GetSysTime((APTR) &now);
	freq = d;
	/* microseconds per tick - 1, as 13 bit fraction (0.41 or 0.40) */
	frac = ((1000000UL - freq) << 12) / (freq >> 1);
	secs = now.tv_sec;
	last = ev;
    }
    d = ev.ev_lo - last.ev_lo;
    if (d > 0xf0000000UL || ev.ev_hi - last.ev_hi > (ev.ev_lo < last.ev_lo)) {
	/* over an hour since the last call */
	uint64_t t = (((uint64_t) ev.ev_hi << 32) | ev.ev_lo)
		   - (((uint64_t) last.ev_hi << 32) | last.ev_lo) + ticks;
	secs += t / freq;
	ticks = t % freq;
    } else {
	ticks += d;
	if (ticks >= freq) {
	    secs += ticks / freq;
	    ticks %= freq;
	}
    }
    last = ev;
    usec = ticks + ((ticks * frac) >> 13);
    tv->tv_sec = secs;
    tv->tv_usec = usec > 999999 ? 999999 : usec;
    return 0;
}

/* exec keeps no CPU time per task, so iperf3 reports 0 % CPU load */
int
ami_getrusage(int who, struct ami_rusage *r)
{
    memset(r, 0, sizeof(*r));
    return 0;
}

clock_t
ami_clock(void)
{
    return 0;
}

int
ami_uname(struct ami_utsname *u)
{
    UWORD f = SysBase->AttnFlags;

    memset(u, 0, sizeof(*u));
    strcpy(u->sysname, "AmigaOS");
    if (gethostname(u->nodename, sizeof(u->nodename) - 1) < 0 || !u->nodename[0])
	strcpy(u->nodename, "amiga");
    snprintf(u->release, sizeof(u->release), "exec %d.%d",
	     SysBase->LibNode.lib_Version, SysBase->SoftVer);
    snprintf(u->version, sizeof(u->version), "bsdsocket %d.%d",
	     SocketBase->lib_Version, SocketBase->lib_Revision);
    strcpy(u->machine, (f & 0x80) ? "68060" : (f & AFF_68040) ? "68040" :
	   (f & AFF_68030) ? "68030" : (f & AFF_68020) ? "68020" :
	   (f & AFF_68010) ? "68010" : "68000");
    return 0;
}

int
ami_daemon(int nochdir, int noclose)
{
    errno = ENOSYS;		/* use "Run >NIL: iperf3 -s" */
    return -1;
}

int
ami_kill(int pid, int sig)
{
    errno = ESRCH;
    return -1;
}

/* Test payload and cookies, not for cryptography (xorshift32) */
void
ami_random(void *out, size_t len)
{
    static uint32_t x;
    unsigned char *p = out;

    if (!x) {
	struct EClockVal ev;
	struct timeval tv;
	ReadEClock(&ev);
	ami_time(&tv);
	x = ev.ev_lo ^ (tv.tv_sec << 12) ^ tv.tv_usec ^ (uint32_t) FindTask(NULL);
	if (!x)
	    x = 1;
    }
    while (len) {
	size_t n = len < 4 ? len : 4;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	memcpy(p, &x, n);
	p += n;
	len -= n;
    }
}

/* ---- start-up -------------------------------------------------------- */

int iperf_main(int argc, char **argv);

static struct StackSwapStruct sss;
static jmp_buf exit_buf;
static int g_argc, g_rc;
static char **g_argv;

/* leaves the program on the original stack, see on_new_stack() */
void
ami_exit(int rc)
{
    g_rc = rc;
    longjmp(exit_buf, 1);
}

static void __attribute__((noinline))
run_main(void)
{
    if (!setjmp(exit_buf))
	g_rc = iperf_main(g_argc, g_argv);
}

/* only globals in here: the stack changes under this function */
static void __attribute__((noinline))
on_new_stack(void)
{
    StackSwap(&sss);
    run_main();
    StackSwap(&sss);
}

static int
open_all(void)
{
    struct TagItem tags[4];

    if (!(timer_port = CreateMsgPort()))
	return 0;
    timer_req.tr_node.io_Message.mn_ReplyPort = timer_port;
    if (OpenDevice((APTR) "timer.device", UNIT_MICROHZ, (struct IORequest *) &timer_req, 0)) {
	fprintf(stderr, "iperf3: no timer.device\n");
	return 0;
    }
    timer_open = 1;
    TimerBase = timer_req.tr_node.io_Device;
    if (!(SocketBase = OpenLibrary((APTR) "bsdsocket.library", 4))) {
	fprintf(stderr, "iperf3: cannot open bsdsocket.library V4, is the TCP/IP stack running?\n");
	return 0;
    }
    /* tag array instead of the varargs stub: no stub code to trip over */
    tags[0].ti_Tag = SBTM_SETVAL(SBTC_ERRNOPTR(sizeof(errno)));
    tags[0].ti_Data = (ULONG) &errno;
    tags[1].ti_Tag = SBTM_SETVAL(SBTC_BREAKMASK);
    tags[1].ti_Data = SIGBREAKF_CTRL_C;
    tags[2].ti_Tag = SBTM_SETVAL(SBTC_LOGTAGPTR);
    tags[2].ti_Data = (ULONG) "iperf3";
    tags[3].ti_Tag = TAG_END;
    if (SocketBaseTagList(tags)) {
	fprintf(stderr, "iperf3: cannot set up bsdsocket.library\n");
	return 0;
    }
    trace_open();
    return 1;
}

int
main(int argc, char **argv)
{
    APTR stack;

    g_argc = argc;
    g_argv = argv;
    g_rc = 20;
    if (open_all()) {
	if ((stack = AllocMem(STACK_SIZE, MEMF_PUBLIC))) {
	    sss.stk_Lower = stack;
	    sss.stk_Upper = (ULONG) stack + STACK_SIZE;
	    sss.stk_Pointer = (APTR) sss.stk_Upper;
	    on_new_stack();
	    FreeMem(stack, STACK_SIZE);
	} else
	    fprintf(stderr, "iperf3: out of memory\n");
    }
    fflush(stdout);
    if (trace_fh)
	Close(trace_fh);
    if (SocketBase)
	CloseLibrary(SocketBase);	/* also closes open sockets */
    if (timer_open)
	CloseDevice((struct IORequest *) &timer_req);
    if (timer_port)
	DeleteMsgPort(timer_port);
    return g_rc == 1 ? 10 : g_rc;	/* RETURN_ERROR, so scripts can use IF ERROR */
}
