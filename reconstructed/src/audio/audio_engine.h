#pragma once

#include "asset/sound_buffer.h"

#include <memory>
#include <string>
#include <vector>

namespace bani::audio {

enum class AudioChannel : uint8_t {
    Master = 0,
    Music = 1,
    Sfx = 2,
    Ambient = 3,
};

// Native Windows XAudio2 audio engine supporting Banished's xWMA (0x0161) and PCM buffers,
// per-channel volume mixing, tagged persistent streams (music/ambient), and 3D positional SFX.
class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    bool initialize();
    void shutdown();
    bool is_initialized() const;

    // Channel volume controls [0.0 .. 1.0].
    void set_channel_volume(AudioChannel channel, float volume);
    float channel_volume(AudioChannel channel) const;

    // Plays a SoundBuffer on the SFX channel (keeps an internal copy of the buffer data while playing).
    bool play_sound(const asset::SoundBuffer& sound, bool loop = false, float volume = 0.7f);

    // Plays a UI one-shot sound on the SFX channel (non-attenuated).
    bool play_ui(const asset::SoundBuffer& sound, float volume = 0.60f);

    // Plays a 3D distance-attenuated one-shot SFX (tools, animals, tree falls).
    bool play_sfx_3d(const asset::SoundBuffer& sound, float distance, float max_dist = 34.0f, float base_volume = 0.65f);

    // Plays or replaces a named persistent voice (e.g., "music", "ambient_river", "ambient_wind", "ambient_crowd").
    bool play_tagged(const std::string& tag,
                     const asset::SoundBuffer& sound,
                     AudioChannel channel,
                     bool loop = false,
                     float base_volume = 1.0f);

    // Updates the gain [0.0 .. 1.0] of an active tagged voice (scaled by channel & master volume).
    void set_tagged_volume(const std::string& tag, float base_volume);
    void stop_tagged(const std::string& tag);
    bool is_tagged_playing(const std::string& tag) const;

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
