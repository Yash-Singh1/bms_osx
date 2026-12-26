#ifndef BMS_OSX_DEVTOOLS_BYTEMATCH_BMS_WASM_INCLUDE_NETDB_H
#define BMS_OSX_DEVTOOLS_BYTEMATCH_BMS_WASM_INCLUDE_NETDB_H

#include <sys/socket.h>

struct hostent {
    char** h_addr_list;
};

#ifdef __cplusplus
extern "C" {
#endif
struct hostent* gethostbyname(const char* name);
#ifdef __cplusplus
}
#endif

#endif // BMS_OSX_DEVTOOLS_BYTEMATCH_BMS_WASM_INCLUDE_NETDB_H
