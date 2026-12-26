#include "content.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>

#include "tier0/platform.h"
#include "vpklib/packedstore_internal.h"

namespace bms::wasi::map {
    bool        File::read(uint32_t position, void* data, size_t size) const noexcept {
        if(position > preload.size() + uint64_t(length) || size > preload.size() + uint64_t(length) - position) {
            return false;
        }
        auto* dest = static_cast<uint8_t*>(data);
        if(position < preload.size()) {
            const size_t copy = std::min(size, preload.size() - position);
            std::memcpy(dest, preload.data() + position, copy);
            dest     += copy;
            position += copy;
            size     -= copy;
        }
        if(!size) {
            return true;
        }
        FILE* file = std::fopen(path.c_str(), "rb");
        if(!file) {
            return false;
        }
        const bool ok = !fseeko(file, uint64_t(offset) + position - preload.size(), SEEK_SET) && std::fread(dest, 1, size, file) == size;
        std::fclose(file);
        return ok;
    }

    std::string normalize(std::string path)                            {
        for(auto& c : path) {
            c = c == '\\' ? '/' : char(std::tolower(static_cast<unsigned char>(c)));
        }
        return path;
    }

    std::string value(std::string_view text, std::string_view key)     {
        const auto token = [&]() -> std::string_view {
            while(!text.empty()) {
                const auto start = text.find_first_not_of(" \t\r\n{}");
                if(start == text.npos) {
                    break;
                }
                text.remove_prefix(start);
                if(text.substr(0, 2) != "//") {
                    const bool quoted = text.front() == '"';
                    text.remove_prefix(quoted);
                    const auto end = text.find_first_of(quoted ? "\"" : " \t\r\n{}");
                    const auto out = text.substr(0, end);
                    text.remove_prefix(end == text.npos ? text.size() : end + 1);
                    return out;
                }
                text.remove_prefix(std::min(text.find('\n'), text.size()));
            }
            text = {};
            return {};
        };
        while(!text.empty()) {
            if(token() == key) {
                return std::string(token());
            }
        }
        return {};
    }

    const File* Content::find(const std::string& path)                 const {
        const auto it = entries.find(path);
        return it == entries.end() ? nullptr : &it->second;
    }

    bool        Content::mount(bool blue)                              {
        if(blue && (!index("bshift/bshift_maps", true) || !index("bshift/bshift_materials", false) || !index("bshift/bshift_misc", false))) {
            return false;
        }
        if(!blue && !index("bms/bms_maps", true)) {
            return false;
        }
        for(const auto* name : {"bms/bms_materials", "bms/bms_textures", "bms/bms_misc", "hl2/hl2_materials", "hl2/hl2_textures"}) {
            if(!index(name, false)) {
                return false;
            }
        }
        std::sort(maps.begin(), maps.end());
        return !maps.empty();
    }

    bool        Content::index(const std::string& name, bool levels)   {
        const auto     base = "/data/" + name;
        const auto     path = base + "_dir.vpk";
        FILE*          file = std::fopen(path.c_str(), "rb");
        VPKDirHeader_t hdr  = {};
        if(!file) {
            return false;
        }
        const bool valid = std::fread(&hdr, sizeof(hdr), 1, file) == 1 && hdr.m_nHeaderMarker == VPK_HEADER_MARKER && hdr.m_nVersion == VPK_CURRENT_VERSION && hdr.m_nDirectorySize > 0 && hdr.m_nDirectorySize <= 16 << 20;
        std::vector<uint8_t> tree(valid ? hdr.m_nDirectorySize : 0);
        const bool loaded = valid && std::fread(tree.data(), 1, tree.size(), file) == tree.size();
        std::fclose(file);
        if(!loaded) {
            return false;
        }
        size_t     pos    = {};
        const auto string = [&](std::string& out) {
            const auto* begin = reinterpret_cast<const char*>(tree.data() + pos);
            const auto* end   = static_cast<const char*>(std::memchr(begin, 0, tree.size() - pos));
            if(!end || end - begin > 1024) {
                return false;
            }
            out.assign(begin, end);
            pos += out.size() + 1;
            return true;
        };
        std::string ext, dir, stem;
        while(string(ext)) {
            if(ext.empty()) {
                return pos == tree.size();
            }
            while(string(dir) && !dir.empty()) {
                while(string(stem) && !stem.empty()) {
                    if(tree.size() - pos < 18 || tree[pos + 16] != 255 || tree[pos + 17] != 255) {
                        return false;
                    }
                    uint16_t prefix = {}, part   = {};
                    uint32_t offset = {}, length = {};
                    std::memcpy(&prefix, tree.data() + pos + 4, 2);
                    std::memcpy(&part,   tree.data() + pos + 6, 2);
                    std::memcpy(&offset, tree.data() + pos + 8, 4);
                    std::memcpy(&length, tree.data() + pos + 12, 4);
                    pos += 18;
                    if(prefix > tree.size() - pos || entries.size() >= 150000) {
                        return false;
                    }
                    if((levels && ext == "bsp" && dir == "maps" && stem.compare(0, 10, "background")) || (!levels && (ext == "vtf" || ext == "vmt"))) {
                        const auto key = normalize(dir + "/" + stem + "." + ext);
                        auto [it, added] = entries.try_emplace(key);
                        if(added) {
                            if(levels) {
                                maps.push_back(key);
                            }
                            auto& entry = it->second;
                            if(part == VPKFILENUMBER_EMBEDDED_IN_DIR_FILE) {
                                if(uint64_t(offset) + sizeof(hdr) + tree.size() > UINT32_MAX) {
                                    return false;
                                }
                                offset += sizeof(hdr) + tree.size();
                                entry.path = path;
                            } else {
                                char suffix[20] = {};
                                std::snprintf(suffix, sizeof(suffix), "_%03u.vpk", unsigned(part));
                                entry.path = base + suffix;
                            }
                            entry.offset = offset;
                            entry.length = length;
                            entry.preload.assign(tree.begin() + pos, tree.begin() + pos + prefix);
                        }
                    }
                    pos += prefix;
                }
            }
        }
        return false;
    }
}
