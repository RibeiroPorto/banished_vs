#include "video/ui_chrome.h"

#include <algorithm>
#include <cmath>

namespace bani::video {

namespace {
const asset::SpriteRect* find_any(const asset::SpriteSheet& sheet, std::initializer_list<const char*> names) {
    for (const char* n : names) {
        if (const auto* s = sheet.find(n)) return s;
    }
    return nullptr;
}
} // namespace

bool UiChrome::init(const asset::SpriteSheet* sheet, const GpuTexture* sheet_tex) {
    sheet_ = sheet;
    tex_ = sheet_tex;
    resolved_buttons_ = 0;
    resolved_borders_ = 0;
    for (auto& arr : border_parts_) arr.fill(nullptr);
    for (auto& arr : btn_parts_) arr.fill(nullptr);
    if (!sheet_ || !tex_) return false;

    static const char* PART_SUFFIX[9] = {
        "UpperLeft", "UpperCenter", "UpperRight",
        "MidLeft",   "MidCenter",   "MidRight",
        "LowerLeft", "LowerCenter", "LowerRight",
    };

    static const char* BORDER_NAMES[6] = {"Dialog", "Raised", "Sunken", "Dark", "Tab", "ToolTip"};
    for (size_t i = 0; i < 6; ++i) {
        for (size_t p = 0; p < 9; ++p) {
            const std::string nm = std::string(BORDER_NAMES[i]) + PART_SUFFIX[p];
            border_parts_[i][p] = sheet_->find(nm);
            if (border_parts_[i][p]) ++resolved_borders_;
        }
    }

    static const char* STATE_SUFFIX[4] = {"En", "Hi", "Pr", "Di"};
    for (size_t st = 0; st < 4; ++st) {
        for (size_t p = 0; p < 9; ++p) {
            const std::string nm = std::string("Button") + PART_SUFFIX[p] + STATE_SUFFIX[st];
            btn_parts_[st][p] = sheet_->find(nm);
            if (btn_parts_[st][p]) ++resolved_buttons_;
        }
    }

    sp_close_ = find_any(*sheet_, {"ToolClose", "Close", "CloseButton"});
    sp_pin_   = find_any(*sheet_, {"ToolPin", "Pin", "PinButton"});

    sp_heart_full_  = find_any(*sheet_, {"HeartFilled", "HeartFull", "Heart"});
    sp_heart_half_  = find_any(*sheet_, {"HeartHalf"});
    sp_heart_empty_ = find_any(*sheet_, {"HeartBorder", "HeartEmpty"});
    sp_star_full_   = find_any(*sheet_, {"StarFilled", "StarFull", "Star"});
    sp_star_half_   = find_any(*sheet_, {"StarHalf"});
    sp_star_empty_  = find_any(*sheet_, {"StarBorder", "StarEmpty"});
    return true;
}

void UiChrome::draw_9slice_single(D3D11Renderer& r, const asset::SpriteRect& sp,
                                  float x, float y, float w, float h, float border_px,
                                  const Color4& tint) const {
    const float sw = static_cast<float>(std::max(1, sp.width));
    const float sh = static_cast<float>(std::max(1, sp.height));
    const float b = std::min({border_px, sw * 0.33f, sh * 0.33f, w * 0.45f, h * 0.45f});
    const float du = (sp.u1 - sp.u0) * (b / sw);
    const float dv = (sp.v1 - sp.v0) * (b / sh);

    const float xs[4] = {x, x + b, x + w - b, x + w};
    const float ys[4] = {y, y + b, y + h - b, y + h};
    const float us[4] = {sp.u0, sp.u0 + du, sp.u1 - du, sp.u1};
    const float vs[4] = {sp.v0, sp.v0 + dv, sp.v1 - dv, sp.v1};

    for (int ry = 0; ry < 3; ++ry) {
        const float ch = ys[ry + 1] - ys[ry];
        if (ch <= 0.5f) continue;
        for (int rx = 0; rx < 3; ++rx) {
            const float cw = xs[rx + 1] - xs[rx];
            if (cw <= 0.5f) continue;
            r.draw_quad(*tex_, xs[rx], ys[ry], cw, ch, us[rx], vs[ry], us[rx + 1], vs[ry + 1], tint);
        }
    }
}

void UiChrome::draw_9slice_parts(D3D11Renderer& r, const std::array<const asset::SpriteRect*, 9>& p,
                                 float x, float y, float w, float h, const Color4& tint) const {
    const float lw = std::min(static_cast<float>(p[0]->width), w * 0.45f);
    const float rw = std::min(static_cast<float>(p[2]->width), w * 0.45f);
    const float th = std::min(static_cast<float>(p[0]->height), h * 0.45f);
    const float bh = std::min(static_cast<float>(p[6]->height), h * 0.45f);
    const float mw = std::max(0.0f, w - lw - rw);
    const float mh = std::max(0.0f, h - th - bh);

    // Top row
    r.draw_sprite_sized(*tex_, *p[0], x, y, lw, th, tint);
    if (mw > 0.5f) r.draw_sprite_sized(*tex_, *p[1], x + lw, y, mw, th, tint);
    r.draw_sprite_sized(*tex_, *p[2], x + w - rw, y, rw, th, tint);
    // Middle row
    if (mh > 0.5f) {
        r.draw_sprite_sized(*tex_, *p[3], x, y + th, lw, mh, tint);
        if (mw > 0.5f) r.draw_sprite_sized(*tex_, *p[4], x + lw, y + th, mw, mh, tint);
        r.draw_sprite_sized(*tex_, *p[5], x + w - rw, y + th, rw, mh, tint);
    }
    // Bottom row
    r.draw_sprite_sized(*tex_, *p[6], x, y + h - bh, lw, bh, tint);
    if (mw > 0.5f) r.draw_sprite_sized(*tex_, *p[7], x + lw, y + h - bh, mw, bh, tint);
    r.draw_sprite_sized(*tex_, *p[8], x + w - rw, y + h - bh, rw, bh, tint);
}

void UiChrome::draw_panel(D3D11Renderer& r, float x, float y, float w, float h,
                          PanelStyle style, const Color4& tint) const {
    const size_t idx = static_cast<size_t>(style);
    if (valid() && idx < border_parts_.size()) {
        bool complete = true;
        for (const auto* s : border_parts_[idx]) if (!s) { complete = false; break; }
        if (complete) {
            draw_9slice_parts(r, border_parts_[idx], x, y, w, h, tint);
            return;
        }
    }

    // Authentic beveled fallback when a specific border sprite is absent
    const Color4 fill = (style == PanelStyle::Sunken) ? Color4{0.10f, 0.09f, 0.08f, 0.92f}
                                                      : Color4{0.18f, 0.16f, 0.14f, 0.94f};
    const Color4 hi   = {0.42f, 0.37f, 0.30f, 0.95f};
    const Color4 lo   = {0.06f, 0.05f, 0.04f, 0.95f};
    r.draw_rect(x, y, w, h, fill);
    r.draw_rect(x, y, w, 2.0f, (style == PanelStyle::Sunken) ? lo : hi);
    r.draw_rect(x, y, 2.0f, h, (style == PanelStyle::Sunken) ? lo : hi);
    r.draw_rect(x, y + h - 2.0f, w, 2.0f, (style == PanelStyle::Sunken) ? hi : lo);
    r.draw_rect(x + w - 2.0f, y, 2.0f, h, (style == PanelStyle::Sunken) ? hi : lo);
}

void UiChrome::draw_button(D3D11Renderer& r, const asset::Font& font, const GpuTexture& font_tex,
                           float x, float y, float w, float h,
                           const std::string& label, ButtonState state, float text_scale) const {
    const size_t st = static_cast<size_t>(state);
    bool drew_9slice = false;
    if (valid() && st < btn_parts_.size()) {
        bool complete = true;
        for (const auto* s : btn_parts_[st]) if (!s) { complete = false; break; }
        if (complete) {
            draw_9slice_parts(r, btn_parts_[st], x, y, w, h, {1.0f, 1.0f, 1.0f, 1.0f});
            drew_9slice = true;
        }
    }
    if (!drew_9slice) {
        const Color4 bg = (state == ButtonState::Pressed)  ? Color4{0.34f, 0.27f, 0.16f, 0.96f}
                        : (state == ButtonState::Hover)    ? Color4{0.36f, 0.31f, 0.22f, 0.96f}
                        : (state == ButtonState::Disabled) ? Color4{0.16f, 0.15f, 0.14f, 0.85f}
                                                           : Color4{0.24f, 0.21f, 0.17f, 0.95f};
        r.draw_rect(x, y, w, h, bg);
        const Color4 top = (state == ButtonState::Pressed) ? Color4{0.08f, 0.07f, 0.06f, 1.0f} : Color4{0.52f, 0.45f, 0.35f, 1.0f};
        const Color4 bot = (state == ButtonState::Pressed) ? Color4{0.48f, 0.42f, 0.32f, 1.0f} : Color4{0.07f, 0.06f, 0.05f, 1.0f};
        r.draw_rect(x, y, w, 1.5f, top);
        r.draw_rect(x, y, 1.5f, h, top);
        r.draw_rect(x, y + h - 1.5f, w, 1.5f, bot);
        r.draw_rect(x + w - 1.5f, y, 1.5f, h, bot);
    }

    if (!label.empty() && font_tex.valid()) {
        const float tw = D3D11Renderer::measure_text_width(font, label, text_scale);
        const float th = static_cast<float>(font.font_size()) * text_scale;
        const float tx = x + std::max(4.0f, (w - tw) * 0.5f);
        const float ty = y + (h - th) * 0.5f + ((state == ButtonState::Pressed) ? 1.0f : 0.0f);
        const Color4 col = (state == ButtonState::Disabled) ? Color4{0.55f, 0.53f, 0.50f, 1.0f}
                         : (state == ButtonState::Hover)    ? Color4{1.00f, 0.95f, 0.78f, 1.0f}
                                                            : Color4{0.93f, 0.89f, 0.80f, 1.0f};
        r.draw_text(font, font_tex, label, tx, ty, text_scale, col);
    }
}

void UiChrome::draw_window(D3D11Renderer& r, const asset::Font& title_font, const GpuTexture& title_tex,
                           float x, float y, float w, float h,
                           const std::string& title, bool pinned, bool show_pin,
                           float mx, float my,
                           RectF* out_close, RectF* out_pin, RectF* out_titlebar) const {
    draw_panel(r, x, y, w, h, PanelStyle::Dialog);

    const float tb_h = 26.0f;
    // Title bar strip
    r.draw_rect(x + 4.0f, y + 4.0f, w - 8.0f, tb_h, {0.22f, 0.19f, 0.15f, 0.92f});
    r.draw_rect(x + 4.0f, y + 4.0f + tb_h, w - 8.0f, 1.0f, {0.42f, 0.36f, 0.27f, 0.85f});
    if (title_tex.valid()) {
        r.draw_text(title_font, title_tex, title, x + 10.0f, y + 6.0f, 1.0f, {0.96f, 0.90f, 0.74f, 1.0f});
    }

    const RectF rc_close{x + w - 26.0f, y + 6.0f, 20.0f, 20.0f};
    const RectF rc_pin{x + w - 50.0f, y + 6.0f, 20.0f, 20.0f};
    const RectF rc_tb{x + 4.0f, y + 4.0f, w - (show_pin ? 58.0f : 34.0f), tb_h};

    if (show_pin) {
        const ButtonState pst = pinned ? ButtonState::Pressed
                              : (rc_pin.contains(mx, my) ? ButtonState::Hover : ButtonState::Normal);
        draw_button(r, title_font, title_tex, rc_pin.x, rc_pin.y, rc_pin.w, rc_pin.h, "", pst, 0.85f);
        if (valid() && sp_pin_) {
            r.draw_sprite_sized(*tex_, *sp_pin_, rc_pin.x + 2.0f, rc_pin.y + 2.0f, 16.0f, 16.0f,
                                pinned ? Color4{1.0f, 0.90f, 0.45f, 1.0f} : Color4{0.92f, 0.90f, 0.86f, 1.0f});
        }
    }
    const ButtonState cst = rc_close.contains(mx, my) ? ButtonState::Hover : ButtonState::Normal;
    draw_button(r, title_font, title_tex, rc_close.x, rc_close.y, rc_close.w, rc_close.h, "", cst, 0.85f);
    if (valid() && sp_close_) {
        r.draw_sprite_sized(*tex_, *sp_close_, rc_close.x + 2.0f, rc_close.y + 2.0f, 16.0f, 16.0f, {1.0f, 0.95f, 0.90f, 1.0f});
    }

    if (out_close)    *out_close = rc_close;
    if (out_pin)      *out_pin = rc_pin;
    if (out_titlebar) *out_titlebar = rc_tb;
}

bool UiChrome::draw_sprite(D3D11Renderer& r, const std::string& name,
                           float x, float y, float w, float h, const Color4& tint) const {
    if (!valid()) return false;
    const auto* sp = sheet_->find(name);
    if (!sp) return false;
    r.draw_sprite_sized(*tex_, *sp, x, y, w, h, tint);
    return true;
}

void UiChrome::draw_icon(D3D11Renderer& r, const std::string& name,
                         float x, float y, float sz, const Color4& tint) const {
    if (name.empty()) return;
    if (draw_sprite(r, name, x, y, sz, sz, tint)) return;

    // Smart alias fallbacks into official Dialog\SpriteSheet sprites
    auto try_alias = [&](std::initializer_list<const char*> alts) -> bool {
        for (const char* a : alts) {
            if (draw_sprite(r, a, x, y, sz, sz, tint)) return true;
        }
        return false;
    };

    if (name == "LogSmall")          { if (try_alias({"Log", "ResourceLog", "BuildForester"})) return; }
    else if (name == "StoneSmall")   { if (try_alias({"Stone", "ResourceStone", "BuildQuarry"})) return; }
    else if (name == "IronSmall")    { if (try_alias({"Iron", "ResourceIron", "BuildMine"})) return; }
    else if (name == "CoalSmall")    { if (try_alias({"Coal", "ResourceCoal", "IronSmall", "BuildMine"})) return; }
    else if (name == "FirewoodSmall"){ if (try_alias({"Firewood", "ResourceFirewood", "BuildWoodCutter"})) return; }
    else if (name == "HerbSmall")    { if (try_alias({"Herbs", "ResourceHerb", "BuildHerbalist"})) return; }
    else if (name == "AleSmall")     { if (try_alias({"Ale", "Alcohol", "BuildTavern"})) return; }
    else if (name == "ToolSmall" || name == "IronToolSmall" || name == "SteelToolSmall") {
        if (try_alias({"ToolSmall", "Tool", "IronTool", "ProfessionToolMaker", "BuildBlacksmith"})) return;
    } else if (name == "CoatSmall" || name == "LeatherCoatSmall" || name == "WoolCoatSmall" || name == "WarmCoatSmall") {
        if (try_alias({"CoatSmall", "Coat", "ProfessionTailor", "BuildTailor"})) return;
    } else if (name == "LeatherSmall" || name == "WoolSmall") {
        if (try_alias({"Leather", "Wool", "CoatSmall", "ProfessionHunter"})) return;
    } else if (name.find("Small") != std::string::npos) {
        // Food items fallback to FoodSmall / BuildCropField with subtle semantic tint
        if (try_alias({"FoodSmall", "Food", "BuildField"})) return;
    }

    // Crisp colored mini-emblem fallback so NO icon is ever missing or invisible
    uint32_t hsh = 2166136261u;
    for (char c : name) { hsh ^= static_cast<uint8_t>(c); hsh *= 16777619u; }
    const Color4 col{
        0.38f + 0.45f * static_cast<float>((hsh) & 0xFF) / 255.0f,
        0.36f + 0.45f * static_cast<float>((hsh >> 8) & 0xFF) / 255.0f,
        0.32f + 0.45f * static_cast<float>((hsh >> 16) & 0xFF) / 255.0f,
        0.95f * tint.a
    };
    r.draw_rect(x + 1.0f, y + 1.0f, sz - 2.0f, sz - 2.0f, {0.08f, 0.07f, 0.06f, 0.9f});
    r.draw_rect(x + 2.0f, y + 2.0f, sz - 4.0f, sz - 4.0f, col);
}

void UiChrome::draw_progress_bar(D3D11Renderer& r, const asset::Font& font, const GpuTexture& font_tex,
                                 float x, float y, float w, float h, float ratio01,
                                 const std::string& label, const Color4& fill_col) const {
    const float pct = std::clamp(ratio01, 0.0f, 1.0f);
    draw_panel(r, x, y, w, h, PanelStyle::Sunken);
    if (pct > 0.001f) {
        const float fw = std::max(2.0f, (w - 4.0f) * pct);
        r.draw_rect(x + 2.0f, y + 2.0f, fw, h - 4.0f, fill_col);
        r.draw_rect(x + 2.0f, y + 2.0f, fw, 2.0f, {1.0f, 0.92f, 0.58f, 0.55f});
    }
    if (!label.empty() && font_tex.valid()) {
        const float tw = D3D11Renderer::measure_text_width(font, label, 1.0f);
        const float th = static_cast<float>(font.font_size());
        const float tx = x + std::max(6.0f, (w - tw) * 0.5f);
        const float ty = y + (h - th) * 0.5f - 1.0f;
        r.draw_text(font, font_tex, label, tx + 1.0f, ty + 1.0f, 1.0f, {0.05f, 0.04f, 0.03f, 0.92f});
        r.draw_text(font, font_tex, label, tx, ty, 1.0f, {0.96f, 0.94f, 0.88f, 1.0f});
    }
}

void UiChrome::draw_spinner(D3D11Renderer& r, const asset::Font& font, const GpuTexture& font_tex,
                            float x, float y, float w, float h, const std::string& text,
                            float mx, float my, RectF* out_up, RectF* out_down, bool enabled) const {
    const float btn_w = 16.0f;
    const float box_w = std::max(18.0f, w - btn_w);
    draw_panel(r, x, y, box_w, h, PanelStyle::Sunken);
    if (font_tex.valid()) {
        const float th = static_cast<float>(font.font_size());
        r.draw_text(font, font_tex, text, x + 5.0f, y + (h - th) * 0.5f - 1.0f, 1.0f,
                    enabled ? Color4{0.94f, 0.92f, 0.86f, 1.0f} : Color4{0.55f, 0.53f, 0.50f, 1.0f});
    }
    const RectF rc_up{x + box_w, y, btn_w, h * 0.5f};
    const RectF rc_dn{x + box_w, y + h * 0.5f, btn_w, h * 0.5f};
    const ButtonState ust = !enabled ? ButtonState::Disabled : (rc_up.contains(mx, my) ? ButtonState::Hover : ButtonState::Normal);
    const ButtonState dst = !enabled ? ButtonState::Disabled : (rc_dn.contains(mx, my) ? ButtonState::Hover : ButtonState::Normal);
    draw_button(r, font, font_tex, rc_up.x, rc_up.y, rc_up.w, rc_up.h, "^", ust, 0.72f);
    draw_button(r, font, font_tex, rc_dn.x, rc_dn.y, rc_dn.w, rc_dn.h, "v", dst, 0.72f);
    if (out_up) *out_up = rc_up;
    if (out_down) *out_down = rc_dn;
}

void UiChrome::draw_tab(D3D11Renderer& r, const asset::Font& font, const GpuTexture& font_tex,
                        float x, float y, float w, float h,
                        const std::string& icon_name, const std::string& label,
                        bool active, bool hovered) const {
    const Color4 bg = active  ? Color4{0.28f, 0.25f, 0.21f, 0.98f}
                    : hovered ? Color4{0.24f, 0.21f, 0.18f, 0.96f}
                              : Color4{0.17f, 0.15f, 0.13f, 0.94f};
    const float top_off = active ? 0.0f : 2.0f;
    r.draw_rect(x, y + top_off, w, h - top_off + (active ? 2.0f : 0.0f), bg);
    const Color4 bdr = active ? Color4{0.58f, 0.50f, 0.36f, 0.95f} : Color4{0.34f, 0.30f, 0.25f, 0.90f};
    r.draw_rect(x, y + top_off, w, 1.5f, bdr);
    r.draw_rect(x, y + top_off, 1.5f, h - top_off, bdr);
    r.draw_rect(x + w - 1.5f, y + top_off, 1.5f, h - top_off, bdr);
    if (!active) r.draw_rect(x, y + h - 1.0f, w, 1.0f, {0.10f, 0.09f, 0.08f, 0.95f});

    float tx = x + 6.0f;
    if (!icon_name.empty()) {
        draw_icon(r, icon_name, x + 5.0f, y + top_off + (h - top_off - 14.0f) * 0.5f, 14.0f,
                  active ? Color4{1.0f, 0.96f, 0.86f, 1.0f} : Color4{0.78f, 0.76f, 0.72f, 0.95f});
        tx = x + 22.0f;
    }
    if (font_tex.valid()) {
        const float th = static_cast<float>(font.font_size());
        r.draw_text(font, font_tex, label, tx, y + top_off + (h - top_off - th) * 0.5f - 1.0f, 1.0f,
                    active ? Color4{0.98f, 0.94f, 0.82f, 1.0f} : Color4{0.78f, 0.76f, 0.72f, 1.0f});
    }
}

void UiChrome::draw_icon_button(D3D11Renderer& r, const asset::Font& font, const GpuTexture& font_tex,
                                float x, float y, float w, float h,
                                const std::string& icon_name, const std::string& label,
                                ButtonState state) const {
    draw_button(r, font, font_tex, x, y, w, h, "", state, 1.0f);
    const float isz = std::min(w * 0.52f, h * 0.48f);
    const Color4 itint = (state == ButtonState::Disabled) ? Color4{0.42f, 0.40f, 0.38f, 0.85f}
                       : (state == ButtonState::Pressed)  ? Color4{1.0f, 0.96f, 0.75f, 1.0f}
                                                          : Color4{0.95f, 0.94f, 0.90f, 1.0f};
    if (!icon_name.empty()) {
        draw_icon(r, icon_name, x + (w - isz) * 0.5f, y + 6.0f, isz, itint);
    }
    if (!label.empty() && font_tex.valid()) {
        const float tw = D3D11Renderer::measure_text_width(font, label, 1.0f);
        const float th = static_cast<float>(font.font_size());
        r.draw_text(font, font_tex, label, x + std::max(3.0f, (w - tw) * 0.5f), y + h - th - 5.0f, 1.0f,
                    (state == ButtonState::Disabled) ? Color4{0.50f, 0.48f, 0.45f, 1.0f}
                                                     : Color4{0.93f, 0.90f, 0.84f, 1.0f});
    }
}

void UiChrome::draw_line_graph(D3D11Renderer& r, const asset::Font& font, const GpuTexture& font_tex,
                               float x, float y, float w, float h,
                               const std::vector<GraphSeries>& series,
                               const std::string& x_left_label,
                               const std::string& x_right_label) const {
    draw_panel(r, x, y, w, h, PanelStyle::Sunken);
    const float pad_l = 44.0f, pad_r = 12.0f, pad_t = 12.0f, pad_b = 22.0f;
    const float gx = x + pad_l;
    const float gy = y + pad_t;
    const float gw = std::max(20.0f, w - pad_l - pad_r);
    const float gh = std::max(20.0f, h - pad_t - pad_b);

    float max_v = 10.0f;
    for (const auto& s : series) {
        if (!s.visible) continue;
        for (float v : s.values) max_v = std::max(max_v, v);
    }
    // Round up to a clean Y-axis ceiling (e.g. 50, 100, 200, 400, 1000, ...)
    const float mag = std::pow(10.0f, std::floor(std::log10(max_v)));
    const float nice = std::ceil(max_v / mag) * mag;
    max_v = std::max(10.0f, nice);

    // Horizontal grid lines + Y-axis labels (4 intervals)
    for (int i = 0; i <= 4; ++i) {
        const float t = static_cast<float>(i) / 4.0f;
        const float ly = gy + gh * (1.0f - t);
        r.draw_rect(gx, ly, gw, 1.0f, {0.36f, 0.34f, 0.31f, 0.70f});
        if (font_tex.valid()) {
            const int tick_v = static_cast<int>(std::round(max_v * t));
            r.draw_text(font, font_tex, std::to_string(tick_v), x + 5.0f, ly - 7.0f, 1.0f, {0.78f, 0.76f, 0.72f, 1.0f});
        }
    }
    r.draw_rect(gx, gy, 1.0f, gh, {0.48f, 0.45f, 0.40f, 0.85f});
    if (font_tex.valid()) {
        r.draw_text(font, font_tex, x_left_label, gx, gy + gh + 4.0f, 1.0f, {0.80f, 0.78f, 0.72f, 1.0f});
        const float rw = D3D11Renderer::measure_text_width(font, x_right_label, 1.0f);
        r.draw_text(font, font_tex, x_right_label, gx + gw - rw, gy + gh + 4.0f, 1.0f, {0.80f, 0.78f, 0.72f, 1.0f});
    }

    // Draw each visible polyline as crisp 2px segments
    for (const auto& s : series) {
        if (!s.visible || s.values.empty()) continue;
        const size_t n = s.values.size();
        if (n == 1) {
            const float py = gy + gh * (1.0f - std::clamp(s.values[0] / max_v, 0.0f, 1.0f));
            r.draw_rect(gx, py - 1.0f, gw, 2.0f, s.color);
            continue;
        }
        for (size_t i = 0; i + 1 < n; ++i) {
            const float x0 = gx + gw * (static_cast<float>(i) / static_cast<float>(n - 1));
            const float x1 = gx + gw * (static_cast<float>(i + 1) / static_cast<float>(n - 1));
            const float y0 = gy + gh * (1.0f - std::clamp(s.values[i] / max_v, 0.0f, 1.0f));
            const float y1 = gy + gh * (1.0f - std::clamp(s.values[i + 1] / max_v, 0.0f, 1.0f));
            const int steps = std::max(2, static_cast<int>(std::hypot(x1 - x0, y1 - y0) * 0.5f));
            for (int k = 0; k <= steps; ++k) {
                const float f = static_cast<float>(k) / static_cast<float>(steps);
                r.draw_rect(x0 + (x1 - x0) * f - 1.0f, y0 + (y1 - y0) * f - 1.0f, 2.0f, 2.0f, s.color);
            }
        }
    }
}

void UiChrome::draw_five_meter(D3D11Renderer& r, float x, float y, float icon_sz, float value01, bool hearts) const {
    const float clamped = std::clamp(value01, 0.0f, 1.0f) * 5.0f;
    const asset::SpriteRect* sp_f = hearts ? sp_heart_full_  : sp_star_full_;
    const asset::SpriteRect* sp_h = hearts ? sp_heart_half_  : sp_star_half_;
    const asset::SpriteRect* sp_e = hearts ? sp_heart_empty_ : sp_star_empty_;
    const Color4 full_c = hearts ? Color4{0.92f, 0.24f, 0.22f, 1.0f} : Color4{0.98f, 0.82f, 0.20f, 1.0f};
    const Color4 empty_c = {0.30f, 0.28f, 0.25f, 0.85f};

    for (int i = 0; i < 5; ++i) {
        const float ix = x + static_cast<float>(i) * (icon_sz + 2.0f);
        const float rem = clamped - static_cast<float>(i);
        if (valid() && sp_f) {
            if (rem >= 0.75f) r.draw_sprite_sized(*tex_, *sp_f, ix, y, icon_sz, icon_sz, {1, 1, 1, 1});
            else if (rem >= 0.25f && sp_h) r.draw_sprite_sized(*tex_, *sp_h, ix, y, icon_sz, icon_sz, {1, 1, 1, 1});
            else if (sp_e) r.draw_sprite_sized(*tex_, *sp_e, ix, y, icon_sz, icon_sz, {1, 1, 1, 1});
            else r.draw_sprite_sized(*tex_, *sp_f, ix, y, icon_sz, icon_sz, {0.32f, 0.30f, 0.28f, 0.55f});
        } else {
            r.draw_rect(ix, y, icon_sz, icon_sz, (rem >= 0.5f) ? full_c : empty_c);
        }
    }
}

} // namespace bani::video
