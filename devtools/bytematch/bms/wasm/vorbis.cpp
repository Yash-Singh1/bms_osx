#include <algorithm>
#include <cstdint>
#include <vector>

#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PULLDATA_API
#define STB_VORBIS_MAX_CHANNELS 2
#include <stb/stb_vorbis.c>

#include "vaudio/ivaudio.h"
#include "tier1/interface.h"

namespace {
    class VorbisStream final : public IAudioStream {
    public:
        ~VorbisStream() override {
            stb_vorbis_close(decoder);
        }

        bool         open(IAudioStreamEvent* event)                     {
            source = event;
            while(source && refill()) {
                int error = {};
                decoder = stb_vorbis_open_pushdata(input.data(), int(input.size()), &consumed, &error, nullptr);
                if(decoder) {
                    info = stb_vorbis_get_info(decoder);
                    return info.channels == 1 || info.channels == 2;
                }
                if(error != VORBIS_need_more_data) {
                    break;
                }
                consumed = 0;
            }
            return false;
        }

        int          Decode(void* output, unsigned bytes)      override {
            auto*          dest    = static_cast<int16_t*>(output);
            const unsigned stride  = sizeof(int16_t) * info.channels;
            unsigned       written = {};
            while(written + stride <= bytes) {
                if(index == samples) {
                    index = 0;
                    if(!nextFrame()) {
                        break;
                    }
                }
                if(skip) {
                    const unsigned count = std::min(skip, unsigned(samples - index));
                    index    += count;
                    position += count;
                    skip     -= count;
                    continue;
                }
                for(int ch = 0; ch < info.channels; ++ch) {
                    const float value = pcm[ch][index] * 32768.f;
                    *dest++ = int16_t(std::max(-32768.f, std::min(32767.f, value)));
                }
                ++index;
                ++position;
                written += stride;
            }
            return int(written);
        }

        // the original VAudio interface reports eight times the channel count here.
        int          GetOutputBits()                           override { return info.channels * 8; }
        int          GetOutputRate()                           override { return int(info.sample_rate); }
        int          GetOutputChannels()                       override { return info.channels; }
        unsigned     GetPosition()                             override { return position; }
        void         SetPosition(unsigned frame)               override { skip = frame > position ? frame - position : 0; }

    private:
        IAudioStreamEvent*   source   = {};
        stb_vorbis*          decoder  = {};
        stb_vorbis_info      info     = {};
        std::vector<uint8_t> input    = {};
        int                  consumed = {};
        bool                 started  = {};
        float**              pcm      = {};
        int                  samples  = {};
        int                  index    = {};
        unsigned             position = {};
        unsigned             skip     = {};

        bool refill()    {
            // retain the incomplete packet, including headers spanning several reads.
            constexpr int chunk = 4096;
            input.erase(input.begin(), input.begin() + consumed);
            consumed = 0;
            const auto used = input.size();
            if(used > (256u << 10) - chunk) {
                return false;
            }
            input.resize(used + chunk);
            const int count = source->StreamRequestData(input.data() + used, chunk, started ? -1 : 0);
            started = true;
            input.resize(used + (count > 0 && count <= chunk ? count : 0));
            return input.size() > used;
        }

        bool nextFrame() {
            for(;;) {
                int       channels = {};
                const int used     = stb_vorbis_decode_frame_pushdata(decoder, input.data() + consumed, int(input.size()) - consumed, &channels, &pcm, &samples);
                consumed += used;
                if(samples) {
                    return channels == info.channels;
                }
                if(!used && !refill()) {
                    return false;
                }
            }
        }
    };

    class VorbisAudio final : public IVAudio {
    public:
        IAudioStream* CreateMP3StreamDecoder(IAudioStreamEvent* event) override {
            auto* stream = new VorbisStream;
            if(!stream->open(event)) {
                delete stream;
                return nullptr;
            }
            return stream;
        }

        void          DestroyMP3StreamDecoder(IAudioStream* stream)    override {
            delete stream;
        }
    };
}

EXPOSE_INTERFACE(VorbisAudio, IVAudio, VAUDIO_INTERFACE_VERSION);
