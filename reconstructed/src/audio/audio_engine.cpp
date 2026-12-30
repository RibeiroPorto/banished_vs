#include "audio/audio_engine.h"

#include <windows.h>
#include <mmreg.h>
#include <xaudio2.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace bani::audio {

struct ActiveVoice {
    IXAudio2SourceVoice* voice = nullptr;
    std::vector<uint8_t> audio_data;
    std::vector<uint32_t> wma_packets;
    AudioChannel channel = AudioChannel::Sfx;
    float base_volume = 0.7f;
    std::string tag;
};

struct AudioEngine::Impl {
    bool com_init = false;
    IXAudio2* xaudio = nullptr;
    IXAudio2MasteringVoice* mastering = nullptr;
    float volumes[4] = {1.0f, 0.38f, 0.75f, 0.55f};
    std::vector<std::unique_ptr<ActiveVoice>> voices;

    float effective_volume(AudioChannel ch, float base_vol) const {
        const float m = std::clamp(volumes[0], 0.0f, 1.0f);
        const float c = std::clamp(volumes[static_cast<size_t>(ch)], 0.0f, 1.0f);
        return std::clamp(m * c * base_vol, 0.0f, 1.5f);
    }

    void refresh_all_volumes() {
        for (auto& av : voices) {
            if (av && av->voice) {
                av->voice->SetVolume(effective_volume(av->channel, av->base_volume));
            }
        }
    }

    bool start_voice(const asset::SoundBuffer& sound,
                     AudioChannel channel,
                     bool loop,
                     float base_volume,
                     const std::string& tag) {
        if (!xaudio || !mastering || sound.audio_data().empty()) return false;

        WAVEFORMATEXTENSIBLE wfx{};
        static_assert(sizeof(WAVEFORMATEXTENSIBLE) == 40, "Expected 40-byte WAVEFORMATEXTENSIBLE");
        std::memcpy(&wfx, sound.raw_wave_format_extensible().data(), sizeof(wfx));

        auto av = std::make_unique<ActiveVoice>();
        av->audio_data = sound.audio_data();
        av->wma_packets = sound.wma_decoded_packet_bytes();
        av->channel = channel;
        av->base_volume = base_volume;
        av->tag = tag;

        HRESULT hr = xaudio->CreateSourceVoice(&av->voice, reinterpret_cast<const WAVEFORMATEX*>(&wfx));
        if (FAILED(hr) || !av->voice) {
            return false;
        }

        av->voice->SetVolume(effective_volume(channel, base_volume));

        XAUDIO2_BUFFER buf{};
        buf.AudioBytes = static_cast<UINT32>(av->audio_data.size());
        buf.pAudioData = av->audio_data.data();
        buf.Flags = XAUDIO2_END_OF_STREAM;
        if (loop) {
            buf.LoopCount = XAUDIO2_LOOP_INFINITE;
        }

        if (wfx.Format.wFormatTag == 0x0161 && !av->wma_packets.empty()) {
            XAUDIO2_BUFFER_WMA wma{};
            wma.pDecodedPacketCumulativeBytes = av->wma_packets.data();
            wma.PacketCount = static_cast<UINT32>(av->wma_packets.size());
            hr = av->voice->SubmitSourceBuffer(&buf, &wma);
        } else {
            hr = av->voice->SubmitSourceBuffer(&buf, nullptr);
        }

        if (FAILED(hr)) {
            av->voice->DestroyVoice();
            return false;
        }

        hr = av->voice->Start(0);
        if (FAILED(hr)) {
            av->voice->DestroyVoice();
            return false;
        }

        voices.push_back(std::move(av));
        return true;
    }
};

AudioEngine::AudioEngine() : impl_(std::make_unique<Impl>()) {}

AudioEngine::~AudioEngine() {
    shutdown();
}

bool AudioEngine::initialize() {
    if (impl_->xaudio) return true;

    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (SUCCEEDED(hr)) {
        impl_->com_init = true;
    }

    hr = XAudio2Create(&impl_->xaudio, 0, XAUDIO2_DEFAULT_PROCESSOR);
    if (FAILED(hr) || !impl_->xaudio) {
        shutdown();
        return false;
    }

    hr = impl_->xaudio->CreateMasteringVoice(&impl_->mastering);
    if (FAILED(hr) || !impl_->mastering) {
        shutdown();
        return false;
    }
    return true;
}

void AudioEngine::shutdown() {
    stop_all();
    if (impl_->mastering) {
        impl_->mastering->DestroyVoice();
        impl_->mastering = nullptr;
    }
    if (impl_->xaudio) {
        impl_->xaudio->Release();
        impl_->xaudio = nullptr;
    }
    if (impl_->com_init) {
        CoUninitialize();
        impl_->com_init = false;
    }
}

bool AudioEngine::is_initialized() const {
    return impl_->xaudio != nullptr && impl_->mastering != nullptr;
}

void AudioEngine::set_channel_volume(AudioChannel channel, float volume) {
    impl_->volumes[static_cast<size_t>(channel)] = std::clamp(volume, 0.0f, 1.0f);
    impl_->refresh_all_volumes();
}

float AudioEngine::channel_volume(AudioChannel channel) const {
    return impl_->volumes[static_cast<size_t>(channel)];
}

bool AudioEngine::play_sound(const asset::SoundBuffer& sound, bool loop, float volume) {
    if (!is_initialized()) return false;
    update();
    return impl_->start_voice(sound, AudioChannel::Sfx, loop, volume, "");
}

bool AudioEngine::play_ui(const asset::SoundBuffer& sound, float volume) {
    if (!is_initialized()) return false;
    update();
    if (impl_->voices.size() > 24) return false;
    return impl_->start_voice(sound, AudioChannel::Sfx, false, volume, "");
}

bool AudioEngine::play_sfx_3d(const asset::SoundBuffer& sound, float distance, float max_dist, float base_volume) {
    if (!is_initialized()) return false;
    if (distance >= max_dist || max_dist <= 0.1f) return false;
    update();
    // Cap concurrent untagged one-shot SFX to avoid voice flooding in large villages
    size_t untagged = 0;
    for (const auto& av : impl_->voices) {
        if (av && av->tag.empty()) ++untagged;
    }
    if (untagged >= 12) return false;

    const float t = std::clamp(1.0f - (distance / max_dist), 0.0f, 1.0f);
    const float atten = t * t; // smooth quadratic rolloff
    if (atten < 0.03f) return false;
    return impl_->start_voice(sound, AudioChannel::Sfx, false, base_volume * atten, "");
}

bool AudioEngine::play_tagged(const std::string& tag,
                              const asset::SoundBuffer& sound,
                              AudioChannel channel,
                              bool loop,
                              float base_volume) {
    if (!is_initialized() || tag.empty()) return false;
    update();
    stop_tagged(tag);
    return impl_->start_voice(sound, channel, loop, base_volume, tag);
}

void AudioEngine::set_tagged_volume(const std::string& tag, float base_volume) {
    for (auto& av : impl_->voices) {
        if (av && av->voice && av->tag == tag) {
            av->base_volume = std::clamp(base_volume, 0.0f, 1.5f);
            av->voice->SetVolume(impl_->effective_volume(av->channel, av->base_volume));
        }
    }
}

void AudioEngine::stop_tagged(const std::string& tag) {
    impl_->voices.erase(
        std::remove_if(impl_->voices.begin(), impl_->voices.end(),
                       [&tag](std::unique_ptr<ActiveVoice>& av) {
                           if (av && av->tag == tag) {
                               if (av->voice) {
                                   av->voice->Stop(0);
                                   av->voice->FlushSourceBuffers();
                                   av->voice->DestroyVoice();
                                   av->voice = nullptr;
                               }
                               return true;
                           }
                           return false;
                       }),
        impl_->voices.end());
}

bool AudioEngine::is_tagged_playing(const std::string& tag) const {
    for (const auto& av : impl_->voices) {
        if (av && av->voice && av->tag == tag) {
            XAUDIO2_VOICE_STATE st{};
            av->voice->GetState(&st);
            if (st.BuffersQueued > 0) return true;
        }
    }
    return false;
}

void AudioEngine::stop_all() {
    for (auto& av : impl_->voices) {
        if (av && av->voice) {
            av->voice->Stop(0);
            av->voice->FlushSourceBuffers();
            av->voice->DestroyVoice();
            av->voice = nullptr;
        }
    }
    impl_->voices.clear();
}

void AudioEngine::update() {
    impl_->voices.erase(
        std::remove_if(impl_->voices.begin(), impl_->voices.end(),
                       [](std::unique_ptr<ActiveVoice>& av) {
                           if (!av || !av->voice) return true;
                           XAUDIO2_VOICE_STATE st{};
                           av->voice->GetState(&st);
                           if (st.BuffersQueued == 0) {
                               av->voice->DestroyVoice();
                               av->voice = nullptr;
                               return true;
                           }
                           return false;
                       }),
        impl_->voices.end());
}

size_t AudioEngine::active_voice_count() const {
    return impl_->voices.size();
}

} // namespace bani::audio
