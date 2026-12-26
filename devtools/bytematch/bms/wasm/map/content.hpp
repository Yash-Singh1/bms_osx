#ifndef BMS_OSX_DEVTOOLS_BYTEMATCH_BMS_WASM_MAP_CONTENT_HPP
#define BMS_OSX_DEVTOOLS_BYTEMATCH_BMS_WASM_MAP_CONTENT_HPP

#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace bms::wasi::map {
    struct File {
        std::string          path    = {};
        std::vector<uint8_t> preload = {};
        uint32_t             offset  = {};
        uint32_t             length  = {};

        bool read(uint32_t position, void* data, size_t size) const noexcept;
    };

    class Content {
    public:
        std::vector<std::string> maps = {};

        bool        mount(bool blue);
        const File* find(const std::string& path) const;

    private:
        std::unordered_map<std::string, File> entries = {};

        bool index(const std::string& name, bool levels);
    };

    std::string normalize(std::string path);
    std::string value(std::string_view text, std::string_view key);
}

#endif // BMS_OSX_DEVTOOLS_BYTEMATCH_BMS_WASM_MAP_CONTENT_HPP
