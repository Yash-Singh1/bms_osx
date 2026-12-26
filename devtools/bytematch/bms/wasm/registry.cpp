#include <cstring>
#include <strings.h>
#include "tier1/interface.h"

#define BMS_MODULE(id) extern "C" void* bms_factory_##id(const char*, int*);
#include "factories.inc"
#undef BMS_MODULE

class CSysModule {
public:
    const char*       name    = {};
    CreateInterfaceFn factory = {};
};

namespace {
    CSysModule modules[] = {
#define BMS_MODULE(id) {#id, &bms_factory_##id},
#include "factories.inc"
#undef BMS_MODULE
        {"vstdlib", &CreateInterface}
    };
}

extern "C" CSysModule*       bms_open_module(const char* path) {
    if(!path) {
        return nullptr;
    }
    const char* base = path;
    for(const char* c = path; *c; ++c) {
        if(*c == '/' || *c == '\\') {
            base = c + 1;
        }
    }
    if(!strncasecmp(base, "lib", 3)) {
        base += 3;
    }
    const auto size = std::strcspn(base, ".");
    for(auto& module : modules) {
        if(std::strlen(module.name) == size && !strncasecmp(base, module.name, size)) {
            return &module;
        }
    }
    return nullptr;
}

extern "C" CreateInterfaceFn bms_factory(CSysModule* handle)   {
    for(const auto& module : modules) {
        if(&module == handle) {
            return module.factory;
        }
    }
    return nullptr;
}
