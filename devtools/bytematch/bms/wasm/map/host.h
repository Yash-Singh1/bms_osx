#ifndef BMS_OSX_DEVTOOLS_BYTEMATCH_BMS_WASM_MAP_HOST_H
#define BMS_OSX_DEVTOOLS_BYTEMATCH_BMS_WASM_MAP_HOST_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// the diagnostic host consumes each borrowed slice before the call returns.
#ifdef BMS_IMPORT_HOST
#define BMS_IMPORT(name) __attribute__((import_module("bms_map_v1"), import_name(#name)))
#else
#define BMS_IMPORT(name)
#endif

enum BmsImage { BMS_RGBA, BMS_DXT1, BMS_DXT3, BMS_DXT5 };

typedef struct BmsVertex {
    float point[3], uv[2], light[2];
} BmsVertex;

typedef struct BmsBatch {
    uint32_t material, first, count;
} BmsBatch;

typedef struct BmsCamera {
    float origin[3], yaw, pitch;
} BmsCamera;

typedef struct BmsInput {
    float   seconds, forward, right, up, yaw, pitch;
    int32_t map;
} BmsInput;

void    bms_reset(const char* map)                                                                               BMS_IMPORT(bms_reset);
int32_t bms_image(uint32_t index, uint32_t width, uint32_t height, uint32_t format, const void* data, uint32_t size) BMS_IMPORT(bms_image);
int32_t bms_mesh(const BmsVertex* vertices, uint32_t count)                                                       BMS_IMPORT(bms_mesh);
int32_t bms_frame(const BmsCamera* camera, const BmsBatch* batches, uint32_t count, BmsInput* input)              BMS_IMPORT(bms_frame);
void    bms_progress(uint32_t percent)                                                                            BMS_IMPORT(bms_progress);

#undef BMS_IMPORT
#ifdef __cplusplus
}
#endif

#endif // BMS_OSX_DEVTOOLS_BYTEMATCH_BMS_WASM_MAP_HOST_H
