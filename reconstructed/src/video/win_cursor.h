#pragma once

#include "asset/image_buffer.h"

#include <windows.h>

#include <cstdint>
#include <cstring>
#include <vector>

namespace bani::video {

// Converts a decoded Banished 32x32 RGBA8 Cursor\*_resource.crs ImageBuffer into a native Win32 HCURSOR.
class WinCursor {
public:
    WinCursor() = default;
    ~WinCursor() { release(); }

    WinCursor(const WinCursor&) = delete;
    WinCursor& operator=(const WinCursor&) = delete;
    WinCursor(WinCursor&& o) noexcept : cursor_(o.cursor_) { o.cursor_ = nullptr; }
    WinCursor& operator=(WinCursor&& o) noexcept {
        if (this != &o) {
            release();
            cursor_ = o.cursor_;
            o.cursor_ = nullptr;
        }
        return *this;
    }

    bool create_from_image(const asset::ImageBuffer& img, int hotspot_x = 0, int hotspot_y = 0) {
        release();
        if (img.pixel_format() != asset::PixelFormat::RGBA8_UNORM || img.mips().empty()) return false;
        const int w = img.width();
        const int h = img.height();
        if (w <= 0 || h <= 0 || img.mips()[0].size() < static_cast<size_t>(w) * static_cast<size_t>(h) * 4u) {
            return false;
        }

        BITMAPV5HEADER bi{};
        bi.bV5Size = sizeof(BITMAPV5HEADER);
        bi.bV5Width = w;
        bi.bV5Height = -h; // top-down DIB
        bi.bV5Planes = 1;
        bi.bV5BitCount = 32;
        bi.bV5Compression = BI_BITFIELDS;
        bi.bV5RedMask   = 0x00FF0000u;
        bi.bV5GreenMask = 0x0000FF00u;
        bi.bV5BlueMask  = 0x000000FFu;
        bi.bV5AlphaMask = 0xFF000000u;

        void* bits = nullptr;
        HDC hdc = GetDC(nullptr);
        HBITMAP hbm_color = CreateDIBSection(hdc, reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS, &bits, nullptr, 0);
        ReleaseDC(nullptr, hdc);
        if (!hbm_color || !bits) {
            if (hbm_color) DeleteObject(hbm_color);
            return false;
        }

        const uint8_t* src = img.mips()[0].data();
        auto* dst = static_cast<uint8_t*>(bits);
        const size_t px_count = static_cast<size_t>(w) * static_cast<size_t>(h);
        for (size_t i = 0; i < px_count; ++i) {
            // RGBA -> BGRA
            dst[i * 4 + 0] = src[i * 4 + 2];
            dst[i * 4 + 1] = src[i * 4 + 1];
            dst[i * 4 + 2] = src[i * 4 + 0];
            dst[i * 4 + 3] = src[i * 4 + 3];
        }

        HBITMAP hbm_mask = CreateBitmap(w, h, 1, 1, nullptr);
        if (!hbm_mask) {
            DeleteObject(hbm_color);
            return false;
        }

        ICONINFO ii{};
        ii.fIcon = FALSE; // cursor
        ii.xHotspot = static_cast<DWORD>(hotspot_x);
        ii.yHotspot = static_cast<DWORD>(hotspot_y);
        ii.hbmMask = hbm_mask;
        ii.hbmColor = hbm_color;

        cursor_ = reinterpret_cast<HCURSOR>(CreateIconIndirect(&ii));
        DeleteObject(hbm_mask);
        DeleteObject(hbm_color);
        return cursor_ != nullptr;
    }

    void release() {
        if (cursor_) {
            DestroyCursor(cursor_);
            cursor_ = nullptr;
        }
    }

    HCURSOR handle() const { return cursor_; }
    bool valid() const { return cursor_ != nullptr; }

private:
    HCURSOR cursor_ = nullptr;
};

} // namespace bani::video
