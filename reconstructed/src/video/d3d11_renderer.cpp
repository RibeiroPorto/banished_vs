#include "video/d3d11_renderer.h"

#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>

#include <algorithm>
#include <cstring>
#include <vector>

namespace bani::video {

namespace {

struct Vertex2D {
    float x, y;
    float u, v;
    float r, g, b, a;
};

constexpr uint32_t MAX_SKIN_BONES = 64;
constexpr UINT SHADOW_MAP_SIZE = 2048;
constexpr size_t MAX_PARTICLE_BATCH = 256;

struct alignas(16) FrameCB3D {
    math::Mat4 world;
    math::Mat4 view_proj;
    math::Mat4 light_view_proj;
    math::Vec4 sun_dir;
    math::Vec4 cam_right;
    math::Vec4 cam_up;
    math::Vec4 fog_color;   // rgb = fog color, a = max fog opacity
    math::Vec4 env_params;  // x = time, y = snow_amount, z = fog_start, w = inv_fog_range
    math::Vec4 flags;       // x = use_ao, y = use_skin, z = use_billboard, w = use_roof_snow
    math::Vec4 tint;
};

struct VertexParticle3D {
    float x, y, z;
    float u, v;
    float r, g, b, a;
};

struct alignas(16) BoneCB3D {
    math::Mat4 bones[MAX_SKIN_BONES];
};

constexpr const char* SHADER_2D_SRC = R"HLSL(
struct VSIn {
    float2 pos : POSITION;
    float2 uv  : TEXCOORD0;
    float4 col : COLOR0;
};
struct PSIn {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
    float4 col : COLOR0;
};
PSIn VSMain(VSIn i) {
    PSIn o;
    o.pos = float4(i.pos, 0.0f, 1.0f);
    o.uv  = i.uv;
    o.col = i.col;
    return o;
}
Texture2D    gTex : register(t0);
SamplerState gSmp : register(s0);
float4 PSMain(PSIn i) : SV_TARGET {
    return gTex.Sample(gSmp, i.uv) * i.col;
}
)HLSL";

constexpr const char* SHADER_3D_SRC = R"HLSL(
cbuffer FrameCB : register(b0) {
    float4x4 gWorld;
    float4x4 gViewProj;
    float4x4 gLightVP;
    float4   gSunDir;
    float4   gCamRight;
    float4   gCamUp;
    float4   gFogColor;
    float4   gEnvParams; // x=time, y=snow_amount, z=fog_start, w=inv_fog_range
    float4   gFlags;     // x=use_ao, y=use_skin, z=use_billboard, w=use_roof_snow
    float4   gTint;
};

cbuffer BoneCB : register(b1) {
    float4x4 gBones[64];
};

struct VSIn3D {
    float3 pos       : POSITION;
    float3 norm      : NORMAL;
    float2 uvD       : TEXCOORD0;
    float2 uvAO      : TEXCOORD1;
    float2 billboard : TEXCOORD2;
    float4 weights   : BLENDWEIGHT;
    uint4  indices   : BLENDINDICES;
};

struct PSIn3D {
    float4 pos       : SV_POSITION;
    float3 norm      : NORMAL;
    float2 uvD       : TEXCOORD0;
    float2 uvAO      : TEXCOORD1;
    float3 worldPos  : TEXCOORD2;
    float  fogAmt    : TEXCOORD3;
    float4 shadowPos : TEXCOORD4;
};

PSIn3D VSMain3D(VSIn3D i) {
    PSIn3D o;
    float3 localPos = i.pos;
    float3 localNorm = i.norm;

    if (gFlags.y > 0.5f) {
        float4 p = float4(localPos, 1.0f);
        float4 n = float4(localNorm, 0.0f);
        uint i0 = min(i.indices.x, 63u);
        uint i1 = min(i.indices.y, 63u);
        uint i2 = min(i.indices.z, 63u);
        uint i3 = min(i.indices.w, 63u);
        float3 sp = mul(p, gBones[i0]).xyz * i.weights.x
                  + mul(p, gBones[i1]).xyz * i.weights.y
                  + mul(p, gBones[i2]).xyz * i.weights.z
                  + mul(p, gBones[i3]).xyz * i.weights.w;
        float3 sn = mul(n, gBones[i0]).xyz * i.weights.x
                  + mul(n, gBones[i1]).xyz * i.weights.y
                  + mul(n, gBones[i2]).xyz * i.weights.z
                  + mul(n, gBones[i3]).xyz * i.weights.w;
        localPos = sp;
        localNorm = (dot(sn, sn) > 1e-6f) ? normalize(sn) : localNorm;
    }

    float4 wp = mul(float4(localPos, 1.0f), gWorld);
    float3 wn = mul(float4(localNorm, 0.0f), gWorld).xyz;

    if (gFlags.z > 0.5f && dot(i.billboard, i.billboard) > 1e-8f) {
        float sx = length(float3(gWorld._11, gWorld._12, gWorld._13));
        float sz = length(float3(gWorld._31, gWorld._32, gWorld._33));
        float2 wind = sin(wp.xy + gEnvParams.x) * 0.025f;
        wp.xyz += gCamRight.xyz * ((i.billboard.x + wind.x) * sx)
                + gCamUp.xyz    * ((i.billboard.y + wind.y) * sz);
        wn = normalize(localPos + float3(0.0f, 0.0f, 4.0f));
    }

    o.worldPos = wp.xyz;
    o.pos  = mul(wp, gViewProj);
    o.norm = (dot(wn, wn) > 1e-6f) ? normalize(wn) : float3(0.0f, 0.0f, 1.0f);
    o.uvD  = i.uvD;
    o.uvAO = i.uvAO;
    o.fogAmt = saturate((o.pos.w - gEnvParams.z) * gEnvParams.w);
    o.shadowPos = mul(wp, gLightVP);
    return o;
}

float4 VSShadow(VSIn3D i) : SV_POSITION {
    float3 localPos = i.pos;
    if (gFlags.y > 0.5f) {
        float4 p = float4(localPos, 1.0f);
        uint i0 = min(i.indices.x, 63u);
        uint i1 = min(i.indices.y, 63u);
        uint i2 = min(i.indices.z, 63u);
        uint i3 = min(i.indices.w, 63u);
        localPos = mul(p, gBones[i0]).xyz * i.weights.x
                 + mul(p, gBones[i1]).xyz * i.weights.y
                 + mul(p, gBones[i2]).xyz * i.weights.z
                 + mul(p, gBones[i3]).xyz * i.weights.w;
    }
    float4 wp = mul(float4(localPos, 1.0f), gWorld);
    if (gFlags.z > 0.5f && dot(i.billboard, i.billboard) > 1e-8f) {
        float sx = length(float3(gWorld._11, gWorld._12, gWorld._13));
        float sz = length(float3(gWorld._31, gWorld._32, gWorld._33));
        wp.xyz += gCamRight.xyz * (i.billboard.x * sx) + gCamUp.xyz * (i.billboard.y * sz);
    }
    return mul(wp, gLightVP);
}

Texture2D              gDiffuse   : register(t0);
Texture2D              gAO        : register(t1);
Texture2D              gSnow      : register(t2);
Texture2D              gShadowMap : register(t6);
SamplerState           gWrapSmp   : register(s0);
SamplerState           gClmpSmp   : register(s1);
SamplerComparisonState gShadowSmp : register(s2);

float SampleShadowPCF(float4 sp) {
    float2 uv = sp.xy * float2(0.5f, -0.5f) + 0.5f;
    float depth = sp.z;
    if (uv.x <= 0.01f || uv.x >= 0.99f || uv.y <= 0.01f || uv.y >= 0.99f || depth <= 0.0f || depth >= 1.0f) {
        return 1.0f;
    }
    float texel = 1.0f / 1024.0f;
    float bias = 0.0022f;
    float acc = 0.0f;
    [unroll] for (int dy = -1; dy <= 1; ++dy) {
        [unroll] for (int dx = -1; dx <= 1; ++dx) {
            acc += gShadowMap.SampleCmpLevelZero(gShadowSmp, uv + float2(dx, dy) * texel, depth - bias);
        }
    }
    return lerp(0.42f, 1.0f, acc * (1.0f / 9.0f));
}

float4 PSMain3D(PSIn3D i) : SV_TARGET {
    float4 diff = gDiffuse.Sample(gWrapSmp, i.uvD);
    if (diff.a < 0.25f) discard;

    float ao = 1.0f;
    if (gFlags.x > 0.5f) {
        ao = gAO.Sample(gClmpSmp, i.uvAO).r;
    }

    float3 n = normalize(i.norm);
    float3 albedo = diff.rgb;

    if (gFlags.w > 0.5f && gEnvParams.y > 0.01f) {
        float3 snowTex = gSnow.Sample(gWrapSmp, i.worldPos.xy * 0.25f).rgb;
        float snowMask = saturate((n.z - 0.35f) * 2.2f) * gEnvParams.y;
        albedo = lerp(albedo, snowTex, snowMask);
    }

    float3 l = normalize(gSunDir.xyz);
    float ndl_raw = dot(n, l);
    float ndl = saturate(ndl_raw);
    float shadow = SampleShadowPCF(i.shadowPos);
    float ambWrap = (3.0f - ndl_raw) * 0.5f;
    float3 ambientColor = lerp(float3(0.32f, 0.36f, 0.42f), float3(0.46f, 0.50f, 0.56f), gEnvParams.y);
    float3 lightColor   = lerp(float3(0.95f, 0.90f, 0.80f), float3(0.75f, 0.80f, 0.88f), gEnvParams.y);

    float3 lit = albedo * gTint.rgb * (ambientColor * (ao * ambWrap) + lightColor * (ndl * shadow));

    float fogFactor = saturate(min(i.fogAmt, gFogColor.a));
    float3 finalRgb = lerp(lit, gFogColor.rgb, fogFactor);
    return float4(finalRgb, gTint.a);
}
)HLSL";

// Exact multi-layer terrain splatting matching disassembled Banished shader_terrain_ps.asm + PCF Shadows
constexpr const char* SHADER_TERRAIN_SRC = R"HLSL(
cbuffer FrameCB : register(b0) {
    float4x4 gWorld;
    float4x4 gViewProj;
    float4x4 gLightVP;
    float4   gSunDir;
    float4   gCamRight;
    float4   gCamUp;
    float4   gFogColor;
    float4   gEnvParams; // x=time, y=snow_amount, z=fog_start, w=inv_fog_range
    float4   gFlags;
    float4   gTint;
};

struct VSInT {
    float3 pos       : POSITION;
    float3 norm      : NORMAL;
    float2 uvTile    : TEXCOORD0;
    float2 uvSplat   : TEXCOORD1;
    float2 billboard : TEXCOORD2;
    float4 weights   : BLENDWEIGHT;
    uint4  indices   : BLENDINDICES;
};

struct PSInT {
    float4 pos       : SV_POSITION;
    float3 norm      : NORMAL;
    float2 uvTile    : TEXCOORD0;
    float2 uvSplat   : TEXCOORD1;
    float3 worldPos  : TEXCOORD2;
    float  fogAmt    : TEXCOORD3;
    float4 shadowPos : TEXCOORD4;
};

PSInT VSTerrain(VSInT i) {
    PSInT o;
    float4 wp = mul(float4(i.pos, 1.0f), gWorld);
    o.worldPos = wp.xyz;
    o.pos  = mul(wp, gViewProj);
    o.norm = normalize(mul(float4(i.norm, 0.0f), gWorld).xyz);
    o.uvTile  = i.uvTile;
    o.uvSplat = i.uvSplat;
    o.fogAmt  = saturate((o.pos.w - gEnvParams.z) * gEnvParams.w);
    o.shadowPos = mul(wp, gLightVP);
    return o;
}

Texture2D              gGrass     : register(t0);
Texture2D              gDirt      : register(t1);
Texture2D              gSnow      : register(t2);
Texture2D              gRock      : register(t3);
Texture2D              gRoad      : register(t4);
Texture2D              gSplat     : register(t5);
Texture2D              gShadowMap : register(t6);
SamplerState           gWrapSmp   : register(s0);
SamplerState           gClmpSmp   : register(s1);
SamplerComparisonState gShadowSmp : register(s2);

float SampleTerrainShadow(float4 sp) {
    float2 uv = sp.xy * float2(0.5f, -0.5f) + 0.5f;
    float depth = sp.z;
    if (uv.x <= 0.01f || uv.x >= 0.99f || uv.y <= 0.01f || uv.y >= 0.99f || depth <= 0.0f || depth >= 1.0f) {
        return 1.0f;
    }
    float texel = 1.0f / 2048.0f;
    float bias = 0.0014f;
    float acc = 0.0f;
    [unroll] for (int dy = -1; dy <= 1; ++dy) {
        [unroll] for (int dx = -1; dx <= 1; ++dx) {
            acc += gShadowMap.SampleCmpLevelZero(gShadowSmp, uv + float2(dx, dy) * texel, depth - bias);
        }
    }
    return lerp(0.38f, 1.0f, acc * (1.0f / 9.0f));
}

float4 PSTerrain(PSInT i) : SV_TARGET {
    float3 n = normalize(i.norm);
    float4 splat = gSplat.Sample(gClmpSmp, i.uvSplat);

    float3 an = abs(n);
    float rockScale = 0.25f;
    float3 rockX = gRock.Sample(gWrapSmp, i.worldPos.yz * rockScale).rgb;
    float3 rockY = gRock.Sample(gWrapSmp, i.worldPos.xz * rockScale).rgb;
    float3 rockZ = gRock.Sample(gWrapSmp, i.uvTile).rgb;
    float3 rockCol = rockX * an.x + rockY * an.y + rockZ * an.z;

    float3 grassCol = gGrass.Sample(gWrapSmp, i.uvTile).rgb;
    float3 dirtCol  = gDirt.Sample(gWrapSmp, i.uvTile).rgb;
    float3 roadCol  = gRoad.Sample(gWrapSmp, i.worldPos.xy * 0.5f).rgb;

    float3 col = lerp(grassCol, dirtCol, splat.b);
    col = lerp(col, rockCol, splat.g);
    col = lerp(col, roadCol, splat.a);

    float nz2 = saturate(n.z) * saturate(n.z);
    float snowW = saturate(nz2 * nz2 * gEnvParams.y);
    snowW *= (1.0f - splat.a * 0.38f);
    float3 snowCol = gSnow.Sample(gWrapSmp, i.uvTile).rgb;
    col = lerp(col, snowCol, snowW);

    // Smooth riverbank mud/sand transition right near water level (z in -0.15..+0.35)
    float bankWet = saturate(1.0f - abs(i.worldPos.z - 0.05f) * 2.6f);
    col = lerp(col, dirtCol * float3(0.76f, 0.72f, 0.65f), bankWet * 0.62f * (1.0f - splat.a));

    float waterDepth = saturate((-i.worldPos.z + 0.04f) * 0.95f);
    col = lerp(col, float3(0.035f, 0.145f, 0.210f), waterDepth);

    float3 l = normalize(gSunDir.xyz);
    float ndl_raw = dot(n, l);
    float ndl = saturate(ndl_raw);
    float shadow = SampleTerrainShadow(i.shadowPos);
    float ambWrap = (3.0f - ndl_raw) * 0.5f;
    float3 ambientColor = lerp(float3(0.35f, 0.39f, 0.44f), float3(0.48f, 0.52f, 0.58f), gEnvParams.y);
    float3 lightColor   = lerp(float3(1.02f, 0.95f, 0.82f), float3(0.78f, 0.83f, 0.92f), gEnvParams.y);

    float3 lit = col * (ambientColor * (splat.r * ambWrap) + lightColor * (ndl * shadow));
    float fogFactor = saturate(min(i.fogAmt, gFogColor.a));
    return float4(lerp(lit, gFogColor.rgb, fogFactor), 1.0f);
}
)HLSL";

// Animated Banished River Water shader (dual-layer UV flow + RiverReflectTexture Fresnel reflection + fog)
constexpr const char* SHADER_WATER_SRC = R"HLSL(
cbuffer FrameCB : register(b0) {
    float4x4 gWorld;
    float4x4 gViewProj;
    float4x4 gLightVP;
    float4   gSunDir;
    float4   gCamRight;
    float4   gCamUp;
    float4   gFogColor;
    float4   gEnvParams; // x=time, y=snow_amount, z=fog_start, w=inv_fog_range
    float4   gFlags;
    float4   gTint;
};

struct VSInW {
    float3 pos       : POSITION;
    float3 norm      : NORMAL;
    float2 uv        : TEXCOORD0;
    float2 uv2       : TEXCOORD1;
    float2 billboard : TEXCOORD2;
    float4 weights   : BLENDWEIGHT;
    uint4  indices   : BLENDINDICES;
};

struct PSInW {
    float4 pos      : SV_POSITION;
    float2 uv       : TEXCOORD0;
    float3 worldPos : TEXCOORD1;
    float  fogAmt   : TEXCOORD2;
};

PSInW VSWater(VSInW i) {
    PSInW o;
    float4 wp = mul(float4(i.pos, 1.0f), gWorld);
    o.worldPos = wp.xyz;
    o.pos = mul(wp, gViewProj);
    o.uv = i.uv;
    o.fogAmt = saturate((o.pos.w - gEnvParams.z) * gEnvParams.w);
    return o;
}

Texture2D    gWater   : register(t0);
Texture2D    gReflect : register(t1);
SamplerState gWrapSmp : register(s0);

float4 PSWater(PSInW i) : SV_TARGET {
    float t = gEnvParams.x;
    float2 wuv = i.worldPos.xy * 0.18f;
    float2 uv1 = wuv + float2(t * 0.055f,  t * 0.022f);
    float2 uv2 = wuv * 1.65f + float2(-t * 0.032f, t * 0.041f);
    float3 w1 = gWater.Sample(gWrapSmp, uv1).rgb;
    float3 w2 = gWater.Sample(gWrapSmp, uv2).rgb;
    float3 ripple = (w1 + w2) * 0.5f;

    // Perturbed normal from dual-layer water ripples for authentic Banished wave sheen
    float3 wn = normalize(float3((ripple.r - 0.5f) * 0.65f, (ripple.g - 0.5f) * 0.65f, 1.0f));
    float3 sunL = normalize(gSunDir.xyz);
    float3 viewD = normalize(float3(0.0f, -0.65f, 0.76f));
    float3 halfV = normalize(sunL + viewD);
    float spec = pow(saturate(dot(wn, halfV)), 28.0f) * 0.68f;
    float ndl = saturate(dot(wn, sunL));

    // Sample real Banished RiverReflectTexture perturbed by animated water ripples
    float2 refUv = i.worldPos.xy * 0.065f + wn.xy * 0.18f + float2(t * 0.010f, -t * 0.006f);
    float3 reflectCol = gReflect.Sample(gWrapSmp, refUv).rgb;

    float3 deepCol = lerp(float3(0.08f, 0.24f, 0.34f), float3(0.18f, 0.29f, 0.38f), gEnvParams.y);
    float shimmer = saturate(dot(ripple, float3(0.33f, 0.33f, 0.34f)));
    float3 skyRef = lerp(reflectCol, float3(0.72f, 0.80f, 0.88f), 0.28f + 0.34f * gEnvParams.y);
    float3 col = lerp(deepCol, skyRef, 0.36f + 0.34f * shimmer) * (0.78f + 0.32f * ndl);

    // Sun specular glints + subtle foam crest highlights
    col += float3(1.0f, 0.96f, 0.84f) * (spec + pow(shimmer, 5.0f) * 0.18f);

    float fogFactor = saturate(min(i.fogAmt, gFogColor.a));
    return float4(lerp(col, gFogColor.rgb, fogFactor), 0.78f);
}
)HLSL";

// 3D Billboard Particle shader (ChimneySmokeTexture, Fire flames, Tornado debris)
constexpr const char* SHADER_PARTICLE_SRC = R"HLSL(
cbuffer FrameCB : register(b0) {
    float4x4 gWorld;
    float4x4 gViewProj;
    float4x4 gLightVP;
    float4   gSunDir;
    float4   gCamRight;
    float4   gCamUp;
    float4   gFogColor;
    float4   gEnvParams;
    float4   gFlags;
    float4   gTint;
};

struct VSInP {
    float3 pos : POSITION;
    float2 uv  : TEXCOORD0;
    float4 col : COLOR0;
};

struct PSInP {
    float4 pos    : SV_POSITION;
    float2 uv     : TEXCOORD0;
    float4 col    : COLOR0;
    float  fogAmt : TEXCOORD1;
};

PSInP VSParticle(VSInP i) {
    PSInP o;
    o.pos = mul(float4(i.pos, 1.0f), gViewProj);
    o.uv  = i.uv;
    o.col = i.col;
    o.fogAmt = saturate((o.pos.w - gEnvParams.z) * gEnvParams.w);
    return o;
}

Texture2D    gTex : register(t0);
SamplerState gSmp : register(s0);

float4 PSParticle(PSInP i) : SV_TARGET {
    float4 s = gTex.Sample(gSmp, i.uv);
    float4 c = s * i.col;
    if (c.a < 0.02f) discard;
    float fogFactor = saturate(min(i.fogAmt, gFogColor.a));
    return float4(lerp(c.rgb, gFogColor.rgb, fogFactor * 0.5f), c.a);
}
)HLSL";

template <typename T>
void safe_release(T*& p) {
    if (p) {
        p->Release();
        p = nullptr;
    }
}

DXGI_FORMAT to_dxgi_format(asset::PixelFormat fmt) {
    switch (fmt) {
        case asset::PixelFormat::RGBA8_UNORM: return DXGI_FORMAT_R8G8B8A8_UNORM;
        case asset::PixelFormat::BC1_UNORM:   return DXGI_FORMAT_BC1_UNORM;
        case asset::PixelFormat::BC3_UNORM:   return DXGI_FORMAT_BC3_UNORM;
        default:                              return DXGI_FORMAT_UNKNOWN;
    }
}

UINT compute_row_pitch(asset::PixelFormat fmt, int width) {
    const int w = std::max(1, width);
    switch (fmt) {
        case asset::PixelFormat::RGBA8_UNORM: return static_cast<UINT>(w * 4);
        case asset::PixelFormat::BC1_UNORM:   return static_cast<UINT>(std::max(1, (w + 3) / 4) * 8);
        case asset::PixelFormat::BC3_UNORM:   return static_cast<UINT>(std::max(1, (w + 3) / 4) * 16);
        default:                              return 0;
    }
}

} // namespace

GpuTexture::~GpuTexture() { release(); }

GpuTexture::GpuTexture(GpuTexture&& other) noexcept
    : width(other.width), height(other.height), native_tex(other.native_tex), native_srv(other.native_srv) {
    other.width = 0;
    other.height = 0;
    other.native_tex = nullptr;
    other.native_srv = nullptr;
}

GpuTexture& GpuTexture::operator=(GpuTexture&& other) noexcept {
    if (this != &other) {
        release();
        width = other.width;
        height = other.height;
        native_tex = other.native_tex;
        native_srv = other.native_srv;
        other.width = 0;
        other.height = 0;
        other.native_tex = nullptr;
        other.native_srv = nullptr;
    }
    return *this;
}

void GpuTexture::release() {
    if (native_srv) {
        reinterpret_cast<ID3D11ShaderResourceView*>(native_srv)->Release();
        native_srv = nullptr;
    }
    if (native_tex) {
        reinterpret_cast<ID3D11Texture2D*>(native_tex)->Release();
        native_tex = nullptr;
    }
    width = 0;
    height = 0;
}

GpuMesh::~GpuMesh() { release(); }

GpuMesh::GpuMesh(GpuMesh&& other) noexcept
    : vertex_count(other.vertex_count), index_count(other.index_count),
      use_32bit_indices(other.use_32bit_indices),
      native_vb(other.native_vb), native_ib(other.native_ib) {
    other.vertex_count = 0;
    other.index_count = 0;
    other.use_32bit_indices = false;
    other.native_vb = nullptr;
    other.native_ib = nullptr;
}

GpuMesh& GpuMesh::operator=(GpuMesh&& other) noexcept {
    if (this != &other) {
        release();
        vertex_count = other.vertex_count;
        index_count = other.index_count;
        use_32bit_indices = other.use_32bit_indices;
        native_vb = other.native_vb;
        native_ib = other.native_ib;
        other.vertex_count = 0;
        other.index_count = 0;
        other.use_32bit_indices = false;
        other.native_vb = nullptr;
        other.native_ib = nullptr;
    }
    return *this;
}

void GpuMesh::release() {
    if (native_ib) {
        reinterpret_cast<ID3D11Buffer*>(native_ib)->Release();
        native_ib = nullptr;
    }
    if (native_vb) {
        reinterpret_cast<ID3D11Buffer*>(native_vb)->Release();
        native_vb = nullptr;
    }
    vertex_count = 0;
    index_count = 0;
}

struct D3D11Renderer::Impl {
    int width = 0;
    int height = 0;
    std::string adapter_name;

    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* ctx = nullptr;
    IDXGISwapChain* swapchain = nullptr;
    ID3D11Texture2D* offscreen_rt = nullptr;
    ID3D11RenderTargetView* rtv = nullptr;
    ID3D11Texture2D* depth_tex = nullptr;
    ID3D11DepthStencilView* dsv = nullptr;

    // 2D pipeline
    ID3D11VertexShader* vs2d = nullptr;
    ID3D11PixelShader* ps2d = nullptr;
    ID3D11InputLayout* layout2d = nullptr;
    ID3D11Buffer* vb2d = nullptr;
    ID3D11SamplerState* smp_clamp = nullptr;
    ID3D11BlendState* blend_alpha = nullptr;
    ID3D11RasterizerState* raster_nocull = nullptr;
    ID3D11DepthStencilState* depth_off = nullptr;

    // 3D pipeline + Shadow Map + 3D Particles
    ID3D11VertexShader* vs3d = nullptr;
    ID3D11PixelShader* ps3d = nullptr;
    ID3D11VertexShader* vs_shadow = nullptr;
    ID3D11VertexShader* vs_terrain = nullptr;
    ID3D11PixelShader* ps_terrain = nullptr;
    ID3D11VertexShader* vs_water = nullptr;
    ID3D11PixelShader* ps_water = nullptr;
    ID3D11VertexShader* vs_particle = nullptr;
    ID3D11PixelShader* ps_particle = nullptr;
    ID3D11InputLayout* layout3d = nullptr;
    ID3D11InputLayout* layout_particle = nullptr;
    ID3D11Buffer* vb_particles = nullptr;
    ID3D11Buffer* cb3d = nullptr;
    ID3D11Buffer* cb_bones = nullptr;
    ID3D11SamplerState* smp_wrap = nullptr;
    ID3D11SamplerState* smp_shadow = nullptr;
    ID3D11BlendState* blend_additive = nullptr;
    ID3D11DepthStencilState* depth_on = nullptr;
    ID3D11DepthStencilState* depth_readonly = nullptr;
    ID3D11RasterizerState* raster_3d = nullptr;
    ID3D11Texture2D* shadow_tex = nullptr;
    ID3D11DepthStencilView* shadow_dsv = nullptr;
    ID3D11ShaderResourceView* shadow_srv = nullptr;
    GpuTexture white_fallback;
    const GpuTexture* snow_tex = nullptr;
    const GpuTexture* river_reflect_tex = nullptr;

    math::Mat4 cur_view_proj = math::Mat4::identity();
    math::Mat4 cur_light_vp = math::Mat4::identity();
    bool has_shadow_map = false;
    math::Vec3 cur_cam_right = {1.0f, 0.0f, 0.0f};
    math::Vec3 cur_cam_up = {0.0f, 0.0f, 1.0f};
    math::Vec3 cur_sun_dir = {0.45f, -0.65f, 0.75f};
    Color4 cur_fog_color = {0.58f, 0.68f, 0.78f, 0.80f};
    float cur_time = 0.0f;
    float cur_snow_amount = 0.0f;
    float cur_fog_start = 48.0f;
    float cur_fog_end = 145.0f;
};

D3D11Renderer::D3D11Renderer() : impl_(std::make_unique<Impl>()) {}

D3D11Renderer::~D3D11Renderer() {
    shutdown();
}

bool D3D11Renderer::initialize(void* hwnd, int width, int height) {
    shutdown();
    impl_->width = width;
    impl_->height = height;

    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
    D3D_FEATURE_LEVEL chosen{};
    HRESULT hr = S_OK;

    if (hwnd) {
        DXGI_SWAP_CHAIN_DESC scd{};
        scd.BufferCount = 2;
        scd.BufferDesc.Width = static_cast<UINT>(width);
        scd.BufferDesc.Height = static_cast<UINT>(height);
        scd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        scd.BufferDesc.RefreshRate.Numerator = 60;
        scd.BufferDesc.RefreshRate.Denominator = 1;
        scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        scd.OutputWindow = reinterpret_cast<HWND>(hwnd);
        scd.SampleDesc.Count = 1;
        scd.Windowed = TRUE;
        scd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

        hr = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
            levels, 3, D3D11_SDK_VERSION,
            &scd, &impl_->swapchain, &impl_->device, &chosen, &impl_->ctx);
        if (FAILED(hr)) {
            hr = D3D11CreateDeviceAndSwapChain(
                nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
                levels, 3, D3D11_SDK_VERSION,
                &scd, &impl_->swapchain, &impl_->device, &chosen, &impl_->ctx);
        }
        if (FAILED(hr)) return false;

        ID3D11Texture2D* backbuf = nullptr;
        hr = impl_->swapchain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&backbuf));
        if (FAILED(hr)) { shutdown(); return false; }
        hr = impl_->device->CreateRenderTargetView(backbuf, nullptr, &impl_->rtv);
        backbuf->Release();
        if (FAILED(hr)) { shutdown(); return false; }
    } else {
        hr = D3D11CreateDevice(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
            levels, 3, D3D11_SDK_VERSION,
            &impl_->device, &chosen, &impl_->ctx);
        if (FAILED(hr)) {
            hr = D3D11CreateDevice(
                nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
                levels, 3, D3D11_SDK_VERSION,
                &impl_->device, &chosen, &impl_->ctx);
        }
        if (FAILED(hr)) return false;

        D3D11_TEXTURE2D_DESC td{};
        td.Width = static_cast<UINT>(width);
        td.Height = static_cast<UINT>(height);
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_RENDER_TARGET;
        hr = impl_->device->CreateTexture2D(&td, nullptr, &impl_->offscreen_rt);
        if (FAILED(hr)) { shutdown(); return false; }
        hr = impl_->device->CreateRenderTargetView(impl_->offscreen_rt, nullptr, &impl_->rtv);
        if (FAILED(hr)) { shutdown(); return false; }
    }

    // Create Depth-Stencil buffer (D24_UNORM_S8_UINT)
    D3D11_TEXTURE2D_DESC dtd{};
    dtd.Width = static_cast<UINT>(width);
    dtd.Height = static_cast<UINT>(height);
    dtd.MipLevels = 1;
    dtd.ArraySize = 1;
    dtd.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    dtd.SampleDesc.Count = 1;
    dtd.Usage = D3D11_USAGE_DEFAULT;
    dtd.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    hr = impl_->device->CreateTexture2D(&dtd, nullptr, &impl_->depth_tex);
    if (FAILED(hr)) { shutdown(); return false; }
    hr = impl_->device->CreateDepthStencilView(impl_->depth_tex, nullptr, &impl_->dsv);
    if (FAILED(hr)) { shutdown(); return false; }

    // Adapter description
    IDXGIDevice* dxgi_dev = nullptr;
    if (SUCCEEDED(impl_->device->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void**>(&dxgi_dev)))) {
        IDXGIAdapter* adapter = nullptr;
        if (SUCCEEDED(dxgi_dev->GetAdapter(&adapter))) {
            DXGI_ADAPTER_DESC desc{};
            if (SUCCEEDED(adapter->GetDesc(&desc))) {
                char buf[256]{};
                WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, buf, sizeof(buf), nullptr, nullptr);
                impl_->adapter_name = buf;
            }
            adapter->Release();
        }
        dxgi_dev->Release();
    }

    // Compile 2D shaders
    ID3DBlob* vs_blob = nullptr;
    ID3DBlob* ps_blob = nullptr;
    ID3DBlob* err_blob = nullptr;
    hr = D3DCompile(SHADER_2D_SRC, std::strlen(SHADER_2D_SRC), "sprite2d", nullptr, nullptr,
                    "VSMain", "vs_4_0", 0, 0, &vs_blob, &err_blob);
    safe_release(err_blob);
    if (FAILED(hr)) { shutdown(); return false; }
    hr = D3DCompile(SHADER_2D_SRC, std::strlen(SHADER_2D_SRC), "sprite2d", nullptr, nullptr,
                    "PSMain", "ps_4_0", 0, 0, &ps_blob, &err_blob);
    safe_release(err_blob);
    if (FAILED(hr)) { safe_release(vs_blob); shutdown(); return false; }

    hr = impl_->device->CreateVertexShader(vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), nullptr, &impl_->vs2d);
    if (FAILED(hr)) { safe_release(vs_blob); safe_release(ps_blob); shutdown(); return false; }
    hr = impl_->device->CreatePixelShader(ps_blob->GetBufferPointer(), ps_blob->GetBufferSize(), nullptr, &impl_->ps2d);
    safe_release(ps_blob);
    if (FAILED(hr)) { safe_release(vs_blob); shutdown(); return false; }

    const D3D11_INPUT_ELEMENT_DESC elems2d[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 8,  D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    hr = impl_->device->CreateInputLayout(elems2d, 3, vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), &impl_->layout2d);
    safe_release(vs_blob);
    if (FAILED(hr)) { shutdown(); return false; }

    // Compile 3D shaders
    hr = D3DCompile(SHADER_3D_SRC, std::strlen(SHADER_3D_SRC), "mesh3d", nullptr, nullptr,
                    "VSMain3D", "vs_4_0", 0, 0, &vs_blob, &err_blob);
    safe_release(err_blob);
    if (FAILED(hr)) { shutdown(); return false; }
    hr = D3DCompile(SHADER_3D_SRC, std::strlen(SHADER_3D_SRC), "mesh3d", nullptr, nullptr,
                    "PSMain3D", "ps_4_0", 0, 0, &ps_blob, &err_blob);
    safe_release(err_blob);
    if (FAILED(hr)) { safe_release(vs_blob); shutdown(); return false; }

    hr = impl_->device->CreateVertexShader(vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), nullptr, &impl_->vs3d);
    if (FAILED(hr)) { safe_release(vs_blob); safe_release(ps_blob); shutdown(); return false; }
    hr = impl_->device->CreatePixelShader(ps_blob->GetBufferPointer(), ps_blob->GetBufferSize(), nullptr, &impl_->ps3d);
    safe_release(ps_blob);
    if (FAILED(hr)) { safe_release(vs_blob); shutdown(); return false; }

    const D3D11_INPUT_ELEMENT_DESC elems3d[] = {
        {"POSITION",     0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL",       0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD",     0, DXGI_FORMAT_R32G32_FLOAT,       0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD",     1, DXGI_FORMAT_R32G32_FLOAT,       0, 32, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD",     2, DXGI_FORMAT_R32G32_FLOAT,       0, 40, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"BLENDWEIGHT",  0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 48, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"BLENDINDICES", 0, DXGI_FORMAT_R32G32B32A32_UINT,  0, 64, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    hr = impl_->device->CreateInputLayout(elems3d, 7, vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), &impl_->layout3d);
    safe_release(vs_blob);
    if (FAILED(hr)) { shutdown(); return false; }

    // Compile Shadow Map depth VS (matches Depth_vs)
    hr = D3DCompile(SHADER_3D_SRC, std::strlen(SHADER_3D_SRC), "shadow3d", nullptr, nullptr,
                    "VSShadow", "vs_4_0", 0, 0, &vs_blob, &err_blob);
    safe_release(err_blob);
    if (FAILED(hr)) { shutdown(); return false; }
    hr = impl_->device->CreateVertexShader(vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), nullptr, &impl_->vs_shadow);
    safe_release(vs_blob);
    if (FAILED(hr)) { shutdown(); return false; }

    // Create 1024x1024 D32_FLOAT Shadow Map texture + DSV + SRV
    D3D11_TEXTURE2D_DESC smd{};
    smd.Width = SHADOW_MAP_SIZE;
    smd.Height = SHADOW_MAP_SIZE;
    smd.MipLevels = 1;
    smd.ArraySize = 1;
    smd.Format = DXGI_FORMAT_R32_TYPELESS;
    smd.SampleDesc.Count = 1;
    smd.Usage = D3D11_USAGE_DEFAULT;
    smd.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
    hr = impl_->device->CreateTexture2D(&smd, nullptr, &impl_->shadow_tex);
    if (FAILED(hr)) { shutdown(); return false; }

    D3D11_DEPTH_STENCIL_VIEW_DESC sm_dsv{};
    sm_dsv.Format = DXGI_FORMAT_D32_FLOAT;
    sm_dsv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    hr = impl_->device->CreateDepthStencilView(impl_->shadow_tex, &sm_dsv, &impl_->shadow_dsv);
    if (FAILED(hr)) { shutdown(); return false; }

    D3D11_SHADER_RESOURCE_VIEW_DESC sm_srv{};
    sm_srv.Format = DXGI_FORMAT_R32_FLOAT;
    sm_srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    sm_srv.Texture2D.MipLevels = 1;
    hr = impl_->device->CreateShaderResourceView(impl_->shadow_tex, &sm_srv, &impl_->shadow_srv);
    if (FAILED(hr)) { shutdown(); return false; }

    // Compile 3D Billboard Particle shaders
    hr = D3DCompile(SHADER_PARTICLE_SRC, std::strlen(SHADER_PARTICLE_SRC), "particle3d", nullptr, nullptr,
                    "VSParticle", "vs_4_0", 0, 0, &vs_blob, &err_blob);
    safe_release(err_blob);
    if (FAILED(hr)) { shutdown(); return false; }
    hr = D3DCompile(SHADER_PARTICLE_SRC, std::strlen(SHADER_PARTICLE_SRC), "particle3d", nullptr, nullptr,
                    "PSParticle", "ps_4_0", 0, 0, &ps_blob, &err_blob);
    safe_release(err_blob);
    if (FAILED(hr)) { safe_release(vs_blob); shutdown(); return false; }
    hr = impl_->device->CreateVertexShader(vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), nullptr, &impl_->vs_particle);
    if (FAILED(hr)) { safe_release(vs_blob); safe_release(ps_blob); shutdown(); return false; }
    hr = impl_->device->CreatePixelShader(ps_blob->GetBufferPointer(), ps_blob->GetBufferSize(), nullptr, &impl_->ps_particle);
    safe_release(ps_blob);
    if (FAILED(hr)) { safe_release(vs_blob); shutdown(); return false; }
    const D3D11_INPUT_ELEMENT_DESC elems_p[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 20, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    hr = impl_->device->CreateInputLayout(elems_p, 3, vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), &impl_->layout_particle);
    safe_release(vs_blob);
    if (FAILED(hr)) { shutdown(); return false; }

    D3D11_BUFFER_DESC pbd{};
    pbd.ByteWidth = static_cast<UINT>(sizeof(VertexParticle3D) * 6 * MAX_PARTICLE_BATCH);
    pbd.Usage = D3D11_USAGE_DYNAMIC;
    pbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    pbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    hr = impl_->device->CreateBuffer(&pbd, nullptr, &impl_->vb_particles);
    if (FAILED(hr)) { shutdown(); return false; }

    // Compile Terrain multi-layer splatting shaders
    hr = D3DCompile(SHADER_TERRAIN_SRC, std::strlen(SHADER_TERRAIN_SRC), "terrain3d", nullptr, nullptr,
                    "VSTerrain", "vs_4_0", 0, 0, &vs_blob, &err_blob);
    safe_release(err_blob);
    if (FAILED(hr)) { shutdown(); return false; }
    hr = D3DCompile(SHADER_TERRAIN_SRC, std::strlen(SHADER_TERRAIN_SRC), "terrain3d", nullptr, nullptr,
                    "PSTerrain", "ps_4_0", 0, 0, &ps_blob, &err_blob);
    safe_release(err_blob);
    if (FAILED(hr)) { safe_release(vs_blob); shutdown(); return false; }
    hr = impl_->device->CreateVertexShader(vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), nullptr, &impl_->vs_terrain);
    safe_release(vs_blob);
    if (FAILED(hr)) { safe_release(ps_blob); shutdown(); return false; }
    hr = impl_->device->CreatePixelShader(ps_blob->GetBufferPointer(), ps_blob->GetBufferSize(), nullptr, &impl_->ps_terrain);
    safe_release(ps_blob);
    if (FAILED(hr)) { shutdown(); return false; }

    // Compile Animated Water shaders
    hr = D3DCompile(SHADER_WATER_SRC, std::strlen(SHADER_WATER_SRC), "water3d", nullptr, nullptr,
                    "VSWater", "vs_4_0", 0, 0, &vs_blob, &err_blob);
    safe_release(err_blob);
    if (FAILED(hr)) { shutdown(); return false; }
    hr = D3DCompile(SHADER_WATER_SRC, std::strlen(SHADER_WATER_SRC), "water3d", nullptr, nullptr,
                    "PSWater", "ps_4_0", 0, 0, &ps_blob, &err_blob);
    safe_release(err_blob);
    if (FAILED(hr)) { safe_release(vs_blob); shutdown(); return false; }
    hr = impl_->device->CreateVertexShader(vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), nullptr, &impl_->vs_water);
    safe_release(vs_blob);
    if (FAILED(hr)) { safe_release(ps_blob); shutdown(); return false; }
    hr = impl_->device->CreatePixelShader(ps_blob->GetBufferPointer(), ps_blob->GetBufferSize(), nullptr, &impl_->ps_water);
    safe_release(ps_blob);
    if (FAILED(hr)) { shutdown(); return false; }

    // 2D dynamic quad VB
    D3D11_BUFFER_DESC bd{};
    bd.ByteWidth = sizeof(Vertex2D) * 6;
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    hr = impl_->device->CreateBuffer(&bd, nullptr, &impl_->vb2d);
    if (FAILED(hr)) { shutdown(); return false; }

    // 3D dynamic constant buffers (FrameCB b0 + BoneCB b1)
    D3D11_BUFFER_DESC cbd{};
    cbd.ByteWidth = sizeof(FrameCB3D);
    cbd.Usage = D3D11_USAGE_DYNAMIC;
    cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    hr = impl_->device->CreateBuffer(&cbd, nullptr, &impl_->cb3d);
    if (FAILED(hr)) { shutdown(); return false; }

    D3D11_BUFFER_DESC bcbd{};
    bcbd.ByteWidth = sizeof(BoneCB3D);
    bcbd.Usage = D3D11_USAGE_DYNAMIC;
    bcbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bcbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    hr = impl_->device->CreateBuffer(&bcbd, nullptr, &impl_->cb_bones);
    if (FAILED(hr)) { shutdown(); return false; }

    // Samplers (Clamp + Wrap)
    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    hr = impl_->device->CreateSamplerState(&sd, &impl_->smp_clamp);
    if (FAILED(hr)) { shutdown(); return false; }

    sd.Filter = D3D11_FILTER_ANISOTROPIC;
    sd.MaxAnisotropy = 8;
    sd.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    hr = impl_->device->CreateSamplerState(&sd, &impl_->smp_wrap);
    if (FAILED(hr)) { shutdown(); return false; }

    // PCF comparison sampler for dynamic shadow map
    D3D11_SAMPLER_DESC sds{};
    sds.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
    sds.AddressU = D3D11_TEXTURE_ADDRESS_BORDER;
    sds.AddressV = D3D11_TEXTURE_ADDRESS_BORDER;
    sds.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
    sds.BorderColor[0] = sds.BorderColor[1] = sds.BorderColor[2] = sds.BorderColor[3] = 1.0f;
    sds.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
    hr = impl_->device->CreateSamplerState(&sds, &impl_->smp_shadow);
    if (FAILED(hr)) { shutdown(); return false; }

    // Blend states (alpha blending + additive fire/glow blending)
    D3D11_BLEND_DESC bld{};
    bld.RenderTarget[0].BlendEnable = TRUE;
    bld.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    bld.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bld.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bld.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bld.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    bld.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bld.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    hr = impl_->device->CreateBlendState(&bld, &impl_->blend_alpha);
    if (FAILED(hr)) { shutdown(); return false; }

    bld.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
    hr = impl_->device->CreateBlendState(&bld, &impl_->blend_additive);
    if (FAILED(hr)) { shutdown(); return false; }

    // Rasterizer states
    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.DepthClipEnable = TRUE;
    hr = impl_->device->CreateRasterizerState(&rd, &impl_->raster_nocull);
    if (FAILED(hr)) { shutdown(); return false; }
    hr = impl_->device->CreateRasterizerState(&rd, &impl_->raster_3d);
    if (FAILED(hr)) { shutdown(); return false; }

    // Depth states
    D3D11_DEPTH_STENCIL_DESC dsd{};
    dsd.DepthEnable = TRUE;
    dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    dsd.DepthFunc = D3D11_COMPARISON_LESS;
    hr = impl_->device->CreateDepthStencilState(&dsd, &impl_->depth_on);
    if (FAILED(hr)) { shutdown(); return false; }

    dsd.DepthEnable = TRUE;
    dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    dsd.DepthFunc = D3D11_COMPARISON_LESS;
    hr = impl_->device->CreateDepthStencilState(&dsd, &impl_->depth_readonly);
    if (FAILED(hr)) { shutdown(); return false; }

    dsd.DepthEnable = FALSE;
    dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    hr = impl_->device->CreateDepthStencilState(&dsd, &impl_->depth_off);
    if (FAILED(hr)) { shutdown(); return false; }

    create_solid_texture(255, 255, 255, 255, impl_->white_fallback);
    return true;
}

bool D3D11Renderer::resize(int width, int height) {
    if (!impl_ || !impl_->device || !impl_->swapchain || width < 64 || height < 64) return false;
    if (width == impl_->width && height == impl_->height) return true;

    impl_->ctx->OMSetRenderTargets(0, nullptr, nullptr);
    safe_release(impl_->rtv);
    safe_release(impl_->dsv);
    safe_release(impl_->depth_tex);

    HRESULT hr = impl_->swapchain->ResizeBuffers(0, static_cast<UINT>(width), static_cast<UINT>(height),
                                                 DXGI_FORMAT_UNKNOWN, 0);
    if (FAILED(hr)) return false;

    ID3D11Texture2D* backbuf = nullptr;
    hr = impl_->swapchain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&backbuf));
    if (FAILED(hr)) return false;
    hr = impl_->device->CreateRenderTargetView(backbuf, nullptr, &impl_->rtv);
    backbuf->Release();
    if (FAILED(hr)) return false;

    D3D11_TEXTURE2D_DESC dtd{};
    dtd.Width = static_cast<UINT>(width);
    dtd.Height = static_cast<UINT>(height);
    dtd.MipLevels = 1;
    dtd.ArraySize = 1;
    dtd.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    dtd.SampleDesc.Count = 1;
    dtd.Usage = D3D11_USAGE_DEFAULT;
    dtd.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    hr = impl_->device->CreateTexture2D(&dtd, nullptr, &impl_->depth_tex);
    if (FAILED(hr)) return false;
    hr = impl_->device->CreateDepthStencilView(impl_->depth_tex, nullptr, &impl_->dsv);
    if (FAILED(hr)) return false;

    impl_->width = width;
    impl_->height = height;
    return true;
}

void D3D11Renderer::shutdown() {
    impl_->snow_tex = nullptr;
    impl_->river_reflect_tex = nullptr;
    impl_->white_fallback.release();
    safe_release(impl_->shadow_srv);
    safe_release(impl_->shadow_dsv);
    safe_release(impl_->shadow_tex);
    safe_release(impl_->raster_3d);
    safe_release(impl_->depth_readonly);
    safe_release(impl_->depth_on);
    safe_release(impl_->blend_additive);
    safe_release(impl_->smp_shadow);
    safe_release(impl_->smp_wrap);
    safe_release(impl_->vb_particles);
    safe_release(impl_->layout_particle);
    safe_release(impl_->ps_particle);
    safe_release(impl_->vs_particle);
    safe_release(impl_->cb_bones);
    safe_release(impl_->cb3d);
    safe_release(impl_->layout3d);
    safe_release(impl_->ps_water);
    safe_release(impl_->vs_water);
    safe_release(impl_->ps_terrain);
    safe_release(impl_->vs_terrain);
    safe_release(impl_->vs_shadow);
    safe_release(impl_->ps3d);
    safe_release(impl_->vs3d);

    safe_release(impl_->depth_off);
    safe_release(impl_->raster_nocull);
    safe_release(impl_->blend_alpha);
    safe_release(impl_->smp_clamp);
    safe_release(impl_->vb2d);
    safe_release(impl_->layout2d);
    safe_release(impl_->ps2d);
    safe_release(impl_->vs2d);

    safe_release(impl_->dsv);
    safe_release(impl_->depth_tex);
    safe_release(impl_->rtv);
    safe_release(impl_->offscreen_rt);
    safe_release(impl_->swapchain);
    safe_release(impl_->ctx);
    safe_release(impl_->device);
}

bool D3D11Renderer::is_initialized() const {
    return impl_->device != nullptr && impl_->ctx != nullptr && impl_->rtv != nullptr;
}

int D3D11Renderer::width() const { return impl_->width; }
int D3D11Renderer::height() const { return impl_->height; }
std::string D3D11Renderer::adapter_name() const { return impl_->adapter_name; }

bool D3D11Renderer::create_texture(const asset::ImageBuffer& img, GpuTexture& out) {
    out.release();
    if (!is_initialized() || img.mips().empty()) return false;

    const DXGI_FORMAT fmt = to_dxgi_format(img.pixel_format());
    if (fmt == DXGI_FORMAT_UNKNOWN) return false;

    const UINT mip_levels = static_cast<UINT>(img.mips().size());
    std::vector<D3D11_SUBRESOURCE_DATA> init_data(mip_levels);
    int mw = img.width();
    for (UINT i = 0; i < mip_levels; ++i) {
        init_data[i].pSysMem = img.mips()[i].data();
        init_data[i].SysMemPitch = compute_row_pitch(img.pixel_format(), mw);
        init_data[i].SysMemSlicePitch = 0;
        mw = std::max(1, mw >> 1);
    }

    D3D11_TEXTURE2D_DESC td{};
    td.Width = static_cast<UINT>(img.width());
    td.Height = static_cast<UINT>(img.height());
    td.MipLevels = mip_levels;
    td.ArraySize = 1;
    td.Format = fmt;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_IMMUTABLE;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    ID3D11Texture2D* tex = nullptr;
    HRESULT hr = impl_->device->CreateTexture2D(&td, init_data.data(), &tex);
    if (FAILED(hr) || !tex) return false;

    ID3D11ShaderResourceView* srv = nullptr;
    hr = impl_->device->CreateShaderResourceView(tex, nullptr, &srv);
    if (FAILED(hr) || !srv) {
        tex->Release();
        return false;
    }

    out.width = img.width();
    out.height = img.height();
    out.native_tex = tex;
    out.native_srv = srv;
    return true;
}

bool D3D11Renderer::create_solid_texture(uint8_t r, uint8_t g, uint8_t b, uint8_t a, GpuTexture& out) {
    const uint8_t px[4] = {r, g, b, a};
    return create_rgba_texture(1, 1, px, out, false);
}

bool D3D11Renderer::create_rgba_texture(int width, int height, const uint8_t* rgba, GpuTexture& out, bool dynamic) {
    out.release();
    if (!is_initialized() || width <= 0 || height <= 0 || !rgba) return false;

    D3D11_SUBRESOURCE_DATA init{};
    init.pSysMem = rgba;
    init.SysMemPitch = static_cast<UINT>(width * 4);

    D3D11_TEXTURE2D_DESC td{};
    td.Width = static_cast<UINT>(width);
    td.Height = static_cast<UINT>(height);
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = dynamic ? D3D11_USAGE_DYNAMIC : D3D11_USAGE_IMMUTABLE;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    td.CPUAccessFlags = dynamic ? D3D11_CPU_ACCESS_WRITE : 0;

    ID3D11Texture2D* tex = nullptr;
    if (FAILED(impl_->device->CreateTexture2D(&td, &init, &tex)) || !tex) return false;
    ID3D11ShaderResourceView* srv = nullptr;
    if (FAILED(impl_->device->CreateShaderResourceView(tex, nullptr, &srv)) || !srv) {
        tex->Release();
        return false;
    }
    out.width = width;
    out.height = height;
    out.native_tex = tex;
    out.native_srv = srv;
    return true;
}

bool D3D11Renderer::update_dynamic_texture(GpuTexture& tex, const uint8_t* rgba, int width, int height) {
    if (!is_initialized() || !tex.native_tex || !rgba || width != tex.width || height != tex.height) {
        return create_rgba_texture(width, height, rgba, tex, true);
    }
    ID3D11Texture2D* d3dtex = reinterpret_cast<ID3D11Texture2D*>(tex.native_tex);
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(impl_->ctx->Map(d3dtex, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return false;
    const size_t row_bytes = static_cast<size_t>(width) * 4;
    for (int y = 0; y < height; ++y) {
        std::memcpy(static_cast<uint8_t*>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch,
                    rgba + static_cast<size_t>(y) * row_bytes, row_bytes);
    }
    impl_->ctx->Unmap(d3dtex, 0);
    return true;
}

bool D3D11Renderer::create_mesh(const asset::GraphicsMesh& mesh, GpuMesh& out, size_t lod_index) {
    out.release();
    if (!is_initialized() || lod_index >= mesh.lods().size()) return false;
    const auto& lod = mesh.lods()[lod_index];
    if (lod.vertices.empty() || lod.indices.empty()) return false;

    D3D11_BUFFER_DESC vbd{};
    vbd.ByteWidth = static_cast<UINT>(lod.vertices.size() * sizeof(asset::Vertex3D));
    vbd.Usage = D3D11_USAGE_IMMUTABLE;
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA vinit{};
    vinit.pSysMem = lod.vertices.data();

    ID3D11Buffer* vb = nullptr;
    if (FAILED(impl_->device->CreateBuffer(&vbd, &vinit, &vb)) || !vb) return false;

    D3D11_BUFFER_DESC ibd{};
    ibd.ByteWidth = static_cast<UINT>(lod.indices.size() * sizeof(uint16_t));
    ibd.Usage = D3D11_USAGE_IMMUTABLE;
    ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA iinit{};
    iinit.pSysMem = lod.indices.data();

    ID3D11Buffer* ib = nullptr;
    if (FAILED(impl_->device->CreateBuffer(&ibd, &iinit, &ib)) || !ib) {
        vb->Release();
        return false;
    }

    out.vertex_count = static_cast<uint32_t>(lod.vertices.size());
    out.index_count = static_cast<uint32_t>(lod.indices.size());
    out.use_32bit_indices = false;
    out.native_vb = vb;
    out.native_ib = ib;
    return true;
}

bool D3D11Renderer::create_mesh_raw(const std::vector<asset::Vertex3D>& verts,
                                    const std::vector<uint32_t>& indices,
                                    GpuMesh& out) {
    out.release();
    if (!is_initialized() || verts.empty() || indices.empty()) return false;

    D3D11_BUFFER_DESC vbd{};
    vbd.ByteWidth = static_cast<UINT>(verts.size() * sizeof(asset::Vertex3D));
    vbd.Usage = D3D11_USAGE_IMMUTABLE;
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA vinit{};
    vinit.pSysMem = verts.data();

    ID3D11Buffer* vb = nullptr;
    if (FAILED(impl_->device->CreateBuffer(&vbd, &vinit, &vb)) || !vb) return false;

    D3D11_BUFFER_DESC ibd{};
    ibd.ByteWidth = static_cast<UINT>(indices.size() * sizeof(uint32_t));
    ibd.Usage = D3D11_USAGE_IMMUTABLE;
    ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA iinit{};
    iinit.pSysMem = indices.data();

    ID3D11Buffer* ib = nullptr;
    if (FAILED(impl_->device->CreateBuffer(&ibd, &iinit, &ib)) || !ib) {
        vb->Release();
        return false;
    }

    out.vertex_count = static_cast<uint32_t>(verts.size());
    out.index_count = static_cast<uint32_t>(indices.size());
    out.use_32bit_indices = true;
    out.native_vb = vb;
    out.native_ib = ib;
    return true;
}

void D3D11Renderer::set_snow_texture(const GpuTexture* snow_tex) {
    impl_->snow_tex = snow_tex;
}

void D3D11Renderer::set_river_reflect_texture(const GpuTexture* reflect_tex) {
    impl_->river_reflect_tex = reflect_tex;
}

void D3D11Renderer::begin_frame(const Color4& clear_color) {
    if (!is_initialized()) return;
    impl_->has_shadow_map = false;

    const float cc[4] = {clear_color.r, clear_color.g, clear_color.b, clear_color.a};
    impl_->ctx->OMSetRenderTargets(1, &impl_->rtv, impl_->dsv);
    impl_->ctx->ClearRenderTargetView(impl_->rtv, cc);
    impl_->ctx->ClearDepthStencilView(impl_->dsv, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);

    D3D11_VIEWPORT vp{};
    vp.Width = static_cast<float>(impl_->width);
    vp.Height = static_cast<float>(impl_->height);
    vp.MaxDepth = 1.0f;
    impl_->ctx->RSSetViewports(1, &vp);

    begin_2d();
}

void D3D11Renderer::begin_shadow_pass(const math::Vec3& focus_target,
                                      const math::Vec3& sun_dir,
                                      float ortho_size) {
    if (!is_initialized() || !impl_->shadow_dsv) return;

    // Unbind shadow SRV from PS before binding as DSV
    ID3D11ShaderResourceView* null_srv = nullptr;
    impl_->ctx->PSSetShaderResources(6, 1, &null_srv);

    const math::Vec3 ldir = sun_dir.normalized();
    const math::Vec3 light_eye = focus_target + ldir * 55.0f;
    const math::Vec3 up = (std::abs(ldir.z) > 0.98f) ? math::Vec3{0.0f, 1.0f, 0.0f} : math::Vec3{0.0f, 0.0f, 1.0f};
    const math::Mat4 lview = math::Mat4::look_at_lh(light_eye, focus_target, up);
    const math::Mat4 lproj = math::Mat4::ortho_lh(ortho_size, ortho_size, 5.0f, 130.0f);
    impl_->cur_light_vp = math::Mat4::multiply(lview, lproj);
    impl_->cur_sun_dir = ldir;
    impl_->has_shadow_map = true;

    // Shadow camera basis for tree foliage billboards
    const math::Vec3 lfwd = (focus_target - light_eye).normalized();
    impl_->cur_cam_right = math::Vec3::cross(up, lfwd).normalized();
    impl_->cur_cam_up = math::Vec3::cross(lfwd, impl_->cur_cam_right).normalized();

    impl_->ctx->OMSetRenderTargets(0, nullptr, impl_->shadow_dsv);
    impl_->ctx->ClearDepthStencilView(impl_->shadow_dsv, D3D11_CLEAR_DEPTH, 1.0f, 0);

    D3D11_VIEWPORT svp{};
    svp.Width = static_cast<float>(SHADOW_MAP_SIZE);
    svp.Height = static_cast<float>(SHADOW_MAP_SIZE);
    svp.MaxDepth = 1.0f;
    impl_->ctx->RSSetViewports(1, &svp);
    impl_->ctx->RSSetState(impl_->raster_3d);
    impl_->ctx->OMSetDepthStencilState(impl_->depth_on, 0);
    impl_->ctx->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFFu);

    impl_->ctx->IASetInputLayout(impl_->layout3d);
    impl_->ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    impl_->ctx->VSSetShader(impl_->vs_shadow, nullptr, 0);
    impl_->ctx->PSSetShader(nullptr, nullptr, 0);
}

void D3D11Renderer::draw_shadow_mesh(const GpuMesh& mesh,
                                     const math::Mat4& world,
                                     const Draw3DOptions& opts) {
    if (!is_initialized() || !mesh.valid()) return;

    const bool use_skin = (opts.skin_mats != nullptr && !opts.skin_mats->empty());
    if (use_skin) {
        BoneCB3D bcb{};
        const size_t cnt = std::min<size_t>(opts.skin_mats->size(), MAX_SKIN_BONES);
        for (size_t i = 0; i < cnt; ++i) bcb.bones[i] = math::Mat4::transpose((*opts.skin_mats)[i]);
        for (size_t i = cnt; i < MAX_SKIN_BONES; ++i) bcb.bones[i] = math::Mat4::identity();
        D3D11_MAPPED_SUBRESOURCE bmap{};
        if (SUCCEEDED(impl_->ctx->Map(impl_->cb_bones, 0, D3D11_MAP_WRITE_DISCARD, 0, &bmap))) {
            std::memcpy(bmap.pData, &bcb, sizeof(bcb));
            impl_->ctx->Unmap(impl_->cb_bones, 0);
        }
    }

    FrameCB3D cb{};
    cb.world = math::Mat4::transpose(world);
    cb.light_view_proj = math::Mat4::transpose(impl_->cur_light_vp);
    cb.cam_right = {impl_->cur_cam_right.x, impl_->cur_cam_right.y, impl_->cur_cam_right.z, 0.0f};
    cb.cam_up = {impl_->cur_cam_up.x, impl_->cur_cam_up.y, impl_->cur_cam_up.z, 0.0f};
    cb.flags = {0.0f, use_skin ? 1.0f : 0.0f, opts.billboard ? 1.0f : 0.0f, 0.0f};

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(impl_->ctx->Map(impl_->cb3d, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        std::memcpy(mapped.pData, &cb, sizeof(cb));
        impl_->ctx->Unmap(impl_->cb3d, 0);
    }

    ID3D11Buffer* cbs[2] = {impl_->cb3d, impl_->cb_bones};
    impl_->ctx->VSSetConstantBuffers(0, 2, cbs);

    ID3D11Buffer* vb = reinterpret_cast<ID3D11Buffer*>(mesh.native_vb);
    ID3D11Buffer* ib = reinterpret_cast<ID3D11Buffer*>(mesh.native_ib);
    const UINT stride = sizeof(asset::Vertex3D);
    const UINT offset = 0;
    impl_->ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    impl_->ctx->IASetIndexBuffer(ib, mesh.use_32bit_indices ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT, 0);
    impl_->ctx->DrawIndexed(mesh.index_count, 0, 0);
}

void D3D11Renderer::end_shadow_pass() {
    if (!is_initialized()) return;
    impl_->ctx->OMSetRenderTargets(1, &impl_->rtv, impl_->dsv);
    D3D11_VIEWPORT vp{};
    vp.Width = static_cast<float>(impl_->width);
    vp.Height = static_cast<float>(impl_->height);
    vp.MaxDepth = 1.0f;
    impl_->ctx->RSSetViewports(1, &vp);
}

void D3D11Renderer::begin_3d_env(const math::Mat4& view_proj,
                                 const math::Vec3& cam_right,
                                 const math::Vec3& cam_up,
                                 const math::Vec3& sun_dir,
                                 float time_sec,
                                 float snow_amount,
                                 const Color4& fog_color,
                                 float fog_start,
                                 float fog_end) {
    if (!is_initialized()) return;
    impl_->cur_view_proj = view_proj;
    impl_->cur_cam_right = cam_right.normalized();
    impl_->cur_cam_up = cam_up.normalized();
    impl_->cur_sun_dir = sun_dir.normalized();
    impl_->cur_time = time_sec;
    impl_->cur_snow_amount = std::clamp(snow_amount, 0.0f, 1.0f);
    impl_->cur_fog_color = fog_color;
    impl_->cur_fog_start = fog_start;
    impl_->cur_fog_end = std::max(fog_start + 1.0f, fog_end);

    impl_->ctx->RSSetState(impl_->raster_3d);
    impl_->ctx->OMSetDepthStencilState(impl_->depth_on, 0);
    impl_->ctx->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFFu);

    impl_->ctx->IASetInputLayout(impl_->layout3d);
    impl_->ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    impl_->ctx->VSSetShader(impl_->vs3d, nullptr, 0);
    impl_->ctx->PSSetShader(impl_->ps3d, nullptr, 0);

    ID3D11SamplerState* smps[3] = {impl_->smp_wrap, impl_->smp_clamp, impl_->smp_shadow};
    impl_->ctx->PSSetSamplers(0, 3, smps);
    if (impl_->has_shadow_map && impl_->shadow_srv) {
        impl_->ctx->PSSetShaderResources(6, 1, &impl_->shadow_srv);
    }
}

void D3D11Renderer::begin_3d(const math::Mat4& view_proj, const math::Vec3& sun_dir) {
    begin_3d_env(view_proj, {1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, sun_dir,
                 0.0f, 0.0f, {0.58f, 0.68f, 0.78f, 0.0f}, 100.0f, 300.0f);
}

void D3D11Renderer::draw_mesh_ex(const GpuMesh& mesh,
                                 const math::Mat4& world,
                                 const GpuTexture& diffuse_tex,
                                 const Draw3DOptions& opts) {
    if (!is_initialized() || !mesh.valid() || !diffuse_tex.valid()) return;

    const bool use_skin = (opts.skin_mats != nullptr && !opts.skin_mats->empty());
    if (use_skin) {
        BoneCB3D bcb{};
        const size_t cnt = std::min<size_t>(opts.skin_mats->size(), MAX_SKIN_BONES);
        for (size_t i = 0; i < cnt; ++i) {
            bcb.bones[i] = math::Mat4::transpose((*opts.skin_mats)[i]);
        }
        for (size_t i = cnt; i < MAX_SKIN_BONES; ++i) {
            bcb.bones[i] = math::Mat4::identity();
        }
        D3D11_MAPPED_SUBRESOURCE bmap{};
        if (SUCCEEDED(impl_->ctx->Map(impl_->cb_bones, 0, D3D11_MAP_WRITE_DISCARD, 0, &bmap))) {
            std::memcpy(bmap.pData, &bcb, sizeof(bcb));
            impl_->ctx->Unmap(impl_->cb_bones, 0);
        }
    }

    FrameCB3D cb{};
    cb.world = math::Mat4::transpose(world);
    cb.view_proj = math::Mat4::transpose(impl_->cur_view_proj);
    cb.light_view_proj = impl_->has_shadow_map ? math::Mat4::transpose(impl_->cur_light_vp) : math::Mat4::identity();
    cb.sun_dir = {impl_->cur_sun_dir.x, impl_->cur_sun_dir.y, impl_->cur_sun_dir.z, 0.0f};
    cb.cam_right = {impl_->cur_cam_right.x, impl_->cur_cam_right.y, impl_->cur_cam_right.z, 0.0f};
    cb.cam_up = {impl_->cur_cam_up.x, impl_->cur_cam_up.y, impl_->cur_cam_up.z, 0.0f};
    cb.fog_color = {impl_->cur_fog_color.r, impl_->cur_fog_color.g, impl_->cur_fog_color.b, impl_->cur_fog_color.a};
    cb.env_params = {
        impl_->cur_time,
        impl_->cur_snow_amount,
        impl_->cur_fog_start,
        1.0f / std::max(1.0f, impl_->cur_fog_end - impl_->cur_fog_start),
    };
    cb.flags = {
        (opts.ao_tex && opts.ao_tex->valid()) ? 1.0f : 0.0f,
        use_skin ? 1.0f : 0.0f,
        opts.billboard ? 1.0f : 0.0f,
        (opts.roof_snow && impl_->snow_tex && impl_->snow_tex->valid()) ? 1.0f : 0.0f,
    };
    cb.tint = {opts.tint.r, opts.tint.g, opts.tint.b, opts.tint.a};

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(impl_->ctx->Map(impl_->cb3d, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        std::memcpy(mapped.pData, &cb, sizeof(cb));
        impl_->ctx->Unmap(impl_->cb3d, 0);
    }

    ID3D11Buffer* cbs[2] = {impl_->cb3d, impl_->cb_bones};
    impl_->ctx->VSSetConstantBuffers(0, 2, cbs);
    impl_->ctx->PSSetConstantBuffers(0, 1, &impl_->cb3d);

    ID3D11ShaderResourceView* srvs[3] = {
        reinterpret_cast<ID3D11ShaderResourceView*>(diffuse_tex.native_srv),
        reinterpret_cast<ID3D11ShaderResourceView*>(
            (opts.ao_tex && opts.ao_tex->valid()) ? opts.ao_tex->native_srv : impl_->white_fallback.native_srv),
        reinterpret_cast<ID3D11ShaderResourceView*>(
            (impl_->snow_tex && impl_->snow_tex->valid()) ? impl_->snow_tex->native_srv : impl_->white_fallback.native_srv),
    };
    impl_->ctx->PSSetShaderResources(0, 3, srvs);

    ID3D11Buffer* vb = reinterpret_cast<ID3D11Buffer*>(mesh.native_vb);
    ID3D11Buffer* ib = reinterpret_cast<ID3D11Buffer*>(mesh.native_ib);
    const UINT stride = sizeof(asset::Vertex3D);
    const UINT offset = 0;
    impl_->ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    impl_->ctx->IASetIndexBuffer(ib, mesh.use_32bit_indices ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT, 0);
    impl_->ctx->DrawIndexed(mesh.index_count, 0, 0);
}

void D3D11Renderer::draw_mesh(const GpuMesh& mesh,
                              const math::Mat4& world,
                              const GpuTexture& diffuse_tex,
                              const GpuTexture* ao_tex,
                              const Color4& tint) {
    Draw3DOptions opts;
    opts.ao_tex = ao_tex;
    opts.tint = tint;
    draw_mesh_ex(mesh, world, diffuse_tex, opts);
}

void D3D11Renderer::draw_terrain(const GpuMesh& terrain_mesh, const TerrainTextures& textures) {
    if (!is_initialized() || !terrain_mesh.valid()) return;

    auto srv_or_white = [&](const GpuTexture* t) -> ID3D11ShaderResourceView* {
        return reinterpret_cast<ID3D11ShaderResourceView*>(
            (t && t->valid()) ? t->native_srv : impl_->white_fallback.native_srv);
    };

    FrameCB3D cb{};
    cb.world = math::Mat4::identity();
    cb.view_proj = math::Mat4::transpose(impl_->cur_view_proj);
    cb.light_view_proj = impl_->has_shadow_map ? math::Mat4::transpose(impl_->cur_light_vp) : math::Mat4::identity();
    cb.sun_dir = {impl_->cur_sun_dir.x, impl_->cur_sun_dir.y, impl_->cur_sun_dir.z, 0.0f};
    cb.fog_color = {impl_->cur_fog_color.r, impl_->cur_fog_color.g, impl_->cur_fog_color.b, impl_->cur_fog_color.a};
    cb.env_params = {
        impl_->cur_time,
        impl_->cur_snow_amount,
        impl_->cur_fog_start,
        1.0f / std::max(1.0f, impl_->cur_fog_end - impl_->cur_fog_start),
    };
    cb.tint = {1.0f, 1.0f, 1.0f, 1.0f};

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(impl_->ctx->Map(impl_->cb3d, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        std::memcpy(mapped.pData, &cb, sizeof(cb));
        impl_->ctx->Unmap(impl_->cb3d, 0);
    }

    impl_->ctx->OMSetDepthStencilState(impl_->depth_on, 0);
    impl_->ctx->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFFu);
    impl_->ctx->VSSetShader(impl_->vs_terrain, nullptr, 0);
    impl_->ctx->PSSetShader(impl_->ps_terrain, nullptr, 0);
    impl_->ctx->VSSetConstantBuffers(0, 1, &impl_->cb3d);
    impl_->ctx->PSSetConstantBuffers(0, 1, &impl_->cb3d);

    ID3D11ShaderResourceView* srvs[6] = {
        srv_or_white(textures.grass),
        srv_or_white(textures.dirt),
        srv_or_white(textures.snow),
        srv_or_white(textures.rock),
        srv_or_white(textures.road),
        srv_or_white(textures.splat),
    };
    impl_->ctx->PSSetShaderResources(0, 6, srvs);

    ID3D11Buffer* vb = reinterpret_cast<ID3D11Buffer*>(terrain_mesh.native_vb);
    ID3D11Buffer* ib = reinterpret_cast<ID3D11Buffer*>(terrain_mesh.native_ib);
    const UINT stride = sizeof(asset::Vertex3D);
    const UINT offset = 0;
    impl_->ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    impl_->ctx->IASetIndexBuffer(ib, terrain_mesh.use_32bit_indices ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT, 0);
    impl_->ctx->DrawIndexed(terrain_mesh.index_count, 0, 0);

    // Restore standard 3D mesh shaders for subsequent draw_mesh calls
    impl_->ctx->VSSetShader(impl_->vs3d, nullptr, 0);
    impl_->ctx->PSSetShader(impl_->ps3d, nullptr, 0);
}

void D3D11Renderer::draw_water(const GpuMesh& water_mesh, const GpuTexture& water_tex) {
    if (!is_initialized() || !water_mesh.valid() || !water_tex.valid()) return;

    FrameCB3D cb{};
    cb.world = math::Mat4::identity();
    cb.view_proj = math::Mat4::transpose(impl_->cur_view_proj);
    cb.light_view_proj = impl_->has_shadow_map ? math::Mat4::transpose(impl_->cur_light_vp) : math::Mat4::identity();
    cb.sun_dir = {impl_->cur_sun_dir.x, impl_->cur_sun_dir.y, impl_->cur_sun_dir.z, 0.0f};
    cb.fog_color = {impl_->cur_fog_color.r, impl_->cur_fog_color.g, impl_->cur_fog_color.b, impl_->cur_fog_color.a};
    cb.env_params = {
        impl_->cur_time,
        impl_->cur_snow_amount,
        impl_->cur_fog_start,
        1.0f / std::max(1.0f, impl_->cur_fog_end - impl_->cur_fog_start),
    };
    cb.tint = {1.0f, 1.0f, 1.0f, 1.0f};

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(impl_->ctx->Map(impl_->cb3d, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        std::memcpy(mapped.pData, &cb, sizeof(cb));
        impl_->ctx->Unmap(impl_->cb3d, 0);
    }

    const float bf[4] = {0, 0, 0, 0};
    impl_->ctx->OMSetDepthStencilState(impl_->depth_readonly, 0);
    impl_->ctx->OMSetBlendState(impl_->blend_alpha, bf, 0xFFFFFFFFu);
    impl_->ctx->VSSetShader(impl_->vs_water, nullptr, 0);
    impl_->ctx->PSSetShader(impl_->ps_water, nullptr, 0);
    impl_->ctx->VSSetConstantBuffers(0, 1, &impl_->cb3d);
    impl_->ctx->PSSetConstantBuffers(0, 1, &impl_->cb3d);

    ID3D11ShaderResourceView* srvs[2] = {
        reinterpret_cast<ID3D11ShaderResourceView*>(water_tex.native_srv),
        reinterpret_cast<ID3D11ShaderResourceView*>(
            (impl_->river_reflect_tex && impl_->river_reflect_tex->valid())
                ? impl_->river_reflect_tex->native_srv
                : impl_->white_fallback.native_srv),
    };
    impl_->ctx->PSSetShaderResources(0, 2, srvs);

    ID3D11Buffer* vb = reinterpret_cast<ID3D11Buffer*>(water_mesh.native_vb);
    ID3D11Buffer* ib = reinterpret_cast<ID3D11Buffer*>(water_mesh.native_ib);
    const UINT stride = sizeof(asset::Vertex3D);
    const UINT offset = 0;
    impl_->ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    impl_->ctx->IASetIndexBuffer(ib, water_mesh.use_32bit_indices ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT, 0);
    impl_->ctx->DrawIndexed(water_mesh.index_count, 0, 0);

    // Restore opaque 3D pipeline state
    impl_->ctx->OMSetDepthStencilState(impl_->depth_on, 0);
    impl_->ctx->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFFu);
    impl_->ctx->VSSetShader(impl_->vs3d, nullptr, 0);
    impl_->ctx->PSSetShader(impl_->ps3d, nullptr, 0);
}

void D3D11Renderer::draw_particles_3d(const std::vector<Particle3D>& particles,
                                      const GpuTexture& tex,
                                      bool additive) {
    if (!is_initialized() || particles.empty() || !tex.valid() || !impl_->vb_particles) return;

    FrameCB3D cb{};
    cb.world = math::Mat4::identity();
    cb.view_proj = math::Mat4::transpose(impl_->cur_view_proj);
    cb.fog_color = {impl_->cur_fog_color.r, impl_->cur_fog_color.g, impl_->cur_fog_color.b, impl_->cur_fog_color.a};
    cb.env_params = {
        impl_->cur_time,
        impl_->cur_snow_amount,
        impl_->cur_fog_start,
        1.0f / std::max(1.0f, impl_->cur_fog_end - impl_->cur_fog_start),
    };
    D3D11_MAPPED_SUBRESOURCE cm{};
    if (SUCCEEDED(impl_->ctx->Map(impl_->cb3d, 0, D3D11_MAP_WRITE_DISCARD, 0, &cm))) {
        std::memcpy(cm.pData, &cb, sizeof(cb));
        impl_->ctx->Unmap(impl_->cb3d, 0);
    }

    const float bf[4] = {0, 0, 0, 0};
    impl_->ctx->OMSetDepthStencilState(impl_->depth_readonly, 0);
    impl_->ctx->OMSetBlendState(additive ? impl_->blend_additive : impl_->blend_alpha, bf, 0xFFFFFFFFu);
    impl_->ctx->IASetInputLayout(impl_->layout_particle);
    impl_->ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    impl_->ctx->VSSetShader(impl_->vs_particle, nullptr, 0);
    impl_->ctx->PSSetShader(impl_->ps_particle, nullptr, 0);
    impl_->ctx->VSSetConstantBuffers(0, 1, &impl_->cb3d);
    impl_->ctx->PSSetConstantBuffers(0, 1, &impl_->cb3d);
    impl_->ctx->PSSetSamplers(0, 1, &impl_->smp_clamp);

    ID3D11ShaderResourceView* srv = reinterpret_cast<ID3D11ShaderResourceView*>(tex.native_srv);
    impl_->ctx->PSSetShaderResources(0, 1, &srv);

    const math::Vec3 R = impl_->cur_cam_right;
    const math::Vec3 U = impl_->cur_cam_up;

    std::vector<VertexParticle3D> batch;
    batch.reserve(MAX_PARTICLE_BATCH * 6);

    for (size_t base = 0; base < particles.size(); base += MAX_PARTICLE_BATCH) {
        const size_t cnt = std::min(MAX_PARTICLE_BATCH, particles.size() - base);
        batch.clear();
        for (size_t k = 0; k < cnt; ++k) {
            const auto& p = particles[base + k];
            const float hs = p.size * 0.5f;
            const float cr = std::cos(p.rotation);
            const float sr = std::sin(p.rotation);
            const math::Vec3 ax = (R * cr + U * sr) * hs;
            const math::Vec3 ay = (U * cr - R * sr) * hs;

            const math::Vec3 p0 = p.pos - ax + ay;
            const math::Vec3 p1 = p.pos + ax + ay;
            const math::Vec3 p2 = p.pos + ax - ay;
            const math::Vec3 p3 = p.pos - ax - ay;

            batch.push_back({p0.x, p0.y, p0.z, 0.0f, 0.0f, p.color.r, p.color.g, p.color.b, p.color.a});
            batch.push_back({p1.x, p1.y, p1.z, 1.0f, 0.0f, p.color.r, p.color.g, p.color.b, p.color.a});
            batch.push_back({p2.x, p2.y, p2.z, 1.0f, 1.0f, p.color.r, p.color.g, p.color.b, p.color.a});
            batch.push_back({p0.x, p0.y, p0.z, 0.0f, 0.0f, p.color.r, p.color.g, p.color.b, p.color.a});
            batch.push_back({p2.x, p2.y, p2.z, 1.0f, 1.0f, p.color.r, p.color.g, p.color.b, p.color.a});
            batch.push_back({p3.x, p3.y, p3.z, 0.0f, 1.0f, p.color.r, p.color.g, p.color.b, p.color.a});
        }

        D3D11_MAPPED_SUBRESOURCE vm{};
        if (SUCCEEDED(impl_->ctx->Map(impl_->vb_particles, 0, D3D11_MAP_WRITE_DISCARD, 0, &vm))) {
            std::memcpy(vm.pData, batch.data(), batch.size() * sizeof(VertexParticle3D));
            impl_->ctx->Unmap(impl_->vb_particles, 0);
        }
        const UINT stride = sizeof(VertexParticle3D);
        const UINT offset = 0;
        impl_->ctx->IASetVertexBuffers(0, 1, &impl_->vb_particles, &stride, &offset);
        impl_->ctx->Draw(static_cast<UINT>(batch.size()), 0);
    }

    // Restore standard opaque 3D pipeline state
    impl_->ctx->IASetInputLayout(impl_->layout3d);
    impl_->ctx->OMSetDepthStencilState(impl_->depth_on, 0);
    impl_->ctx->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFFu);
    impl_->ctx->VSSetShader(impl_->vs3d, nullptr, 0);
    impl_->ctx->PSSetShader(impl_->ps3d, nullptr, 0);
}

void D3D11Renderer::draw_world_tris(const std::vector<WorldVertex>& verts,
                                    const GpuTexture* tex,
                                    bool additive,
                                    bool depth_test) {
    if (!is_initialized() || verts.size() < 3 || !impl_->vb_particles) return;

    FrameCB3D cb{};
    cb.world = math::Mat4::identity();
    cb.view_proj = math::Mat4::transpose(impl_->cur_view_proj);
    cb.fog_color = {impl_->cur_fog_color.r, impl_->cur_fog_color.g, impl_->cur_fog_color.b, impl_->cur_fog_color.a};
    cb.env_params = {
        impl_->cur_time,
        impl_->cur_snow_amount,
        impl_->cur_fog_start,
        1.0f / std::max(1.0f, impl_->cur_fog_end - impl_->cur_fog_start),
    };
    D3D11_MAPPED_SUBRESOURCE cm{};
    if (SUCCEEDED(impl_->ctx->Map(impl_->cb3d, 0, D3D11_MAP_WRITE_DISCARD, 0, &cm))) {
        std::memcpy(cm.pData, &cb, sizeof(cb));
        impl_->ctx->Unmap(impl_->cb3d, 0);
    }

    const float bf[4] = {0, 0, 0, 0};
    impl_->ctx->RSSetState(impl_->raster_nocull);
    impl_->ctx->OMSetDepthStencilState(depth_test ? impl_->depth_readonly : impl_->depth_off, 0);
    impl_->ctx->OMSetBlendState(additive ? impl_->blend_additive : impl_->blend_alpha, bf, 0xFFFFFFFFu);
    impl_->ctx->IASetInputLayout(impl_->layout_particle);
    impl_->ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    impl_->ctx->VSSetShader(impl_->vs_particle, nullptr, 0);
    impl_->ctx->PSSetShader(impl_->ps_particle, nullptr, 0);
    impl_->ctx->VSSetConstantBuffers(0, 1, &impl_->cb3d);
    impl_->ctx->PSSetConstantBuffers(0, 1, &impl_->cb3d);
    ID3D11SamplerState* smp = (tex && tex->valid()) ? impl_->smp_wrap : impl_->smp_clamp;
    impl_->ctx->PSSetSamplers(0, 1, &smp);

    ID3D11ShaderResourceView* srv = reinterpret_cast<ID3D11ShaderResourceView*>(
        (tex && tex->valid()) ? tex->native_srv : impl_->white_fallback.native_srv);
    impl_->ctx->PSSetShaderResources(0, 1, &srv);

    constexpr size_t MAX_VERTS_PER_BATCH = MAX_PARTICLE_BATCH * 6;
    std::vector<VertexParticle3D> batch;
    batch.reserve(std::min(verts.size(), MAX_VERTS_PER_BATCH));

    const size_t total_tris_verts = (verts.size() / 3) * 3;
    for (size_t base = 0; base < total_tris_verts; base += MAX_VERTS_PER_BATCH) {
        const size_t cnt = std::min(MAX_VERTS_PER_BATCH, total_tris_verts - base);
        batch.clear();
        for (size_t k = 0; k < cnt; ++k) {
            const auto& v = verts[base + k];
            batch.push_back({v.pos.x, v.pos.y, v.pos.z, v.u, v.v, v.color.r, v.color.g, v.color.b, v.color.a});
        }
        D3D11_MAPPED_SUBRESOURCE vm{};
        if (SUCCEEDED(impl_->ctx->Map(impl_->vb_particles, 0, D3D11_MAP_WRITE_DISCARD, 0, &vm))) {
            std::memcpy(vm.pData, batch.data(), batch.size() * sizeof(VertexParticle3D));
            impl_->ctx->Unmap(impl_->vb_particles, 0);
        }
        const UINT stride = sizeof(VertexParticle3D);
        const UINT offset = 0;
        impl_->ctx->IASetVertexBuffers(0, 1, &impl_->vb_particles, &stride, &offset);
        impl_->ctx->Draw(static_cast<UINT>(batch.size()), 0);
    }

    // Restore standard opaque 3D pipeline state
    impl_->ctx->RSSetState(impl_->raster_3d);
    impl_->ctx->IASetInputLayout(impl_->layout3d);
    impl_->ctx->OMSetDepthStencilState(impl_->depth_on, 0);
    impl_->ctx->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFFu);
    impl_->ctx->VSSetShader(impl_->vs3d, nullptr, 0);
    impl_->ctx->PSSetShader(impl_->ps3d, nullptr, 0);
}

void D3D11Renderer::begin_2d() {
    if (!is_initialized()) return;
    impl_->ctx->RSSetState(impl_->raster_nocull);
    impl_->ctx->OMSetDepthStencilState(impl_->depth_off, 0);

    const float bf[4] = {0, 0, 0, 0};
    impl_->ctx->OMSetBlendState(impl_->blend_alpha, bf, 0xFFFFFFFFu);

    impl_->ctx->IASetInputLayout(impl_->layout2d);
    impl_->ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    impl_->ctx->VSSetShader(impl_->vs2d, nullptr, 0);
    impl_->ctx->PSSetShader(impl_->ps2d, nullptr, 0);
    impl_->ctx->PSSetSamplers(0, 1, &impl_->smp_clamp);
}

void D3D11Renderer::draw_rect(float x, float y, float w, float h, const Color4& color) {
    draw_quad(impl_->white_fallback, x, y, w, h, 0.0f, 0.0f, 1.0f, 1.0f, color);
}

void D3D11Renderer::draw_quad(const GpuTexture& tex,
                              float x, float y, float w, float h,
                              float u0, float v0, float u1, float v1,
                              const Color4& tint) {
    if (!is_initialized() || !tex.valid()) return;

    const float inv_w = 2.0f / static_cast<float>(impl_->width);
    const float inv_h = 2.0f / static_cast<float>(impl_->height);

    const float x0 = x * inv_w - 1.0f;
    const float x1 = (x + w) * inv_w - 1.0f;
    const float y0 = 1.0f - y * inv_h;
    const float y1 = 1.0f - (y + h) * inv_h;

    const Vertex2D verts[6] = {
        {x0, y0, u0, v0, tint.r, tint.g, tint.b, tint.a},
        {x1, y0, u1, v0, tint.r, tint.g, tint.b, tint.a},
        {x1, y1, u1, v1, tint.r, tint.g, tint.b, tint.a},
        {x0, y0, u0, v0, tint.r, tint.g, tint.b, tint.a},
        {x1, y1, u1, v1, tint.r, tint.g, tint.b, tint.a},
        {x0, y1, u0, v1, tint.r, tint.g, tint.b, tint.a},
    };

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(impl_->ctx->Map(impl_->vb2d, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        std::memcpy(mapped.pData, verts, sizeof(verts));
        impl_->ctx->Unmap(impl_->vb2d, 0);
    }

    ID3D11ShaderResourceView* srv = reinterpret_cast<ID3D11ShaderResourceView*>(tex.native_srv);
    impl_->ctx->PSSetShaderResources(0, 1, &srv);

    const UINT stride = sizeof(Vertex2D);
    const UINT offset = 0;
    impl_->ctx->IASetVertexBuffers(0, 1, &impl_->vb2d, &stride, &offset);
    impl_->ctx->Draw(6, 0);
}

void D3D11Renderer::draw_sprite(const GpuTexture& sheet_tex,
                                const asset::SpriteRect& sprite,
                                float x, float y, float scale,
                                const Color4& tint) {
    draw_quad(sheet_tex,
              x, y,
              static_cast<float>(sprite.width) * scale,
              static_cast<float>(sprite.height) * scale,
              sprite.u0, sprite.v0, sprite.u1, sprite.v1, tint);
}

void D3D11Renderer::draw_sprite_sized(const GpuTexture& sheet_tex,
                                      const asset::SpriteRect& sprite,
                                      float x, float y, float w, float h,
                                      const Color4& tint) {
    draw_quad(sheet_tex, x, y, w, h, sprite.u0, sprite.v0, sprite.u1, sprite.v1, tint);
}

float D3D11Renderer::measure_text_width(const asset::Font& font, const std::string& text, float scale) {
    float cx = 0.0f;
    float max_w = 0.0f;
    for (unsigned char ch : text) {
        if (ch == '\n') {
            if (cx > max_w) max_w = cx;
            cx = 0.0f;
            continue;
        }
        if (ch == ' ') {
            cx += static_cast<float>(font.space_width()) * scale;
            continue;
        }
        const int32_t idx = font.glyph_index(ch);
        if (idx < 0) continue;
        const auto& gm = font.metrics()[static_cast<size_t>(idx)];
        cx += static_cast<float>(gm.bearing_left + gm.advance + gm.bearing_right) * scale;
    }
    return (cx > max_w) ? cx : max_w;
}

void D3D11Renderer::draw_text(const asset::Font& font,
                              const GpuTexture& font_tex,
                              const std::string& text,
                              float x, float y, float scale,
                              const Color4& color) {
    // Banished Font_resource.crs stores y_offset relative to the typographic baseline (Y-up):
    //   'A' has height=15, y_offset=0  -> sits on baseline (top = baseline - 15)
    //   'g' has height=17, y_offset=-5 -> descends 5px below baseline (top = baseline - 12)
    const float ascent = static_cast<float>(font.font_size()) * 0.78f;
    float cx = x;
    float baseline = y + ascent * scale;
    for (unsigned char ch : text) {
        if (ch == '\n') {
            cx = x;
            baseline += static_cast<float>(font.line_height()) * scale;
            continue;
        }
        if (ch == ' ') {
            cx += static_cast<float>(font.space_width()) * scale;
            continue;
        }
        const int32_t idx = font.glyph_index(ch);
        if (idx < 0) continue;

        const auto& sp = font.sprite_sheet().sprites()[static_cast<size_t>(idx)];
        const auto& gm = font.metrics()[static_cast<size_t>(idx)];

        cx += static_cast<float>(gm.bearing_left) * scale;
        const float gy = baseline - static_cast<float>(sp.height + gm.y_offset) * scale;
        draw_quad(font_tex,
                  std::floor(cx + 0.5f), std::floor(gy + 0.5f),
                  static_cast<float>(sp.width) * scale,
                  static_cast<float>(sp.height) * scale,
                  sp.u0, sp.v0, sp.u1, sp.v1, color);
        cx += static_cast<float>(gm.advance + gm.bearing_right) * scale;
    }
}

void D3D11Renderer::end_frame(bool vsync) {
    if (!is_initialized()) return;
    if (impl_->swapchain) {
        impl_->swapchain->Present(vsync ? 1 : 0, 0);
    } else {
        impl_->ctx->Flush();
    }
}

} // namespace bani::video
