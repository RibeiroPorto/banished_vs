#include "asset/animation_group.h"
#include "io/crs_reader.h"

#include <algorithm>
#include <cmath>

namespace bani::asset {

bool AnimationClip::sample_pose(float time_sec, std::vector<BoneTransform>& out_pose) const {
    if (frame_count <= 0 || bone_count <= 0) return false;
    if (transforms.size() < static_cast<size_t>(frame_count) * static_cast<size_t>(bone_count)) {
        return false;
    }

    float t = time_sec * fps;
    if (looping && frame_count > 1) {
        t = std::fmod(t, static_cast<float>(frame_count - 1));
        if (t < 0.0f) t += static_cast<float>(frame_count - 1);
    } else {
        t = std::clamp(t, 0.0f, static_cast<float>(frame_count - 1));
    }

    const int f0 = std::clamp(static_cast<int>(std::floor(t)), 0, frame_count - 1);
    const int f1 = std::min(f0 + 1, frame_count - 1);
    const float alpha = t - static_cast<float>(f0);

    out_pose.resize(static_cast<size_t>(bone_count));
    for (int b = 0; b < bone_count; ++b) {
        const auto& a = transforms[static_cast<size_t>(f0) * static_cast<size_t>(bone_count) + static_cast<size_t>(b)];
        const auto& c = transforms[static_cast<size_t>(f1) * static_cast<size_t>(bone_count) + static_cast<size_t>(b)];
        auto& dst = out_pose[static_cast<size_t>(b)];

        // NLERP quaternion with shortest-arc hemisphere check
        float dot = a.q[0] * c.q[0] + a.q[1] * c.q[1] + a.q[2] * c.q[2] + a.q[3] * c.q[3];
        const float sign = (dot < 0.0f) ? -1.0f : 1.0f;
        float qlen2 = 0.0f;
        for (int k = 0; k < 4; ++k) {
            dst.q[k] = a.q[k] * (1.0f - alpha) + (c.q[k] * sign) * alpha;
            qlen2 += dst.q[k] * dst.q[k];
        }
        const float inv = (qlen2 > 1e-8f) ? (1.0f / std::sqrt(qlen2)) : 1.0f;
        for (int k = 0; k < 4; ++k) dst.q[k] *= inv;

        dst.pos = {
            a.pos.x + (c.pos.x - a.pos.x) * alpha,
            a.pos.y + (c.pos.y - a.pos.y) * alpha,
            a.pos.z + (c.pos.z - a.pos.z) * alpha,
        };
    }
    return true;
}

bool AnimationGroup::load_from_bytes(const std::vector<uint8_t>& crs_data) {
    clips_.clear();
    io::CrsHeader hdr;
    if (!io::parse_crs_header(crs_data, hdr)) return false;
    if (hdr.concrete_type_hash != TYPE_HASH_ANIMATION_GROUP) return false;

    io::BinaryReader r(crs_data.data() + hdr.body_offset, hdr.body_size);
    int32_t anim_count = 0;
    if (!r.read(anim_count) || anim_count < 0 || anim_count > 512) return false;

    clips_.resize(static_cast<size_t>(anim_count));
    for (int32_t i = 0; i < anim_count; ++i) {
        auto& c = clips_[static_cast<size_t>(i)];
        int32_t inst_cnt = 0, meta_bones = 0;
        bool is_inst = false;
        if (!r.read_string(c.name) ||
            !r.read_string(c.mesh_name) ||
            !r.read_string(c.source_name) ||
            !r.read(c.start_frame) ||
            !r.read(c.end_frame) ||
            !r.read(c.rate) ||
            !r.read_bool(c.looping) ||
            !r.read(inst_cnt) ||
            !r.read(meta_bones) ||
            !r.read_bool(is_inst)) {
            return false;
        }

        // Animation events array (0x59790 in Graphics::Animation::Serialize)
        int32_t ev_cnt = 0;
        if (!r.read(ev_cnt) || ev_cnt < 0 || ev_cnt > 1024) return false;
        for (int32_t e = 0; e < ev_cnt; ++e) {
            int32_t ev_frame = 0;
            bool has_ref = false;
            std::string ev_ref;
            if (!r.read(ev_frame) || !r.read_bool(has_ref)) return false;
            if (has_ref && !r.read_string(ev_ref)) return false;
        }

        // Frame metadata & keyframe transforms (0xfaed2..0xfaf29)
        int32_t total_transforms = 0;
        if (!r.read(c.frame_count) ||
            !r.read(c.fps) ||
            !r.read(c.frame_duration) ||
            !r.read(c.bone_count) ||
            !r.read(total_transforms)) {
            return false;
        }
        if (total_transforms < 0 || total_transforms > 2000000) return false;

        c.transforms.resize(static_cast<size_t>(total_transforms));
        if (total_transforms > 0 &&
            !r.read_bytes(c.transforms.data(), static_cast<size_t>(total_transforms) * sizeof(BoneTransform))) {
            return false;
        }

        int64_t length_ticks = 0;
        if (!r.read(length_ticks)) return false;
    }

    return true;
}

bool AnimationGroup::load(const io::VirtualFS& vfs, const std::string& virtual_path) {
    std::vector<uint8_t> data;
    if (!vfs.read_file(virtual_path, data)) return false;
    return load_from_bytes(data);
}

const AnimationClip* AnimationGroup::find_clip(const std::string& name) const {
    for (const auto& c : clips_) {
        if (c.name == name) return &c;
    }
    return nullptr;
}

} // namespace bani::asset
