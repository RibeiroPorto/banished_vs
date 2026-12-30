#pragma once

#include "asset/sound_buffer.h"

#include <memory>
#include <vector>

namespace bani::audio {

// Native Windows XAudio2 audio engine supporting Banished's xWMA (0x0161) and PCM buffers.
class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    bool initialize();
    void shutdown();
    bool is_initialized() const;

    // Plays a SoundBuffer (keeps an internal copy of the buffer data while playing).
    bool play_sound(const asset::SoundBuffer& sound, bool loop = false, float volume = 0.7f);

    // Stops all currently playing voices.
    void stop_all();

    // Cleans up finished one-shot voices.
    void update();

    size_t active_voice_count() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace bani::audio
