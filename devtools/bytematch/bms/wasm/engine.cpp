#include "../../../../game/client/bms/rapidjson/document.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "bms_host.h"
#include "filesystem.h"
#include "tier1/KeyValues.h"
#include "tier1/fmtstr.h"
#include "tier1/utlbuffer.h"
#include "eiface.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"
#include "tier1/interface.h"
#include "tier2/tier2.h"

namespace {
    // both game DLLs require the interface even when statistics are disabled.
    class LocalStats final : public IUploadGameStats {
    public:
        bool UploadGameStats(const char*, unsigned, unsigned, const void*) override {
            return false;
        }

        void InitConnection()                                              override {}
        void UpdateConnection()                                            override {}

        bool IsGameStatsLoggingEnabled()                                   override {
            return false;
        }

        void GetPseudoUniqueId(char* text, size_t capacity)                override {
            if(text && capacity) {
                text[0] = 0;
            }
        }

        bool IsCyberCafeUser()                                             override {
            return false;
        }

        bool IsHDREnabled()                                                override {
            return g_pMaterialSystemHardwareConfig && g_pMaterialSystemHardwareConfig->GetHDREnabled();
        }
    };
}

EXPOSE_SINGLE_INTERFACE(LocalStats, IUploadGameStats, INTERFACEVERSION_UPLOADGAMESTATS);

// apply an optional launch preset after reading the normal Source config.
// the host cannot provide arbitrary commands through the environment.
extern "C" const char* bms_video_config(void) {
    const char* preset = std::getenv("BMS_QUALITY");
    if(!preset) {
        return nullptr;
    }
    const int level = !std::strcmp(preset, "low") ? 0 : !std::strcmp(preset, "medium") ? 1 : !std::strcmp(preset, "high") ? 2 : !std::strcmp(preset, "max") ? 3 : -1;
    if(level < 0) {
        return nullptr;
    }
    static constexpr struct {
        const char* name;
        int         values[4];
    } settings[] = {
        {"mat_vsync",                       {0, 0,   0,   0}},
        {"mat_antialias",                   {0, 0,   0,   0}},
        {"mat_picmip",                      {2, 1,   0,  -1}},
        {"mat_forceaniso",                  {1, 4,   8,  16}},
        {"r_rootlod",                       {2, 1,   0,   0}},
        {"mat_fxaa_enabled",                {0, 0,   1,   1}},
        {"mat_hdr_level",                   {2, 2,   3,   3}},
        {"mat_bumpmap",                     {0, 1,   1,   1}},
        {"mat_specular",                    {0, 1,   1,   1}},
        {"r_waterforceexpensive",           {0, 0,   1,   1}},
        {"r_waterforcereflectentities",     {0, 0,   0,   1}},
        {"cl_csm_enabled",                  {0, 0,   1,   1}},
        {"cl_csm_qualitymode",              {0, 1,   2,   4}},
        {"cl_csm_memoryusage",              {0, 0,   1,   2}},
        {"nr_lights_quality",               {1, 2,   3,   5}},
        {"nr_shadow_active",                {0, 0, 666, 666}},
        {"nr_shadow_quality",               {0, 2,   3,   4}},
        {"nr_shadow_res",                   {3, 2,   1,   0}},
        {"nr_shadow_filter_quality",        {0, 0,   1,   2}},
        {"nr_shadow_max_passes_per_frame",  {1, 4,  16,  24}}
    };
    static char commands[768] = {};
    size_t      used          = {};
    for(const auto& item : settings) {
        const auto written = std::snprintf(commands + used, sizeof(commands) - used, "%s %d\n", item.name, item.values[level]);
        if(written < 0 || size_t(written) >= sizeof(commands) - used) {
            return nullptr;
        }
        used += size_t(written);
    }
    return commands;
}

// the current VPKs provide chapter metadata for the newer frontend in JSON.
// expose those exact chapters to the existing VGUI campaign parser.
bool BmsReadCampaign(IFileSystem* files, KeyValues* campaign) {
    CUtlBuffer bytes;
    if(!files->ReadFile("campaigns/blackmesa.json", "GAME", bytes, 1 << 20) || bytes.TellPut() < 2) {
        return false;
    }
    rapidjson::Document json;
    json.Parse(static_cast<const char*>(bytes.Base()), bytes.TellPut());
    if(!json.IsObject() || !json.HasMember("title") || !json["title"].IsString() || !json.HasMember("chapters") || !json["chapters"].IsArray()) {
        return false;
    }
    const auto& chapters = json["chapters"];
    if(!chapters.Size() || chapters.Size() > 128) {
        return false;
    }
    campaign->SetString("name", "BlackMesa");
    campaign->SetString("version", "1");
    campaign->SetString("DisplayTitle", json["title"].GetString());
    auto* mode = campaign->FindKey("modes/singleplayer", true);
    for(unsigned i = 0; i < chapters.Size(); ++i) {
        const auto& value = chapters[i];
        if(!value.IsObject() || !value.HasMember("levelName") || !value["levelName"].IsString() || !value.HasMember("title") || !value["title"].IsString()) {
            return false;
        }
        const auto& level = value["levelName"];
        const auto* name  = level.GetString();
        if(!level.GetStringLength() || level.GetStringLength() >= MAX_PATH || std::strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != level.GetStringLength()) {
            return false;
        }
        auto* chapter = mode->FindKey(CFmtStr("%u", i + 1), true);
        chapter->SetString("map", name);
        chapter->SetString("DisplayName", value["title"].GetString());
        if(value.HasMember("imageSource") && value["imageSource"].IsString()) {
            constexpr char prefix[] = "image://game/";
            const char*    path     = value["imageSource"].GetString();
            if(!std::strncmp(path, prefix, sizeof(prefix) - 1) && !std::strstr(path, "..")) {
                chapter->SetString("image", path + sizeof(prefix) - 1);
            }
        }
    }
    return true;
}
