#include <cerrno>
#include <cstdlib>
#include <cstdio>
#include <map>
#include <mutex>
#include <tuple>
#include <vector>
#ifdef BMS_HAVE_ZLIB
#include <zlib.h>
#endif
#include "bms_host.h"

extern "C" __attribute__((weak)) void bms_host_event(unsigned, unsigned) {}

// only immutable relative offsets and ordinals may cross the client/server boundary.
extern "C" const unsigned* bms_layout(const void* data, unsigned size, bool particles, unsigned* count) {
    *count = 0;
#ifdef BMS_HAVE_ZLIB
    if(!size || size > (64u << 20)) {
        return nullptr;
    }
    using Key = std::tuple<unsigned, unsigned, bool>;
    static std::mutex                           mutex;
    static std::map<Key, std::vector<unsigned>> tables;
    static unsigned                             remaining = 8u << 20;
    const unsigned crc = crc32(0, static_cast<const Bytef*>(data), size);
    std::lock_guard lock(mutex);
    auto [it, fresh] = tables.try_emplace(Key(crc, size, particles));
    auto& words = it->second;
    if(fresh && remaining && tables.size() <= 4096) {
        for(const auto* group : {"common", "bms", "bshift"}) {
            char path[112] = {};
            std::snprintf(path, sizeof(path), "/data/wasipak/%s/%08x-%u.%s", group, crc, size, particles ? "pcf" : "vpk");
            auto* file = std::fopen(path, "rb");
            if(!file) {
                continue;
            }
            unsigned   header[4] = {};
            const long length    = std::fseek(file, 0, SEEK_END) == 0 ? std::ftell(file) : -1;
            std::rewind(file);
            if(length > 16 && length % 4 == 0 && unsigned(length - 16) <= remaining && std::fread(header, 1, 16, file) == 16 && header[0] == 0x314e4558 && header[1] == size && header[2] == crc) {
                words.resize((length - 16) / 4);
                if(std::fread(words.data(), 4, words.size(), file) == words.size() && crc32(0, reinterpret_cast<const Bytef*>(words.data()), length - 16) == header[3]) {
                    remaining -= length - 16;
                } else {
                    std::vector<unsigned>().swap(words);
                }
            }
            std::fclose(file);
            if(!words.empty()) {
                break;
            }
        }
    }
    *count = words.size();
    return words.empty() ? nullptr : words.data();
#else
    return nullptr;
#endif
}

#ifdef BMS_VERIFY_VPK
#include <mbedtls/pk.h>
#include <mbedtls/sha256.h>
#include "crypto.h"
#endif
#include "tier0/platform.h"
#include "engine/host_phonehome.h"

namespace {
    // the standalone WASI configuration never sends engine usage reports.
    class Offline final : public IPhoneHome {
    public:
        void Init()                     override {}
        void Shutdown()                 override {}
        void Message(byte, const char*) override {}
        bool IsExternalBuild()          override {
            return true;
        }
    };

    Offline offline;
}

IPhoneHome* phonehome = &offline;

extern "C" int system(const char* command)                                                                                                                                {
    if(!command) {
        return 0;
    }
    errno = ENOSYS;
    return -1;
}

#ifdef BMS_VERIFY_VPK
bool           CCrypto::RSAVerifySignatureSHA256(const uint8* data, uint32 bytes, const uint8* signature, uint32 signatureBytes, const uint8* publicKey, uint32 keyBytes) {
    if(!data || !signature || !signatureBytes || !publicKey || !keyBytes) {
        return false;
    }
    uint8              digest[32] = {};
    mbedtls_pk_context key        = {};
    mbedtls_pk_init(&key);
    const bool valid = !mbedtls_pk_parse_public_key(&key, publicKey, keyBytes) && mbedtls_pk_get_type(&key) == MBEDTLS_PK_RSA && !mbedtls_sha256(data, bytes, digest, 0) && !mbedtls_pk_verify(&key, MBEDTLS_MD_SHA256, digest, sizeof(digest), signature, signatureBytes);
    mbedtls_pk_free(&key);
    return valid;
}
#endif
