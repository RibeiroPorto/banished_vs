#pragma once

#include "io/virtual_fs.h"
#include "math/math3d.h"

#include <cstdint>
#include <string>
#include <vector>

namespace bani::asset {

constexpr uint32_t TYPE_HASH_ANIMATION_GROUP = 0x99A746DFu;

struct BoneTransform {
    float q[4]{0.0f, 0.0f, 0.0f, 1.0f}; // quaternion (x, y, z, w)
    math::Vec3 pos;
};

struct AnimationClip {
    std::string name;
    std::string mesh_name;
    std::string source_name;
    int32_t start_frame = 0;
    int32_t end_frame = 0;
    float rate = 15.0f;
    bool looping = false;
    int32_t frame_count = 0;
    float fps = 15.0f;
    float frame_duration = 0.0f;
    int32_t bone_count = 0;
    std::vector<BoneTransform> transforms; // [frame * bone_count + bone]

    float duration_seconds() const {
        return (fps > 0.0f && frame_count > 1) ? static_cast<float>(frame_count - 1) / fps : 0.0f;
    }

    // Evaluates interpolated bone poses at `time_sec` (matching Graphics::Animation::GetPoseAtTime).
    bool sample_pose(float time_sec, std::vector<BoneTransform>& out_pose) const;
};

class AnimationGroup {
public:
    bool load_from_bytes(const std::vector<uint8_t>& crs_data);
    bool load(const io::VirtualFS& vfs, const std::string& virtual_path);

    const std::vector<AnimationClip>& clips() const { return clips_; }
    const AnimationClip* find_clip(const std::string& name) const;

private:
    std::vector<AnimationClip> clips_;
};

} // namespace bani::asset
