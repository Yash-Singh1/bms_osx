#ifndef BMS_OSX_DEVTOOLS_BYTEMATCH_BMS_WASM_NET_H
#define BMS_OSX_DEVTOOLS_BYTEMATCH_BMS_WASM_NET_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// IPv4 endpoints use host byte order. A receive returns zero if no packet is queued.
#ifdef BMS_IMPORT_HOST
#define BMS_NET(name) __attribute__((import_module("bms_udp_v1"), import_name(#name)))
#else
#define BMS_NET(name)
#endif

int32_t bms_udp_open(uint32_t port)                                                                BMS_NET(bms_udp_open);
void    bms_udp_close(uint32_t handle)                                                             BMS_NET(bms_udp_close);
int32_t bms_udp_write(uint32_t handle, uint32_t ip, uint32_t port, const void* data, uint32_t size) BMS_NET(bms_udp_write);
int32_t bms_udp_read(uint32_t handle, uint32_t* ip, uint32_t* port, void* data, uint32_t capacity)   BMS_NET(bms_udp_read);

// LAN discovery shares the same datagram provider as the game.
void    bms_lan_host(uint32_t port);
int32_t bms_lan_search(uint32_t destination, uint32_t nonce);
int32_t bms_lan_next(uint32_t* address, uint32_t* port);
void    bms_lan_stop(void);

#undef BMS_NET
#ifdef __cplusplus
}
#endif

#endif // BMS_OSX_DEVTOOLS_BYTEMATCH_BMS_WASM_NET_H
