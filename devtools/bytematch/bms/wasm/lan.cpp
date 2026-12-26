#include <charconv>
#include <cstdio>
#include <cstring>

#include "net.h"
#include "../../../../gameui/EngineInterface.h"
#include "inetchannelinfo.h"
#include "tier1/convar.h"
#include "vgui/IScheme.h"
#include "vgui_controls/Button.h"
#include "vgui_controls/ComboBox.h"
#include "vgui_controls/Frame.h"
#include "vgui_controls/Label.h"

namespace {
    // only canonical numeric addresses go into a Source console command.
    bool endpoint(const char* text, char* output, size_t capacity) {
        const auto* end   = text + std::strlen(text);
        unsigned    ip[4] = {};
        unsigned    port  = 27015;
        for(int i = 0; i < 4; ++i) {
            const auto part = std::from_chars(text, end, ip[i]);
            if(part.ec != std::errc{} || ip[i] > 255 || (i != 3 && (part.ptr == end || *part.ptr != '.'))) {
                return false;
            }
            text = part.ptr + (i != 3);
        }
        if(text != end) {
            if(*text++ != ':') {
                return false;
            }
            const auto value = std::from_chars(text, end, port);
            if(value.ec != std::errc{} || value.ptr != end || port < 1024 || port > 65535) {
                return false;
            }
        }
        if(!ip[0] || ip[0] >= 224) {
            return false;
        }
        const int length = std::snprintf(output, capacity, "connect %u.%u.%u.%u:%u\n", ip[0], ip[1], ip[2], ip[3], port);
        return length > 0 && size_t(length) < capacity;
    }

    class LanDialog final : public vgui::Frame {
    public:
        explicit LanDialog(vgui::Panel* parent) : Frame(parent, "LanBrowser") {
            char language[32] = {};
            engine->GetUILanguage(language, sizeof(language));
            russian = !std::strcmp(language, "russian");
            SetTitle(russian ? L"Серверы в локальной сети" : L"LAN servers", true);
            SetSizeable(false);
            SetDeleteSelfOnClose(true);
            SetProportional(true);
            auto scale = [this](int value) { return vgui::scheme()->GetProportionalScaledValue(GetProportionalMode(), value); };
            SetSize(scale(340), scale(144));
            auto* label   = new vgui::Label(this, "Server", russian ? L"Выберите сервер или введите IPv4 и порт" : L"Select a server or type an IPv4 address and port");
            auto* refresh = new vgui::Button(this, "Refresh", russian ? L"Обновить" : L"Refresh", this, "Scan");
            auto* cancel  = new vgui::Button(this, "Cancel", russian ? L"Отмена" : L"Cancel", this, "Cancel");
            auto* join    = new vgui::Button(this, "Join", russian ? L"Подключиться" : L"Connect", this, "Join");
            addresses     = new vgui::ComboBox(this, "Address", 6, true);
            status        = new vgui::Label(this, "Status", "");
            label->SetBounds(    scale(14),  scale(30),  scale(312), scale(18));
            addresses->SetBounds(scale(14),  scale(51),  scale(312), scale(24));
            status->SetBounds(   scale(14),  scale(78),  scale(312), scale(20));
            refresh->SetBounds(  scale(14),  scale(106), scale(91),  scale(24));
            cancel->SetBounds(   scale(112), scale(106), scale(78),  scale(24));
            join->SetBounds(     scale(197), scale(106), scale(129), scale(24));
            scan();
        }

        ~LanDialog() override {
            bms_lan_stop();
        }

        void OnThink()                      override {
            Frame::OnThink();
            if(!IsVisible() || total >= 32) {
                return;
            }
            const auto now = Plat_FloatTime();
            if(attempts < 3 && now >= nextSearch) {
                bms_lan_search(0xffffffffu, nonce);
                nextSearch = now + 1.0;
                ++attempts;
            }
            if(!total && attempts == 3 && now > nextSearch) {
                ++attempts;
                status->SetText(russian ? L"Серверы не найдены. Пример 192.168.1.5:27015" : L"No servers found. Example 192.168.1.5:27015");
            }
            uint32_t ip = 0, port = 0;
            for(unsigned i = 0; i < 16 && total < 32 && bms_lan_next(&ip, &port); ++i) {
                const uint64_t key = (uint64_t(ip) << 16) | port;
                bool           old = false;
                for(unsigned j = 0; j < total; ++j) {
                    old |= seen[j] == key;
                }
                if(old) {
                    continue;
                }
                seen[total++] = key;
                char address[32] = {};
                std::snprintf(address, sizeof(address), "%u.%u.%u.%u:%u", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255, port);
                addresses->AddItem(address, nullptr);
                if(total == 1 && !addresses->GetTextLength()) {
                    addresses->SetText(address);
                }
                status->SetText(russian ? L"Выберите адрес из списка" : L"Select an address from the list");
            }
        }

        void OnCommand(const char* command) override {
            if(!std::strcmp(command, "Scan")) {
                scan();
            } else if(!std::strcmp(command, "Cancel")) {
                Close();
            } else if(!std::strcmp(command, "Join")) {
                char text[64] = {}, line[64] = {};
                addresses->GetText(text, sizeof(text));
                if(addresses->GetTextLength() > 21 || !endpoint(text, line, sizeof(line))) {
                    status->SetText(russian ? L"Укажите IPv4, например 192.168.1.5:27015" : L"Enter an IPv4 address, e.g. 192.168.1.5:27015");
                    return;
                }
                bms_lan_stop();
                engine->ClientCmd_Unrestricted(line);
                Close();
            } else {
                Frame::OnCommand(command);
            }
        }

    private:
        vgui::ComboBox* addresses  = {};
        vgui::Label*    status     = {};
        uint64_t        seen[32]   = {};
        unsigned        total      = {};
        unsigned        attempts   = {};
        uint32_t        nonce      = {};
        double          nextSearch = {};
        bool            russian    = {};

        void     scan()                                                       {
            addresses->DeleteAllItems();
            addresses->SetText("");
            status->SetText(russian ? L"Поиск серверов…" : L"Searching for servers…");
            total      = 0;
            attempts   = 0;
            nextSearch = 0;
            nonce      = uint32_t(uint64_t(Plat_FloatTime() * 1000000.));
        }
    };
}

void BmsOpenLan(vgui::Panel* parent) {
    static vgui::DHANDLE<LanDialog> dialog;
    if(!dialog.Get()) {
        dialog = new LanDialog(parent);
    }
    dialog->MoveToCenterOfScreen();
    dialog->Activate();
}

void BmsUpdateLan()                  {
    static double next = 0;
    const auto    now  = Plat_FloatTime();
    if(now < next) {
        return;
    }
    next = now + 0.1;
    auto* channel = engine->GetNetChannelInfo();
    if(!channel || !channel->IsLoopback() || !engine->IsInGame() || engine->IsLevelMainMenuBackground() || engine->GetMaxClients() <= 1) {
        bms_lan_host(0);
        return;
    }
    static ConVarRef port("hostport");
    static ConVarRef lan("sv_lan");
    bms_lan_host(lan.IsValid() && lan.GetBool() && port.IsValid() ? port.GetInt() : 0);
}
