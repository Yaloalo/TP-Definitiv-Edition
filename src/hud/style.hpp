#pragma once
#include <algorithm>
#include <string_view>
#include "d/d_com_inf_game.h"
#include "m_Do/m_Do_ext.h"
#include "JSystem/JUtility/JUTFont.h"
#include "JSystem/J2DGraph/J2DOrthoGraph.h"

namespace remaster::hud {

namespace detail {
inline JUTFont* g_cachedFont = nullptr;
inline int g_cachedKind = 0; // 1 = mesgFont, 2 = subFont
}

// Acquire TP's high-legibility sans-serif dialogue/UI font (rodan_b_24_22.bfn) once,
// avoiding per-frame mDoExt_font*_getCount leaks and avoiding crushing the ornate
// calligraphic stage-banner serif font (reishotai_24_22.bfn) to small HUD sizes.
inline JUTFont* ui_font() {
    if (detail::g_cachedFont) return detail::g_cachedFont;
    if (auto* mesg = mDoExt_getMesgFont()) {
        detail::g_cachedFont = mesg;
        detail::g_cachedKind = 1;
        return mesg;
    }
    if (auto* sub = mDoExt_getSubFont()) {
        detail::g_cachedFont = sub;
        detail::g_cachedKind = 2;
        return sub;
    }
    return nullptr;
}

inline void release_ui_font() {
    if (!detail::g_cachedFont) return;
    if (detail::g_cachedKind == 1) mDoExt_removeMesgFont();
    else if (detail::g_cachedKind == 2) mDoExt_removeSubFont();
    detail::g_cachedFont = nullptr;
    detail::g_cachedKind = 0;
}

// Measure proportional or fixed glyph advance width without issuing any GX draw calls.
inline float measure_text(JUTFont* font, std::string_view text, float widthScale) {
    if (!font || text.empty()) return 0.0f;
    float width = 0.0f;
    for (size_t i = 0; i < text.size(); ++i) {
        unsigned code = static_cast<unsigned char>(text[i]);
        if (font->isLeadByte(code) && i + 1 < text.size()) {
            code = (code << 8) | static_cast<unsigned char>(text[++i]);
        }
        JUTFont::TWidth glyph{};
        font->getWidthEntry(code, &glyph);
        width += font->isFixed() ? font->getFixedWidth() : glyph.field_0x1;
    }
    return width * widthScale / std::max(1, font->getCellWidth());
}

inline void reset_2d() {
    if (auto* port = dComIfGp_getCurrentGrafPort()) {
        port->setup2D();
    }
}

// Render crisp outlined/shadowed HUD text and restore clean 2D GX state afterwards
// so subsequent J2DFillBox / J2DDrawFrame calls never inherit GX_VA_TEX0 = GX_DIRECT.
inline void draw_text(JUTFont* font, float x, float y, float w, float h, const char* text,
                      JUtility::TColor color, bool outline = true) {
    if (!font || !text || !text[0] || color.a == 0) return;
    reset_2d();
    font->setGX();
    if (outline) {
        const u8 shadowAlpha = static_cast<u8>((static_cast<unsigned>(color.a) * 215u) / 255u);
        const JUtility::TColor shadow(8, 9, 12, shadowAlpha);
        font->setCharColor(shadow);
        font->drawString_scale(x - 1.0f, y, w, h, text, true);
        font->drawString_scale(x + 1.0f, y, w, h, text, true);
        font->drawString_scale(x, y - 1.0f, w, h, text, true);
        font->drawString_scale(x, y + 1.0f, w, h, text, true);
        font->drawString_scale(x + 1.0f, y + 1.0f, w, h, text, true);
    }
    font->setCharColor(color);
    font->drawString_scale(x, y, w, h, text, true);
    reset_2d();
}

// Draw a Twilight Princess dark-slate & muted-gold framed panel.
inline void draw_panel(float x, float y, float w, float h, u8 alpha) {
    if (alpha == 0 || w <= 0.0f || h <= 0.0f) return;
    reset_2d();
    const u8 bgAlpha = static_cast<u8>((static_cast<unsigned>(alpha) * 228u) / 255u);
    const u8 outerAlpha = static_cast<u8>((static_cast<unsigned>(alpha) * 210u) / 255u);
    const u8 innerAlpha = static_cast<u8>((static_cast<unsigned>(alpha) * 115u) / 255u);
    J2DFillBox(x, y, w, h, JUtility::TColor(14, 16, 20, bgAlpha));
    J2DDrawFrame(x, y, w, h, JUtility::TColor(172, 148, 94, outerAlpha), 1);
    if (w > 6.0f && h > 6.0f) {
        J2DDrawFrame(x + 2.0f, y + 2.0f, w - 4.0f, h - 4.0f, JUtility::TColor(82, 70, 46, innerAlpha), 1);
    }
    reset_2d();
}

// Draw a framed HUD charge pip (used by Sacred Flask & Magic Armor Ward).
inline void draw_pip(float x, float y, float w, float h, JUtility::TColor border,
                     JUtility::TColor fill, bool filled) {
    if (border.a == 0 || w <= 2.0f || h <= 2.0f) return;
    reset_2d();
    const u8 bgAlpha = static_cast<u8>((static_cast<unsigned>(border.a) * 185u) / 255u);
    J2DFillBox(x + 1.0f, y + 1.0f, w, h, JUtility::TColor(6, 8, 10, static_cast<u8>(bgAlpha / 2)));
    J2DFillBox(x, y, w, h, JUtility::TColor(20, 22, 26, bgAlpha));
    if (filled) {
        J2DFillBox(x + 1.5f, y + 1.5f, w - 3.0f, h - 3.0f, fill);
        // Subtle top highlight for depth.
        const JUtility::TColor hi(
            static_cast<u8>(std::min(255, int(fill.r) + 45)),
            static_cast<u8>(std::min(255, int(fill.g) + 45)),
            static_cast<u8>(std::min(255, int(fill.b) + 45)),
            static_cast<u8>((static_cast<unsigned>(fill.a) * 150u) / 255u));
        if (h > 5.0f) J2DFillBox(x + 1.5f, y + 1.5f, w - 3.0f, 1.5f, hi);
    }
    J2DDrawFrame(x, y, w, h, border, 1);
    reset_2d();
}

}  // namespace remaster::hud
