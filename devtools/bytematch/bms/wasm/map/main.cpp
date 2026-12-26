#include "content.hpp"
#include "host.h"

#include <algorithm>
#include <cmath>

namespace bms::wasi::map {
    bool load(const Content& content, const std::string& map, BmsCamera& camera, std::vector<BmsBatch>& batches);
}

int main(int argc, char** argv) {
    using namespace bms::wasi::map;

    FILE*   mod     = std::fopen("/data/bshift/gameinfo.txt", "rb");
    bool    blue    = mod != nullptr;
    Content content;
    if(mod) {
        std::fclose(mod);
    }
    bms_progress(12);
    if(!content.mount(blue)) {
        std::fprintf(stderr, "Cannot mount the VPKs in /data\n");
        return 1;
    }
    const std::string initial = argc > 1 && argv[1][0] != '/' ? argv[1] : blue ? "maps/bs_c1m0a.bsp" : "maps/bm_c1a0a.bsp";
    const auto        first   = std::find(content.maps.begin(), content.maps.end(), initial);
    int               index   = first == content.maps.end() ? 0 : int(first - content.maps.begin());
    const int         count   = int(content.maps.size());
    for(;;) {
        BmsCamera             camera  = {};
        std::vector<BmsBatch> batches = {};
        if(!load(content, content.maps[index], camera, batches)) {
            std::fprintf(stderr, "Cannot load %s\n", content.maps[index].c_str());
            return 2;
        }
        const auto start = camera;
        for(;;) {
            BmsInput input = {};
            if(!bms_frame(&camera, batches.data(), batches.size(), &input)) {
                return 0;
            }
            if(input.map == 2) {
                camera = start;
            } else if(input.map >= 3 && input.map <= 7) {
                constexpr const char* baseMaps[] = {"maps/bm_c0a0a.bsp", "maps/bm_c1a0a.bsp", "maps/bm_c4a1a.bsp", "maps/dm_crossfire.bsp", "maps/dm_gasworks.bsp"};
                constexpr const char* blueMaps[] = {"maps/bs_c0m0a.bsp", "maps/bs_c1m0a.bsp", "maps/bs_c2m0a.bsp", "maps/bs_c3m0a.bsp",   "maps/bs_c4m0b.bsp"};
                const auto            target     = (blue ? blueMaps : baseMaps)[input.map - 3];
                const auto            next       = std::find(content.maps.begin(), content.maps.end(), target);
                if(next != content.maps.end()) {
                    index = int(next - content.maps.begin());
                    break;
                }
            } else if(input.map) {
                index = (index + (input.map > 0 ? 1 : -1) + count) % count;
                break;
            }
            camera.yaw   += input.yaw;
            camera.pitch  = std::clamp(camera.pitch + input.pitch, -89.f, 89.f);
            const float distance = std::clamp(input.seconds, 0.f, .1f);
            const float angle    = camera.yaw * .01745329252f;
            camera.origin[0] += (input.forward * std::cos(angle) + input.right * std::sin(angle)) * distance;
            camera.origin[1] += (input.forward * std::sin(angle) - input.right * std::cos(angle)) * distance;
            camera.origin[2] += input.up * distance;
        }
    }
}
