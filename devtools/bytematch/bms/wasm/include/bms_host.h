#ifndef BMS_OSX_DEVTOOLS_BYTEMATCH_BMS_WASM_INCLUDE_BMS_HOST_H
#define BMS_OSX_DEVTOOLS_BYTEMATCH_BMS_WASM_INCLUDE_BMS_HOST_H

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

// optional callbacks supplied by the embedding adapter, independent of the window system.
#ifdef __cplusplus
extern "C" {
#endif

enum BmsEvent {
    BMS_BOOT, BMS_PARTICLES_SERVER, BMS_PARTICLES_CLIENT, BMS_MENU, BMS_LEVEL_START, BMS_LEVEL_PROGRESS,
    BMS_LEVEL_READY, BMS_FRAME, BMS_RENDER, BMS_AUDIO
};

void            bms_host_event(unsigned event, unsigned value);
const char*     bms_video_config(void);
const unsigned* bms_layout(const void* data, unsigned size, bool particles, unsigned* count);

static inline void bms_video_size(int* width, int* height) {
    const char* mode = getenv("BMS_HEIGHT");
    const bool  low  = mode && !strcmp(mode, "480");
    const bool  mid  = mode && !strcmp(mode, "720");
    *width  = low ? 854 : mid ? 1280 : 1920;
    *height = low ? 480 : mid ? 720  : 1080;
}

#ifdef __cplusplus
}
#endif

#endif // BMS_OSX_DEVTOOLS_BYTEMATCH_BMS_WASM_INCLUDE_BMS_HOST_H
