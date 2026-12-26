#include "content.hpp"
#include "host.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdlib>

#include "bspfile.h"
#include "tier1/lzmaDecoder.h"
#include "vtf/vtf.h"
#include "utils/lzma/C/LzmaDec.h"

namespace bms::wasi::map {
    namespace {
        constexpr int atlasWidth = 4096;

        static_assert(sizeof(dheader_t) == 1036 && sizeof(dface_t) == 56 && sizeof(ddispinfo_t) == 176);
        static_assert(sizeof(VTFFileHeaderV7_3_t) == 80);

        bool      decode(const Byte* packed, size_t compressed, const Byte* properties, Byte* output, size_t bytes)                                        {
            ISzAlloc alloc = {
                [](void*, size_t bytes) { return std::malloc(bytes); },
                [](void*, void* data)   { std::free(data); }
            };
            SizeT       written = bytes;
            SizeT       length  = compressed;
            ELzmaStatus status  = {};
            return LzmaDecode(output, &written, packed, &length, properties, LZMA_PROPS_SIZE, LZMA_FINISH_ANY, &status, &alloc) == SZ_OK && written == bytes;
        }

        template<typename T>
        bool      lump(const File& file, const lump_t& item, std::vector<T>& output)                                                                       {
            const int size = item.uncompressedSize ? item.uncompressedSize : item.filelen;
            if(size < 0 || size > (128 << 20) || size % sizeof(T) || item.fileofs < 0 || item.filelen < 0 || item.filelen > (128 << 20)) {
                return false;
            }
            output.resize(size / sizeof(T));
            if(!item.uncompressedSize) {
                return file.read(item.fileofs, output.data(), size);
            }
            lzma_header_t hdr = {};
            if(!file.read(item.fileofs, &hdr, sizeof(hdr)) || hdr.id != LZMA_ID || hdr.actualSize != unsigned(size) || hdr.lzmaSize + uint64_t(sizeof(hdr)) > unsigned(item.filelen)) {
                return false;
            }
            std::vector<Byte> packed(hdr.lzmaSize);
            if(!file.read(item.fileofs + sizeof(hdr), packed.data(), packed.size())) {
                return false;
            }
            return decode(packed.data(), packed.size(), hdr.properties, reinterpret_cast<Byte*>(output.data()), size);
        }

        using Patches = std::unordered_map<std::string, std::string>;

        bool      materials(const File& file, const lump_t& pak, Patches& patches)                                                                         {
            if(pak.fileofs < 0 || pak.filelen < 0 || uint64_t(pak.fileofs) + pak.filelen > file.preload.size() + uint64_t(file.length)) {
                return false;
            }
            unsigned limit = BMS_PAK_LIMIT_MIB;
            if(auto* config = std::fopen("/saves/bms_pak_limit_mib.txt", "r")) {
                unsigned custom = {};
                if(std::fscanf(config, "%u", &custom) == 1 && custom && custom <= 512) {
                    limit = custom;
                }
                std::fclose(config);
            }
            if(unsigned(pak.filelen) > (limit << 20)) {
                std::fprintf(stderr, "Embedded BSP ZIP exceeds %u MiB\n", limit);
                return false;
            }
            // some levels embed over 240 MiB of cubemaps and vertex lighting.
            // keep a bounded read window and only decompress the VMT overrides.
            std::vector<uint8_t> window;
            size_t               start  = {};
            size_t               pos    = {};
            size_t               left   = 32u << 20;
            const size_t         size   = pak.filelen;
            const size_t         step   = std::clamp<size_t>(size / 128, 64u << 10, 1u << 20);
            const auto           fetch = [&](size_t bytes) -> const uint8_t* {
                if(bytes > size - pos || bytes > (1u << 20)) {
                    return nullptr;
                }
                if(pos - start + bytes > window.size()) {
                    start = pos;
                    window.resize(std::min(std::max(step, bytes), size - start));
                    if(!file.read(pak.fileofs + start, window.data(), window.size())) {
                        return nullptr;
                    }
                }
                const auto* data = window.data() + (pos - start);
                pos += bytes;
                return data;
            };
            while(size - pos >= sizeof(ZIP_LocalFileHeader)) {
                ZIP_LocalFileHeader header = {};
                const auto*         record = fetch(sizeof(header));
                if(!record) {
                    return false;
                }
                std::memcpy(&header, record, sizeof(header));
                if(header.signature != PKID(3, 4)) {
                    break;
                }
                const size_t skip = size_t(header.fileNameLength) + header.extraFieldLength;
                if(skip + uint64_t(header.compressedSize) > size - pos || header.fileNameLength > 1024) {
                    return false;
                }
                const auto* path = fetch(skip);
                if(!path) {
                    return false;
                }
                const auto name = normalize(std::string(reinterpret_cast<const char*>(path), header.fileNameLength));
                if(name.size() < 5 || name.compare(name.size() - 4, 4, ".vmt")) {
                    pos += header.compressedSize;
                    continue;
                }
                const auto* data = fetch(header.compressedSize);
                if(!data || header.uncompressedSize > left || patches.size() >= 32768) {
                    return false;
                }
                left -= header.uncompressedSize;
                std::string text(header.uncompressedSize, 0);
                if(header.compressionMethod == ZIP_COMPRESSION_NONE && header.compressedSize == text.size()) {
                    std::memcpy(text.data(), data, text.size());
                } else if(header.compressionMethod != ZIP_COMPRESSION_LZMA || header.compressedSize < 9 || !decode(data + 9, header.compressedSize - 9, data + 4, reinterpret_cast<Byte*>(text.data()), text.size())) {
                    continue;
                }
                patches.emplace(name, normalize(std::move(text)));
            }
            return true;
        }

        uint32_t  texture(const Content& content, const Patches& patches, std::unordered_map<std::string, uint32_t>& cache, std::string name, uint32_t id) {
            for(int depth = 0; depth < 4; ++depth) {
                const auto  path  = "materials/" + name + ".vmt";
                const auto  found = patches.find(path);
                std::string text;
                if(found != patches.end()) {
                    text = found->second;
                } else {
                    const auto* material = content.find(path);
                    if(!material || material->length > (1 << 20)) {
                        break;
                    }
                    text.resize(material->preload.size() + material->length);
                    if(!material->read(0, text.data(), text.size())) {
                        return 0;
                    }
                    text = normalize(std::move(text));
                }
                auto diffuse = value(text, "$basetexture");
                if(diffuse.empty()) {
                    diffuse = value(text, "$basetexture1");
                }
                if(!diffuse.empty()) {
                    name = diffuse;
                    break;
                }
                const auto base = value(text, "include");
                if(base.size() <= 14 || base.compare(0, 10, "materials/") || base.compare(base.size() - 4, 4, ".vmt")) {
                    break;
                }
                name = base.substr(10, base.size() - 14);
            }
            if(auto it = cache.find(name); it != cache.end()) {
                return it->second;
            }
            const auto*         data = content.find("materials/" + name + ".vtf");
            VTFFileHeaderV7_3_t hdr  = {};
            if(!data || !data->read(0, &hdr, sizeof(hdr)) || std::memcmp(hdr.fileTypeString, "VTF", 4) || hdr.version[0] != 7 || !hdr.width || !hdr.height || hdr.width > 8192 || hdr.height > 8192 || !hdr.numMipLevels || hdr.numMipLevels > 15 || (hdr.flags & TEXTUREFLAGS_ENVMAP)) {
                return false;
            }
            uint32_t format = {};
            switch(hdr.imageFormat) {
                case IMAGE_FORMAT_DXT1_ONEBITALPHA:
                case IMAGE_FORMAT_DXT1: format = BMS_DXT1; break;
                case IMAGE_FORMAT_DXT3: format = BMS_DXT3; break;
                case IMAGE_FORMAT_DXT5: format = BMS_DXT5; break;
                case IMAGE_FORMAT_RGBA8888:
                case IMAGE_FORMAT_BGRA8888: break;
                default: return false;
            }
            const auto bytes = [](unsigned w, unsigned h, uint32_t type) {
                return type == BMS_RGBA ? w * h * 4 : ((w + 3) / 4) * ((h + 3) / 4) * (type == BMS_DXT1 ? 8u : 16u);
            };
            uint64_t offset = uint32_t(hdr.headerSize) + bytes(hdr.lowResImageWidth, hdr.lowResImageHeight, BMS_DXT1);
            if(hdr.version[1] >= 3) {
                if(hdr.numResources > MAX_RSRC_DICTIONARY_ENTRIES) {
                    return false;
                }
                for(unsigned i = 0; i < hdr.numResources; ++i) {
                    ResourceEntryInfo info = {};
                    if(!data->read(sizeof(hdr) + i * sizeof(info), &info, sizeof(info))) {
                        return false;
                    }
                    if(info.eType == VTF_LEGACY_RSRC_IMAGE) {
                        offset = info.resData;
                    }
                }
            }
            unsigned level = 0;
            while(level + 1 < hdr.numMipLevels && (std::max(hdr.width, hdr.height) >> level) > 1024) {
                ++level;
            }
            for(unsigned mip = hdr.numMipLevels - 1; mip > level; --mip) {
                offset += uint64_t(bytes(std::max(1, hdr.width >> mip), std::max(1, hdr.height >> mip), format)) * hdr.numFrames;
            }
            const unsigned width  = std::max(1, hdr.width >> level);
            const unsigned height = std::max(1, hdr.height >> level);
            const unsigned size   = bytes(width, height, format);
            if(offset > UINT32_MAX || size > (8u << 20)) {
                return false;
            }
            std::vector<uint8_t> pixels(size);
            if(!data->read(offset, pixels.data(), pixels.size())) {
                return false;
            }
            if(hdr.imageFormat == IMAGE_FORMAT_BGRA8888) {
                for(unsigned i = 0; i < size; i += 4) {
                    std::swap(pixels[i], pixels[i + 2]);
                }
            }
            if(!bms_image(id, width, height, format, pixels.data(), size)) {
                return 0;
            }
            cache.emplace(name, id);
            return id;
        }

        BmsCamera spawn(std::string_view entities)                                                                                                         {
            // a scripted arrival may keep the player in a black transfer room.
            // Blue Shift shows the island through a named camera during this scene.
            BmsCamera player = {};
            bool      found  = false;
            while(!entities.empty()) {
                const auto end    = entities.find('}');
                const auto entry  = entities.substr(0, end);
                const auto entity = value(entry, "classname");
                const bool intro  = entity == "point_viewcontrol" && value(entry, "targetname") == "interception_island_vc";
                if(intro || (!found && (entity == "info_player_start" || entity == "info_player_deathmatch" || entity == "info_player_marine"))) {
                    const auto origin = value(entry, "origin");
                    const auto angles = value(entry, "angles");
                    BmsCamera  camera = {};
                    if(std::sscanf(origin.c_str(), "%f %f %f", &camera.origin[0], &camera.origin[1], &camera.origin[2]) == 3) {
                        std::sscanf(angles.c_str(), "%f %f", &camera.pitch, &camera.yaw);
                        if(intro) {
                            return camera;
                        }
                        player            = camera;
                        player.origin[2] += 64;
                        found             = true;
                    }
                }
                if(end == entities.npos) {
                    break;
                }
                entities.remove_prefix(end + 1);
            }
            return player;
        }
    }

    bool load(const Content& content, const std::string& map, BmsCamera& camera, std::vector<BmsBatch>& batches) {
        const auto* file = content.find(map);
        dheader_t   hdr  = {};
        if(!file || !file->read(0, &hdr, sizeof(hdr)) || hdr.ident != IDBSPHEADER || hdr.version != BSPVERSION) {
            return false;
        }
        bms_reset(map.c_str());
        batches.clear();
        std::vector<char>        entities, strings;
        std::vector<int>         names, indices;
        std::vector<dmodel_t>    models;
        std::vector<dvertex_t>   points;
        std::vector<dedge_t>     edges;
        std::vector<dface_t>     faces;
        std::vector<texinfo_t>   uv;
        std::vector<dtexdata_t>  textures;
        std::vector<ddispinfo_t> surfaces;
        std::vector<CDispVert>   displacements;
        std::vector<uint32_t>    light;
        const auto read = [&](int type, auto& data) { return lump(*file, hdr.lumps[type], data); };
        if(!read(LUMP_ENTITIES, entities) || !read(LUMP_TEXDATA_STRING_DATA, strings) || !read(LUMP_TEXDATA_STRING_TABLE, names) || !read(LUMP_TEXDATA, textures) || !read(LUMP_TEXINFO, uv) || !read(LUMP_MODELS, models) || models.empty()) {
            return false;
        }
        if(!read(LUMP_VERTEXES, points) || !read(LUMP_EDGES, edges) || !read(LUMP_SURFEDGES, indices) || !read(LUMP_DISPINFO, surfaces) || !read(LUMP_DISP_VERTS, displacements)) {
            return false;
        }
        if(!read(hdr.lumps[LUMP_FACES_HDR].filelen ? LUMP_FACES_HDR : LUMP_FACES, faces) || !read(hdr.lumps[LUMP_LIGHTING_HDR].filelen ? LUMP_LIGHTING_HDR : LUMP_LIGHTING, light)) {
            return false;
        }
        const auto& world = models.front();
        if(world.firstface < 0 || world.numfaces < 1 || uint64_t(world.firstface) + world.numfaces > faces.size() || textures.size() > 16384) {
            return false;
        }
        Patches patches;
        if(!materials(*file, hdr.lumps[LUMP_PAKFILE], patches)) {
            return false;
        }
        camera = spawn({entities.data(), entities.size()});
        bms_progress(35);
        std::vector<std::vector<BmsVertex>> groups(textures.size());
        std::vector<uint32_t>               atlas(atlasWidth * atlasWidth);
        atlas[0] = 0xffb0b0b0;
        int    x     = 1, y = 0, row = 1;
        size_t total = 0;
        for(int i = 0; i < world.numfaces; ++i) {
            const auto& f = faces[world.firstface + i];
            if(unsigned(f.texinfo) >= uv.size() || f.numedges < 3 || f.firstedge < 0 || uint64_t(f.firstedge) + f.numedges > indices.size()) {
                continue;
            }
            const auto& info = uv[f.texinfo];
            if(unsigned(info.texdata) >= textures.size() || (info.flags & (SURF_SKY | SURF_SKY2D | SURF_NODRAW | SURF_HINT | SURF_SKIP))) {
                continue;
            }
            const auto& tex = textures[info.texdata];
            if(tex.width <= 0 || tex.height <= 0) {
                continue;
            }
            const unsigned w   = unsigned(f.m_LightmapTextureSizeInLuxels[0]) + 1;
            const unsigned h   = unsigned(f.m_LightmapTextureSizeInLuxels[1]) + 1;
            const bool     lit = w && h && w <= 1024 && h <= 1024 && f.lightofs >= 0 && unsigned(f.lightofs) / 4 + w * h <= light.size();
            if(lit && x + w > atlasWidth) {
                x    = 0;
                y   += row;
                row  = 0;
            }
            const bool placed = lit && y + h <= atlasWidth;
            if(placed) {
                for(unsigned j = 0; j < h; ++j) {
                    for(unsigned k = 0; k < w; ++k) {
                        const auto pixel = light[f.lightofs / 4 + j * w + k];
                        const auto scale = std::ldexp(255.0f, int8_t(pixel >> 24));
                        uint32_t   color = 0xff000000;
                        for(int shift : {0, 8, 16}) {
                            const auto channel = float((pixel >> shift) & 255) * scale;
                            color |= uint32_t(std::sqrt(std::min(65025.f, channel))) << shift;
                        }
                        atlas[(y + j) * atlasWidth + x + k] = color;
                    }
                }
                row = std::max(row, int(h));
            }
            auto& out = groups[info.texdata];
            const auto corner = [&](int j) -> const Vector& {
                const int  index = indices[f.firstedge + j];
                const auto edge  = index < 0 ? 0u - unsigned(index) : unsigned(index);
                static const Vector zero(0, 0, 0);
                if(edge >= edges.size() || edges[edge].v[index < 0] >= points.size()) {
                    return zero;
                }
                return points[edges[edge].v[index < 0]].point;
            };
            const auto vertex = [&](const Vector& point, const Vector& base) {
                BmsVertex v = {{point.x, point.y, point.z}};
                for(int a = 0; a < 2; ++a) {
                    const auto* t = info.textureVecsTexelsPerWorldUnits[a];
                    const auto* l = info.lightmapVecsLuxelsPerWorldUnits[a];
                    v.uv[a]    = (base.x * t[0] + base.y * t[1] + base.z * t[2] + t[3]) / (a ? tex.height : tex.width);
                    v.light[a] = ((placed ? (a ? y : x) + base.x * l[0] + base.y * l[1] + base.z * l[2] + l[3] - f.m_LightmapTextureMinsInLuxels[a] : 0.f) + .5f) / atlasWidth;
                }
                return v;
            };
            const auto before = out.size();
            if(unsigned(f.dispinfo) < surfaces.size() && f.numedges == 4) {
                const auto& d = surfaces[f.dispinfo];
                if(d.power < 1 || d.power > 4 || d.m_iDispVertStart < 0 || uint64_t(d.m_iDispVertStart) + d.NumVerts() > displacements.size()) {
                    continue;
                }
                int first = 0;
                for(int j = 1; j < 4; ++j) {
                    if((corner(j) - d.startPosition).LengthSqr() < (corner(first) - d.startPosition).LengthSqr()) {
                        first = j;
                    }
                }
                const int n                   = 1 << d.power;
                BmsVertex grid[MAX_DISPVERTS];
                for(int j = 0; j <= n; ++j) {
                    for(int k = 0; k <= n; ++k) {
                        const int   at    = j * (n + 1) + k;
                        const float u     = float(k) / n;
                        const float v     = float(j) / n;
                        const auto  left  = corner(first) * (1 - v) + corner((first + 1) % 4) * v;
                        const auto  right = corner((first + 3) % 4) * (1 - v) + corner((first + 2) % 4) * v;
                        const auto  base  = left * (1 - u) + right * u;
                        const auto& delta = displacements[d.m_iDispVertStart + at];
                        grid[at] = vertex(base + delta.m_vVector * delta.m_flDist, base);
                        if(k && j) {
                            for(int p : {at - n - 2, at - 1, at, at - n - 2, at, at - n - 1}) {
                                out.push_back(grid[p]);
                            }
                        }
                    }
                }
            } else {
                const auto v0 = vertex(corner(0), corner(0));
                for(int j = 2; j < f.numedges; ++j) {
                    out.push_back(v0);
                    out.push_back(vertex(corner(j - 1), corner(j - 1)));
                    out.push_back(vertex(corner(j), corner(j)));
                }
            }
            if(placed) {
                x += w;
            }
            total += out.size() - before;
            if(total > (8u << 20)) {
                return false;
            }
        }
        if(!total || !bms_image(0, atlasWidth, atlasWidth, BMS_RGBA, atlas.data(), atlas.size() * sizeof(uint32_t))) {
            return false;
        }
        std::vector<BmsVertex> vertices;
        vertices.reserve(total);
        std::unordered_map<std::string, uint32_t> cache;
        unsigned                                  loaded = 0;
        for(unsigned i = 0; i < groups.size(); ++i) {
            if(i % 16 == 0) {
                bms_progress(40 + i * 55 / groups.size());
            }
            const auto& t = textures[i];
            if(groups[i].empty()) {
                continue;
            }
            uint32_t mapped = {};
            if(unsigned(t.nameStringTableID) < names.size()) {
                const unsigned at = names[t.nameStringTableID];
                if(at < strings.size() && std::memchr(strings.data() + at, 0, strings.size() - at)) {
                    mapped = texture(content, patches, cache, normalize(strings.data() + at), i + 1);
                }
            }
            if(!mapped) {
                const uint32_t fallback = 0xff908880;
                if(!bms_image(i + 1, 1, 1, BMS_RGBA, &fallback, sizeof(fallback))) {
                    return false;
                }
            }
            loaded += mapped != 0;
            batches.push_back({mapped ? mapped : i + 1, unsigned(vertices.size()), unsigned(groups[i].size())});
            vertices.insert(vertices.end(), groups[i].begin(), groups[i].end());
        }
        std::printf("%s: %zu triangles, %u/%zu materials, spawn %.0f %.0f %.0f\n", map.c_str(), total / 3, loaded, batches.size(), camera.origin[0], camera.origin[1], camera.origin[2]);
        return bms_mesh(vertices.data(), vertices.size());
    }
}
