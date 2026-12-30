#include "audio/audio_engine.h"

#include <windows.h>
#include <mmreg.h>
#include <xaudio2.h>

#include <algorithm>
#include <cstring>

namespace bani::audio {

struct ActiveVoice {
    IXAudio2SourceVoice* voice = nullptr;
    std::vector<uint8_t> audio_data;
    std::vector<uint32_t> wma_packets;
};

struct AudioEngine::Impl {
    bool com_init = false;
    IXAudio2* xaudio = nullptr;
    IXAudio2MasteringVoice* mastering = nullptr;
    std::vector<std::unique_ptr<ActiveVoice>> voices;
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

bool AudioEngine::play_sound(const asset::SoundBuffer& sound, bool loop, float volume) {
    if (!is_initialized()) return false;
    if (sound.audio_data().empty()) return false;

    update();

    WAVEFORMATEXTENSIBLE wfx{};
    static_assert(sizeof(WAVEFORMATEXTENSIBLE) == 40, "Expected 40-byte WAVEFORMATEXTENSIBLE");
    std::memcpy(&wfx, sound.raw_wave_format_extensible().data(), sizeof(wfx));

    auto av = std::make_unique<ActiveVoice>();
    av->audio_data = sound.audio_data();
    av->wma_packets = sound.wma_decoded_packet_bytes();

    HRESULT hr = impl_->xaudio->CreateSourceVoice(&av->voice, reinterpret_cast<const WAVEFORMATEX*>(&wfx));
    if (FAILED(hr) || !av->voice) {
        return false;
    }

    av->voice->SetVolume(volume);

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

    impl_->voices.push_back(std::move(av));
    return true;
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
