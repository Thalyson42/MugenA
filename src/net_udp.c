/* UDP transport for LAN matches ("Create LAN Match" / "Join by IP"). POSIX sockets (Linux, Android). */
#include "netplay.h"
#include "net_lobby.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

struct NpUdp {
    int fd;
    struct sockaddr_in peer;
    int have_peer;
    /* One reply-only endpoint for a rejected join at full capacity. */
    struct sockaddr_in guests[RB_MAX_PLAYERS+1];
    int host;
};

static int Udp_Send(void *user, const void *data, int len)
{
    NpUdp *u = (NpUdp *)user;
    ssize_t n;

    if (!u->have_peer) return -1;
    n = sendto(u->fd, data, (size_t)len, 0, (const struct sockaddr *)&u->peer, sizeof(u->peer));
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == ECONNREFUSED)) return 0;  /* UDP may drop */
    return n < 0 ? -1 : 0;
}

static int Udp_Recv(void *user, void *buf, int max)
{
    NpUdp *u = (NpUdp *)user;
    struct sockaddr_in from;
    socklen_t fl = sizeof(from);
    ssize_t n;

    for (;;) {
        n = recvfrom(u->fd, buf, (size_t)max, 0, (struct sockaddr *)&from, &fl);
        if (n < 0) return (errno == EAGAIN || errno == EWOULDBLOCK || errno == ECONNREFUSED) ? 0 : -1;
        if (!u->have_peer) {
            /* the host adopts the first sender that speaks our protocol and ignores everybody else */
            const uint8_t *b = (const uint8_t *)buf;
            if (u->host && (n == 14 || n == 15) && b[0] == 'M' && b[1] == 'A' && b[3] == 1) {
                u->peer = from;
                u->have_peer = 1;
            } else {
                continue;
            }
        } else if (from.sin_addr.s_addr != u->peer.sin_addr.s_addr || from.sin_port != u->peer.sin_port) {
            continue;
        }
        return (int)n;
    }
}

static int SendSeat(void *user, int seat, const void *data, int len)
{
    NpUdp *u = user;
    struct sockaddr_in *a = &u->guests[seat];
    return a->sin_port && sendto(u->fd, data, len, 0, (struct sockaddr *)a, sizeof(*a)) >= 0 ? 0 : -1;
}

static int ReceiveSeat(void *user, int *seat, void *buf, int max)
{
    NpUdp *u = user;
    for (int i = 0; i < 32; ++i) {
        struct sockaddr_in from;
        socklen_t len = sizeof(from);
        int n = recvfrom(u->fd, buf, max, 0, (struct sockaddr *)&from, &len);
        if (n < 0) return 0;
        int vacant = 0;
        for (int j = 1; j < RB_MAX_PLAYERS; ++j) {
            struct sockaddr_in *a = &u->guests[j];
            if (!a->sin_port && !vacant) vacant = j;
            if (a->sin_port == from.sin_port && a->sin_addr.s_addr == from.sin_addr.s_addr) {
                *seat = j;
                return n;
            }
        }
        const uint8_t *b = buf;
        if (!vacant && n == LOBBY_REQUEST_BYTES && b[1] == 'L') vacant = RB_MAX_PLAYERS;
        if (vacant && ((n == 15 && b[1] == 'A') || (n == LOBBY_REQUEST_BYTES && b[1] == 'L')) &&
            b[0] == 'M' && b[2] == NP_PROTO_VERSION && b[3] == 1) {
            u->guests[vacant] = from;
            *seat = vacant;
            return n;
        }
    }
    return 0;
}

static void ForgetSeat(void *user, int seat)
{
    ((NpUdp *)user)->guests[seat] = (struct sockaddr_in){0};
}

NpRoutes NpUdp_Routes(void)
{
    return (NpRoutes){ SendSeat, ReceiveSeat, ForgetSeat };
}

static int Open(NpUdp **out, uint16_t port, int host, NpTransport *tr)
{
    NpUdp *u = (NpUdp *)calloc(1, sizeof(*u));
    struct sockaddr_in a;

    if (!u) return -1;
    u->host = host;
    u->fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (u->fd < 0) { free(u); return -1; }
    fcntl(u->fd, F_SETFL, fcntl(u->fd, F_GETFL, 0) | O_NONBLOCK);
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(host ? port : 0);
    if (bind(u->fd, (struct sockaddr *)&a, sizeof(a)) < 0) { close(u->fd); free(u); return -1; }
    tr->user = u;
    tr->send = Udp_Send;
    tr->recv = Udp_Recv;
    tr->connection_type = NULL;
    *out = u;
    return 0;
}

/* Android API 24+. Pick a local Wi-Fi/hotspot or wired interface.
 * Do not advertise a mobile data or VPN address as the LAN game host. */
int NpUdp_LocalIPv4(char address[16])
{
    struct ifaddrs *list = NULL;
    int best = 0;
    address[0] = 0;
    if (getifaddrs(&list) != 0) return 0;
    for (struct ifaddrs *it = list; it; it = it->ifa_next) {
        if (!it->ifa_addr || it->ifa_addr->sa_family != AF_INET ||
            !(it->ifa_flags & IFF_UP) || (it->ifa_flags & IFF_LOOPBACK)) continue;
        const char *name = it->ifa_name;
        int rank = !strncmp(name, "ap", 2) || !strncmp(name, "swlan", 5) ? 3 :
                   !strncmp(name, "wl", 2) ? 2 :
                   !strncmp(name, "eth", 3) || !strncmp(name, "en", 2) ? 1 : 0;
        if (rank <= best) continue;
        struct sockaddr_in *a = (struct sockaddr_in *)it->ifa_addr;
        if (inet_ntop(AF_INET, &a->sin_addr, address, 16)) best = rank;
    }
    freeifaddrs(list);
    return best != 0;
}

int NpUdp_ParseIPv4(const char *address, uint8_t octets[4])
{
    struct in_addr ip;
    if (inet_pton(AF_INET, address, &ip) != 1) return 0;
    memcpy(octets, &ip, 4);
    return 1;
}

int NpUdp_Host(NpUdp **out, uint16_t port, NpTransport *tr)
{
    return Open(out, port, 1, tr);
}

int NpUdp_Join(NpUdp **out, const char *ip, uint16_t port, NpTransport *tr)
{
    struct sockaddr_in peer;

    memset(&peer, 0, sizeof(peer));
    peer.sin_family = AF_INET;
    peer.sin_port = htons(port);
    if (inet_pton(AF_INET, ip, &peer.sin_addr) != 1) return -2;    /* not a valid IPv4 address */
    if (Open(out, 0, 0, tr) != 0) return -1;
    (*out)->peer = peer;
    (*out)->have_peer = 1;
    return 0;
}

uint16_t NpUdp_LocalPort(const NpUdp *u)
{
    struct sockaddr_in a;
    socklen_t l = sizeof(a);
    if (getsockname(u->fd, (struct sockaddr *)&a, &l) < 0) return 0;
    return ntohs(a.sin_port);
}

void NpUdp_Close(NpUdp *u)
{
    if (u) { close(u->fd); free(u); }
}
