#pragma once

#include <cmath>
#include <cstring>

namespace bani::math {

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
};

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }

    static float dot(const Vec3& a, const Vec3& b) {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    }

    static Vec3 cross(const Vec3& a, const Vec3& b) {
        return {
            a.y * b.z - a.z * b.y,
            a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x,
        };
    }

    float length() const {
        return std::sqrt(x * x + y * y + z * z);
    }

    Vec3 normalized() const {
        const float len = length();
        if (len > 1e-6f) {
            return {x / len, y / len, z / len};
        }
        return {0.0f, 0.0f, 1.0f};
    }
};

struct Vec4 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 0.0f;
};

// Row-major 4x4 matrix (transposed when uploaded to HLSL column-major cbuffer).
struct Mat4 {
    float m[4][4]{};

    static Mat4 identity() {
        Mat4 r{};
        r.m[0][0] = r.m[1][1] = r.m[2][2] = r.m[3][3] = 1.0f;
        return r;
    }

    static Mat4 translation(float x, float y, float z) {
        Mat4 r = identity();
        r.m[3][0] = x;
        r.m[3][1] = y;
        r.m[3][2] = z;
        return r;
    }

    static Mat4 rotation_z(float radians) {
        Mat4 r = identity();
        const float c = std::cos(radians);
        const float s = std::sin(radians);
        r.m[0][0] = c;  r.m[0][1] = s;
        r.m[1][0] = -s; r.m[1][1] = c;
        return r;
    }

    static Mat4 scale(float s) {
        Mat4 r{};
        r.m[0][0] = r.m[1][1] = r.m[2][2] = s;
        r.m[3][3] = 1.0f;
        return r;
    }

    // Builds row-vector rigid transform matching Banished's Quaternion-to-Matrix convention (p' = p * M).
    static Mat4 from_quat_translation(const float q[4], const Vec3& t) {
        const float x = q[0], y = q[1], z = q[2], w = q[3];
        const float xx = x * x, yy = y * y, zz = z * z;
        const float xy = x * y, xz = x * z, yz = y * z;
        const float wx = w * x, wy = w * y, wz = w * z;

        Mat4 r = identity();
        r.m[0][0] = 1.0f - 2.0f * (yy + zz);
        r.m[0][1] = 2.0f * (xy - wz);
        r.m[0][2] = 2.0f * (xz + wy);

        r.m[1][0] = 2.0f * (xy + wz);
        r.m[1][1] = 1.0f - 2.0f * (xx + zz);
        r.m[1][2] = 2.0f * (yz - wx);

        r.m[2][0] = 2.0f * (xz - wy);
        r.m[2][1] = 2.0f * (yz + wx);
        r.m[2][2] = 1.0f - 2.0f * (xx + yy);

        r.m[3][0] = t.x;
        r.m[3][1] = t.y;
        r.m[3][2] = t.z;
        return r;
    }

    // Inverts a rigid (orthonormal rotation + translation) matrix.
    static Mat4 invert_rigid(const Mat4& a) {
        Mat4 r = identity();
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) {
                r.m[i][j] = a.m[j][i];
            }
        }
        const Vec3 t{a.m[3][0], a.m[3][1], a.m[3][2]};
        r.m[3][0] = -(t.x * r.m[0][0] + t.y * r.m[1][0] + t.z * r.m[2][0]);
        r.m[3][1] = -(t.x * r.m[0][1] + t.y * r.m[1][1] + t.z * r.m[2][1]);
        r.m[3][2] = -(t.x * r.m[0][2] + t.y * r.m[1][2] + t.z * r.m[2][2]);
        return r;
    }

    static Mat4 multiply(const Mat4& a, const Mat4& b) {
        Mat4 r{};
        for (int i = 0; i < 4; ++i) {
            for (int j = 0; j < 4; ++j) {
                r.m[i][j] = a.m[i][0] * b.m[0][j] +
                            a.m[i][1] * b.m[1][j] +
                            a.m[i][2] * b.m[2][j] +
                            a.m[i][3] * b.m[3][j];
            }
        }
        return r;
    }

    static Mat4 transpose(const Mat4& a) {
        Mat4 r{};
        for (int i = 0; i < 4; ++i) {
            for (int j = 0; j < 4; ++j) {
                r.m[i][j] = a.m[j][i];
            }
        }
        return r;
    }

    // Left-handed look-at matrix (Direct3D 11 row-vector convention: p' = p * M).
    static Mat4 look_at_lh(const Vec3& eye, const Vec3& target, const Vec3& up) {
        const Vec3 zaxis = (target - eye).normalized();
        const Vec3 xaxis = Vec3::cross(up, zaxis).normalized();
        const Vec3 yaxis = Vec3::cross(zaxis, xaxis);

        Mat4 r = identity();
        r.m[0][0] = xaxis.x; r.m[0][1] = yaxis.x; r.m[0][2] = zaxis.x;
        r.m[1][0] = xaxis.y; r.m[1][1] = yaxis.y; r.m[1][2] = zaxis.y;
        r.m[2][0] = xaxis.z; r.m[2][1] = yaxis.z; r.m[2][2] = zaxis.z;
        r.m[3][0] = -Vec3::dot(xaxis, eye);
        r.m[3][1] = -Vec3::dot(yaxis, eye);
        r.m[3][2] = -Vec3::dot(zaxis, eye);
        return r;
    }

    // Left-handed orthographic projection for Direct3D 11 depth [0, 1] (used by Shadow Map).
    static Mat4 ortho_lh(float width, float height, float znear, float zfar) {
        Mat4 r{};
        r.m[0][0] = 2.0f / width;
        r.m[1][1] = 2.0f / height;
        r.m[2][2] = 1.0f / (zfar - znear);
        r.m[3][2] = -znear / (zfar - znear);
        r.m[3][3] = 1.0f;
        return r;
    }

    // Left-handed perspective projection for Direct3D 11 depth [0, 1].
    static Mat4 perspective_lh(float fov_y_rad, float aspect, float znear, float zfar) {
        const float ys = 1.0f / std::tan(fov_y_rad * 0.5f);
        const float xs = ys / aspect;
        const float q = zfar / (zfar - znear);

        Mat4 r{};
        r.m[0][0] = xs;
        r.m[1][1] = ys;
        r.m[2][2] = q;
        r.m[2][3] = 1.0f;
        r.m[3][2] = -znear * q;
        return r;
    }

    // Computes a world-space ray direction from screen pixel (mx, my) using camera basis.
    static Vec3 screen_ray_dir(float mx, float my, float screen_w, float screen_h,
                               float fov_y_rad, const Vec3& eye, const Vec3& target, const Vec3& up) {
        const float aspect = screen_w / screen_h;
        const float ndc_x = (2.0f * mx / screen_w) - 1.0f;
        const float ndc_y = 1.0f - (2.0f * my / screen_h);
        const float tan_half = std::tan(fov_y_rad * 0.5f);

        const Vec3 fwd = (target - eye).normalized();
        const Vec3 right = Vec3::cross(up, fwd).normalized();
        const Vec3 cam_up = Vec3::cross(fwd, right);

        return (fwd + right * (ndc_x * aspect * tan_half) + cam_up * (ndc_y * tan_half)).normalized();
    }

    // Projects a 3D world position to 2D screen pixels using a row-vector view_proj matrix.
    static bool world_to_screen(const Vec3& p, const Mat4& vp, float screen_w, float screen_h,
                                float& out_x, float& out_y) {
        const float cx = p.x * vp.m[0][0] + p.y * vp.m[1][0] + p.z * vp.m[2][0] + vp.m[3][0];
        const float cy = p.x * vp.m[0][1] + p.y * vp.m[1][1] + p.z * vp.m[2][1] + vp.m[3][1];
        const float cz = p.x * vp.m[0][2] + p.y * vp.m[1][2] + p.z * vp.m[2][2] + vp.m[3][2];
        const float cw = p.x * vp.m[0][3] + p.y * vp.m[1][3] + p.z * vp.m[2][3] + vp.m[3][3];
        if (cw <= 0.05f) return false;
        const float inv_w = 1.0f / cw;
        const float ndc_x = cx * inv_w;
        const float ndc_y = cy * inv_w;
        const float ndc_z = cz * inv_w;
        if (ndc_z < 0.0f || ndc_z > 1.0f) return false;
        out_x = (ndc_x * 0.5f + 0.5f) * screen_w;
        out_y = (0.5f - ndc_y * 0.5f) * screen_h;
        return true;
    }
};

// 6-plane View Frustum extracted from row-vector D3D11 view_proj matrix (Gribb-Hartmann).
struct Frustum {
    Vec4 planes[6]{};

    static Frustum from_view_proj(const Mat4& vp) {
        Frustum f{};
        // Left: col3 + col0
        f.planes[0] = {vp.m[0][3] + vp.m[0][0], vp.m[1][3] + vp.m[1][0], vp.m[2][3] + vp.m[2][0], vp.m[3][3] + vp.m[3][0]};
        // Right: col3 - col0
        f.planes[1] = {vp.m[0][3] - vp.m[0][0], vp.m[1][3] - vp.m[1][0], vp.m[2][3] - vp.m[2][0], vp.m[3][3] - vp.m[3][0]};
        // Bottom: col3 + col1
        f.planes[2] = {vp.m[0][3] + vp.m[0][1], vp.m[1][3] + vp.m[1][1], vp.m[2][3] + vp.m[2][1], vp.m[3][3] + vp.m[3][1]};
        // Top: col3 - col1
        f.planes[3] = {vp.m[0][3] - vp.m[0][1], vp.m[1][3] - vp.m[1][1], vp.m[2][3] - vp.m[2][1], vp.m[3][3] - vp.m[3][1]};
        // Near (D3D11 z >= 0): col2
        f.planes[4] = {vp.m[0][2], vp.m[1][2], vp.m[2][2], vp.m[3][2]};
        // Far (D3D11 z <= w): col3 - col2
        f.planes[5] = {vp.m[0][3] - vp.m[0][2], vp.m[1][3] - vp.m[1][2], vp.m[2][3] - vp.m[2][2], vp.m[3][3] - vp.m[3][2]};

        for (int i = 0; i < 6; ++i) {
            const float len = std::sqrt(f.planes[i].x * f.planes[i].x +
                                        f.planes[i].y * f.planes[i].y +
                                        f.planes[i].z * f.planes[i].z);
            if (len > 1e-6f) {
                f.planes[i].x /= len;
                f.planes[i].y /= len;
                f.planes[i].z /= len;
                f.planes[i].w /= len;
            }
        }
        return f;
    }

    bool intersects_sphere(const Vec3& center, float radius) const {
        for (int i = 0; i < 6; ++i) {
            const float dist = planes[i].x * center.x + planes[i].y * center.y + planes[i].z * center.z + planes[i].w;
            if (dist < -radius) return false;
        }
        return true;
    }
};

} // namespace bani::math
