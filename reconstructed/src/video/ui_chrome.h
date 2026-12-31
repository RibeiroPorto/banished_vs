#pragma once

#include "asset/font.h"
#include "asset/sprite_sheet.h"
#include "video/d3d11_renderer.h"

#include <array>
#include <string>

namespace bani::video {

enum class PanelStyle {
    Dialog,   // Main floating window frame (Dialog\Sprite\Borders\Dialog)
    Raised,   // Raised bevel panel (Raised)
    Sunken,   // Inset dark container (Sunken)
    Dark,     // Dark translucent overlay (Dark)
    Tab,      // Tab header (Tab)
    ToolTip,  // Tooltip frame (ToolTip)
};

enum class ButtonState {
    Normal,   // En
    Hover,    // Hi
    Pressed,  // Pr
    Disabled, // Di
};

// Authentic 9-slice Banished UI Chrome renderer backed by Dialog\SpriteSheet_resource.crs.
class UiChrome {
public:
    bool init(const asset::SpriteSheet* sheet, const GpuTexture* sheet_tex);
    bool valid() const { return sheet_ != nullptr && tex_ != nullptr && tex_->valid(); }

    // Draws an authentic 9-slice Banished panel using Dialog\SpriteSheet border sprites.
    void draw_panel(D3D11Renderer& r, float x, float y, float w, float h,
                    PanelStyle style = PanelStyle::Dialog,
                    const Color4& tint = {1.0f, 1.0f, 1.0f, 0.96f}) const;

    // Draws an authentic 4-state 9-slice Banished button with centered text.
    void draw_button(D3D11Renderer& r, const asset::Font& font, const GpuTexture& font_tex,
                     float x, float y, float w, float h,
                     const std::string& label,
                     ButtonState state = ButtonState::Normal,
                     float text_scale = 1.0f) const;

    // Draws a floating Banished window with title bar, optional Pin button, and Close (X) button.
    // Returns button hit rectangles via out parameters when non-null.
    struct RectF { float x = 0, y = 0, w = 0, h = 0; bool contains(float px, float py) const { return px >= x && px <= x + w && py >= y && py <= y + h; } };
    void draw_window(D3D11Renderer& r, const asset::Font& title_font, const GpuTexture& title_tex,
                     float x, float y, float w, float h,
                     const std::string& title,
                     bool pinned, bool show_pin,
                     float mx, float my,
                     RectF* out_close = nullptr,
                     RectF* out_pin = nullptr,
                     RectF* out_titlebar = nullptr) const;

    // Draws a named sprite from Dialog\SpriteSheet (returns true if found).
    bool draw_sprite(D3D11Renderer& r, const std::string& name,
                     float x, float y, float w, float h,
                     const Color4& tint = {1.0f, 1.0f, 1.0f, 1.0f}) const;

    // Unified Icon Catalog: draws official sprite (with alias fallback & crisp colored emblem fallback)
    void draw_icon(D3D11Renderer& r, const std::string& name,
                   float x, float y, float sz,
                   const Color4& tint = {1.0f, 1.0f, 1.0f, 1.0f}) const;

    // Authentic Banished gold progress bar (% full, % yield, % complete, % remaining)
    void draw_progress_bar(D3D11Renderer& r, const asset::Font& font, const GpuTexture& font_tex,
                           float x, float y, float w, float h, float ratio01,
                           const std::string& label,
                           const Color4& fill_col = {0.88f, 0.72f, 0.24f, 0.98f}) const;

    // Authentic Banished numeric spinner with sunken value box + up/down arrows
    void draw_spinner(D3D11Renderer& r, const asset::Font& font, const GpuTexture& font_tex,
                      float x, float y, float w, float h, const std::string& text,
                      float mx, float my, RectF* out_up = nullptr, RectF* out_down = nullptr,
                      bool enabled = true) const;

    // Authentic Banished tab button with left icon + label
    void draw_tab(D3D11Renderer& r, const asset::Font& font, const GpuTexture& font_tex,
                  float x, float y, float w, float h,
                  const std::string& icon_name, const std::string& label,
                  bool active, bool hovered) const;

    // Authentic Banished large icon+label action button (Work, Harvest, Cut, Empty, Split, Deny, Allow, Build cards)
    void draw_icon_button(D3D11Renderer& r, const asset::Font& font, const GpuTexture& font_tex,
                          float x, float y, float w, float h,
                          const std::string& icon_name, const std::string& label,
                          ButtonState state = ButtonState::Normal) const;

    // Multi-series 2D Line Graph (TownHall -> Graphs, Capturar5.PNG)
    struct GraphSeries {
        std::string label;
        Color4 color;
        std::vector<float> values;
        bool visible = true;
    };
    void draw_line_graph(D3D11Renderer& r, const asset::Font& font, const GpuTexture& font_tex,
                         float x, float y, float w, float h,
                         const std::vector<GraphSeries>& series,
                         const std::string& x_left_label,
                         const std::string& x_right_label) const;

    // Draws a 5-heart or 5-star meter (0.0..1.0) using Banished's official Heart/Star icons.
    void draw_five_meter(D3D11Renderer& r, float x, float y, float icon_sz, float value01, bool hearts) const;

    int resolved_button_sprites() const { return resolved_buttons_; }
    int resolved_border_sprites() const { return resolved_borders_; }

private:
    void draw_9slice_single(D3D11Renderer& r, const asset::SpriteRect& sp,
                            float x, float y, float w, float h, float border_px,
                            const Color4& tint) const;
    void draw_9slice_parts(D3D11Renderer& r, const std::array<const asset::SpriteRect*, 9>& parts,
                           float x, float y, float w, float h, const Color4& tint) const;

    const asset::SpriteSheet* sheet_ = nullptr;
    const GpuTexture* tex_ = nullptr;

    std::array<std::array<const asset::SpriteRect*, 9>, 6> border_parts_{};
    std::array<std::array<const asset::SpriteRect*, 9>, 4> btn_parts_{};
    const asset::SpriteRect* sp_close_ = nullptr;
    const asset::SpriteRect* sp_pin_ = nullptr;
    const asset::SpriteRect* sp_heart_full_ = nullptr;
    const asset::SpriteRect* sp_heart_half_ = nullptr;
    const asset::SpriteRect* sp_heart_empty_ = nullptr;
    const asset::SpriteRect* sp_star_full_ = nullptr;
    const asset::SpriteRect* sp_star_half_ = nullptr;
    const asset::SpriteRect* sp_star_empty_ = nullptr;
    int resolved_buttons_ = 0;
    int resolved_borders_ = 0;
};

} // namespace bani::video
