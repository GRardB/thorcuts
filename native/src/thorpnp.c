/* struct ucred and accept4 need it. */
#define _GNU_SOURCE
#include "thorpnp.h"

#include <errno.h>
#include <poll.h>
#include <stddef.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define FRONT_SOCKET "thorpnp.front"
#define CLAIM_SOCKET "thorcuts.pad"

/* How long a flush waits for room. hotseatd pauses for about this long when it sets a
   controller's lights; dropping a button's release would leave it stuck in the game. */
#define SEND_WAIT_MS 1000

static socklen_t name_to(struct sockaddr_un *a, const char *name) {
    size_t n = strlen(name);
    memset(a, 0, sizeof *a);
    a->sun_family = AF_UNIX;
    memcpy(a->sun_path + 1, name, n);
    return (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1 + n);
}

int tc_front_connect(void) {
    struct sockaddr_un a;
    socklen_t len = name_to(&a, FRONT_SOCKET);
    int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    struct ucred c;
    socklen_t clen = sizeof c;
    if (connect(fd, (struct sockaddr *)&a, len) != 0 ||
        getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &c, &clen) != 0 || c.uid != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

int tc_front_claim(void) {
    struct sockaddr_un a;
    socklen_t len = name_to(&a, CLAIM_SOCKET);
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    /* Listening is what lets hotseatd see it, by connecting. Nobody is ever accepted. */
    if (bind(fd, (struct sockaddr *)&a, len) != 0 || listen(fd, 16) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

tc_front_msg tc_front_read(int fd, int *pad_fd) {
    char what = 0;
    union { struct cmsghdr align; char buf[CMSG_SPACE(sizeof(int))]; } c;
    struct iovec io = {.iov_base = &what, .iov_len = 1};
    struct msghdr m = {.msg_iov = &io, .msg_iovlen = 1,
                       .msg_control = c.buf, .msg_controllen = sizeof c.buf};
    ssize_t n = recvmsg(fd, &m, MSG_DONTWAIT | MSG_CMSG_CLOEXEC);
    if (n < 0 && (errno == EAGAIN || errno == EINTR)) return TC_FRONT_NOTHING;
    if (n <= 0) return TC_FRONT_GONE;
    if (what == 'B') return TC_FRONT_BYE;
    struct cmsghdr *h = CMSG_FIRSTHDR(&m);
    if (what == 'D' && h && h->cmsg_level == SOL_SOCKET && h->cmsg_type == SCM_RIGHTS) {
        memcpy(pad_fd, CMSG_DATA(h), sizeof *pad_fd);
        return TC_FRONT_PAD;
    }
    return TC_FRONT_NOTHING;
}

static struct input_event g_out[TC_FRONT_MAX];
static size_t g_out_n = 0;

static int send_out(int fd) {
    size_t bytes = g_out_n * sizeof g_out[0];
    g_out_n = 0;
    if (bytes == 0) return 0;
    for (;;) {
        if (send(fd, g_out, bytes, MSG_NOSIGNAL | MSG_DONTWAIT) == (ssize_t)bytes) return 0;
        if (errno == EINTR) continue;
        if (errno != EAGAIN) return -1;
        struct pollfd p = {.fd = fd, .events = POLLOUT};
        if (poll(&p, 1, SEND_WAIT_MS) <= 0) return -1;
    }
}

static void put(uint16_t type, uint16_t code, int32_t value) {
    struct input_event *e = &g_out[g_out_n++];
    memset(e, 0, sizeof *e);
    e->type = type;
    e->code = code;
    e->value = value;
}

int tc_front_emit(int fd, uint16_t type, uint16_t code, int32_t value) {
    int rc = g_out_n == TC_FRONT_MAX ? send_out(fd) : 0;
    put(type, code, value);
    return rc;
}

int tc_front_flush(int fd) {
    int rc = g_out_n == TC_FRONT_MAX ? send_out(fd) : 0;
    put(EV_SYN, SYN_REPORT, 0);
    return send_out(fd) == 0 ? rc : -1;
}
