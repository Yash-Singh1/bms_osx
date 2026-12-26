#include "net.h"
#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <string.h>

enum { FIRST_SOCKET = 0x5000, SOCKET_COUNT = 4 };

static struct Socket {
    int                handle;
    struct sockaddr_in local;
} sockets[SOCKET_COUNT];

static struct Socket* channel(int fd) {
    const unsigned i = (unsigned)fd - FIRST_SOCKET;
    return i < SOCKET_COUNT && sockets[i].handle ? sockets + i : NULL;
}

static int fail(int code)                                                                                        {
    errno = code;
    return -1;
}

int        socket(int family, int type, int protocol)                                                            {
    if(family != AF_INET || type != SOCK_DGRAM || (protocol && protocol != IPPROTO_UDP)) {
        return fail(EAFNOSUPPORT);
    }
    for(int i = 0; i < SOCKET_COUNT; ++i) {
        if(!sockets[i].handle) {
            sockets[i] = (struct Socket){.handle = -1};
            return FIRST_SOCKET + i;
        }
    }
    return fail(EMFILE);
}

int        bind(int fd, const struct sockaddr* address, socklen_t size)                                          {
    struct Socket* s = channel(fd);
    if(!s || s->handle > 0 || !address || size < sizeof(s->local) || address->sa_family != AF_INET) {
        return fail(EINVAL);
    }
    memcpy(&s->local, address, sizeof(s->local));
    int handle = bms_udp_open(ntohs(s->local.sin_port));
    if(handle <= 0) {
        return fail(EADDRINUSE);
    }
    s->handle = handle;
    return 0;
}

int     bms_socket_close(int fd)                             {
    struct Socket* s = channel(fd);
    if(!s) {
        return fail(EBADF);
    }
    if(s->handle > 0) {
        bms_udp_close(s->handle);
    }
    s->handle = 0;
    return 0;
}

int        getsockname(int fd, struct sockaddr* address, socklen_t* size)                                        {
    const struct Socket* s = channel(fd);
    if(!s || !address || !size || *size < sizeof(s->local)) {
        return fail(EINVAL);
    }
    memcpy(address, &s->local, sizeof(s->local));
    *size = sizeof(s->local);
    return 0;
}

int        setsockopt(int fd, int level, int name, const void* value, socklen_t size)                            {
    return channel(fd) && level == SOL_SOCKET && (name == SO_BROADCAST || name == SO_REUSEADDR || name == SO_SNDBUF || name == SO_RCVBUF) ? 0 : fail(ENOTSUP);
}

ssize_t    sendto(int fd, const void* data, size_t size, int flags, const struct sockaddr* to, socklen_t length) {
    const struct Socket*      s    = channel(fd);
    const struct sockaddr_in* peer = (const struct sockaddr_in*)to;
    if(!s || s->handle <= 0 || !peer || length < sizeof(*peer) || peer->sin_family != AF_INET || flags) {
        return fail(EINVAL);
    }
    const int sent = bms_udp_write(s->handle, ntohl(peer->sin_addr.s_addr), ntohs(peer->sin_port), data, size);
    return sent > 0 ? sent : fail(sent ? EIO : EAGAIN);
}

ssize_t    recvfrom(int fd, void* data, size_t size, int flags, struct sockaddr* from, socklen_t* length)        {
    const struct Socket* s = channel(fd);
    if(!s || s->handle <= 0 || flags || (from && (!length || *length < sizeof(struct sockaddr_in)))) {
        return fail(EINVAL);
    }
    uint32_t  ip, port;
    const int got      = bms_udp_read(s->handle, &ip, &port, data, size);
    if(got <= 0) {
        return fail(got ? EIO : EAGAIN);
    }
    if(from) {
        const struct sockaddr_in peer = {.sin_family = AF_INET, .sin_port = htons(port), .sin_addr = {htonl(ip)}};
        memcpy(from, &peer, sizeof(peer));
        *length = sizeof(peer);
    }
    return got;
}

int        connect(int fd, const struct sockaddr* address, socklen_t size)                                       {
    return fail(ENOTSUP);
}

int        listen(int fd, int backlog)                                                                           {
    return fail(ENOTSUP);
}

struct hostent* gethostbyname(const char* name) {
    static uint32_t       ip;
    static char*          addresses[] = {(char*)&ip, NULL};
    static struct hostent result      = {addresses};
    if(!name || strcmp(name, "localhost")) {
        return NULL;
    }
    ip = htonl(0x7f000001);
    return &result;
}

// TCP and remote console sockets are outside the datagram transport.
int        accept(int fd, struct sockaddr* address, socklen_t* length)                                           {
    return fail(ENOTSUP);
}

ssize_t    send(int fd, const void* data, size_t size, int flags)                                                {
    return fail(ENOTSUP);
}

ssize_t    recv(int fd, void* data, size_t size, int flags)                                                      {
    return fail(ENOTSUP);
}

// a query carries only a nonce. The host replies with its game port.
// use the datagram source for the address, never an address from the payload.
enum { DISCOVERY_PORT = 50489 };
static int32_t  listener;
static int32_t  browser;
static uint32_t request;

void    bms_lan_host(uint32_t port)                          {
    if(port < 1024 || port > 65535) {
        if(listener > 0) {
            bms_udp_close(listener);
            listener = 0;
        }
        return;
    }
    if(listener <= 0) {
        listener = bms_udp_open(DISCOVERY_PORT);
        if(listener <= 0) {
            return;
        }
    }
    for(unsigned i = 0; i < 16; ++i) {
        uint8_t  data[12] = {};
        uint32_t ip       = 0;
        uint32_t sender   = 0;
        int32_t  bytes    = bms_udp_read(listener, &ip, &sender, data, sizeof(data));
        if(bytes <= 0) {
            break;
        }
        if(bytes != 8 || memcmp(data, "BMS?", 4) || !ip || ip >= 0xe0000000u || sender < 1024 || sender > 65535) {
            continue;
        }
        data[3] = '!';
        data[8] = (uint8_t)(port >> 8);
        data[9] = (uint8_t)port;
        bms_udp_write(listener, ip, sender, data, 10);
    }
}

void    bms_lan_stop(void)                                   {
    if(browser > 0) {
        bms_udp_close(browser);
    }
    browser = 0;
    request = 0;
}

int32_t bms_lan_search(uint32_t destination, uint32_t nonce) {
    if(browser <= 0) {
        browser = bms_udp_open(0);
        if(browser <= 0) {
            return 0;
        }
    }
    uint8_t data[8] = {'B', 'M', 'S', '?'};
    request = htonl(nonce);
    memcpy(data + 4, &request, sizeof(request));
    return bms_udp_write(browser, destination, DISCOVERY_PORT, data, sizeof(data)) == sizeof(data);
}

int32_t bms_lan_next(uint32_t* address, uint32_t* port)      {
    if(browser <= 0 || !address || !port) {
        return 0;
    }
    for(unsigned i = 0; i < 16; ++i) {
        uint8_t  data[12] = {};
        uint32_t ip       = 0;
        uint32_t sender   = 0;
        int32_t  bytes    = bms_udp_read(browser, &ip, &sender, data, sizeof(data));
        if(bytes <= 0) {
            break;
        }
        if(bytes != 10 || memcmp(data, "BMS!", 4) || memcmp(data + 4, &request, sizeof(request)) || !ip || ip >= 0xe0000000u || sender != DISCOVERY_PORT) {
            continue;
        }
        *address = ip;
        *port    = (uint32_t)data[8] * 256u + data[9];
        if(*port >= 1024) {
            return 1;
        }
    }
    return 0;
}
