#ifndef BMS_OSX_DEVTOOLS_BYTEMATCH_BMS_WASM_INCLUDE_SYS_SOCKET_H
#define BMS_OSX_DEVTOOLS_BYTEMATCH_BMS_WASM_INCLUDE_SYS_SOCKET_H

#include_next <sys/socket.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    SO_REUSEADDR = 2,
    SO_ERROR     = 4,
    SO_BROADCAST = 6,
    SO_SNDBUF    = 7,
    SO_RCVBUF    = 8,
    SO_KEEPALIVE = 9,
    SO_LINGER    = 13,
    MSG_NOSIGNAL = 0x4000
};

int     socket(int family, int type, int protocol);
int     bind(int fd, const struct sockaddr* address, socklen_t size);
int     getsockname(int fd, struct sockaddr* address, socklen_t* size);
int     setsockopt(int fd, int level, int name, const void* value, socklen_t size);
int     connect(int fd, const struct sockaddr* address, socklen_t size);
int     listen(int fd, int backlog);
ssize_t sendto(int fd, const void* data, size_t size, int flags, const struct sockaddr* to, socklen_t length);
ssize_t recvfrom(int fd, void* data, size_t size, int flags, struct sockaddr* from, socklen_t* length);
int     bms_socket_close(int fd);

#ifdef __cplusplus
}
#endif

#endif // BMS_OSX_DEVTOOLS_BYTEMATCH_BMS_WASM_INCLUDE_SYS_SOCKET_H
